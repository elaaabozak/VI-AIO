//! Pages a server's scripts draw over the game: rectangles and text, kept as
//! elements and painted into one picture with Windows' own fonts, which the
//! overlay ([`viengine_gpu::overlay::pages`]) blends over each frame, between the
//! game and our own menus.
//!
//! Painted on the caller's thread ([`show`]), never on the one that
//! presents, only when something changed, and only as large as what is drawn.

use std::collections::BTreeMap;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use windows_sys::Win32::Foundation::{RECT, SIZE};
use windows_sys::Win32::Graphics::Gdi::{
    ANTIALIASED_QUALITY, BI_RGB, BITMAPINFO, BITMAPINFOHEADER, CreateCompatibleDC, CreateDIBSection, CreateFontW, DEFAULT_CHARSET,
    DIB_RGB_COLORS, DT_CENTER, DT_LEFT, DT_NOPREFIX, DT_RIGHT, DT_SINGLELINE, DT_VCENTER, DT_WORDBREAK, DeleteDC, DeleteObject, DrawTextW,
    FW_BOLD, FW_NORMAL, GdiFlush, GetTextExtentPoint32W, HFONT, SelectObject, SetBkMode, SetTextColor, TRANSPARENT,
};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Align {
    Left,
    Center,
    Right,
}

#[derive(Clone, Debug, PartialEq)]
pub enum Kind {
    Image { width:usize, height:usize, rgba: Arc<Vec<[u8;4]>>, align:Align, clip:Option<[f32;4]> },
    Rect { radius: f32 },
    Text { text: String, size: f32, bold: bool, align: Align },
}

/// What a rectangle is, inside its place.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Shape {
    #[default]
    Box,
    Heart,
    Bolt,
    /// A triangle that points down.
    Caret,
    Shield,
}

/// How an element is drawn, past its kind.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Look {
    /// Higher ones are drawn over lower ones, whatever came first.
    pub layer: i32,
    /// The colour at its right end, or at its bottom (`down`).
    pub to: Option<[u8; 4]>,
    pub down: bool,
    /// Only its edge, this thick: a part of the output's height.
    pub line: f32,
    /// Fades out over this much from its edge: a glow.
    pub soft: f32,
    pub shape: Shape,
    /// A text in the titles' narrow font.
    pub title: bool,
    /// A text in the middle of its height, on one line.
    pub middle: bool,
    /// A picture turned clockwise by this much (radians) around a point of the output.
    pub turn: f32,
    pub pivot: [f32; 2],
    /// The corners of a picture's clip, a part of the output's height.
    pub round: f32,
}

/// Sizes are parts of the output: `place` is x, y, width and height, a
/// text's size and a rectangle's corners parts of its height.
#[derive(Clone, Debug, PartialEq)]
pub struct Element {
    pub kind: Kind,
    pub place: [f32; 4],
    /// Red, green, blue and how solid.
    pub colour: [u8; 4],
    pub look: Look,
}

/// The most elements of one resource, and how often the picture is painted.
const MOST: usize = 256;
// Each element is painted once and kept (CACHE): a change paints only what changed, then lays the
// kept pictures over each other. Often enough for a minimap that turns with the player.
// Shorter than the scripts' turn (lua.rs TICK): at the same 16 ms, a turn that came a hair early was skipped
// and the minimap moved at 60, then 30 pictures a second (user test 2026-12-18 23:40).
const EVERY: Duration = Duration::from_millis(5);

/// By resource and name, each with its number: in a layer, later ones are drawn over earlier ones.
static ELEMENTS: Mutex<BTreeMap<(String, String), (u64, Element)>> = Mutex::new(BTreeMap::new());
static CHANGED: AtomicBool = AtomicBool::new(false);
static NUMBER: AtomicU64 = AtomicU64::new(0);
/// The output's size, as the present last asked (`width << 32 | height`; 0: not yet).
static OUTPUT: AtomicU64 = AtomicU64::new(0);

fn elements() -> std::sync::MutexGuard<'static, BTreeMap<(String, String), (u64, Element)>> {
    ELEMENTS.lock().unwrap_or_else(|e| e.into_inner())
}

pub fn image_view(resource:&str,id:&str,rect:[f32;4],clip:bool)->bool {
    let mut all=elements();
    let Some((_,e))=all.get_mut(&(resource.into(),id.into())) else{return false};
    let Kind::Image{clip:bounds,..}=&mut e.kind else{return false};
    let changed=if clip {bounds.replace(rect)!=Some(rect)} else {std::mem::replace(&mut e.place,rect)!=rect};
    if changed {CHANGED.store(true,Ordering::Relaxed)}
    true
}

/// Turns a picture clockwise around a point of the output, and rounds its clip's corners.
pub fn image_turn(resource: &str, id: &str, turn: f32, pivot: [f32; 2], round: f32) -> bool {
    let mut all = elements();
    let Some((_, e)) = all.get_mut(&(resource.into(), id.into())) else { return false };
    if !matches!(e.kind, Kind::Image { .. }) {
        return false;
    }
    let look = Look { turn, pivot, round, ..e.look };
    if std::mem::replace(&mut e.look, look) != look {
        CHANGED.store(true, Ordering::Relaxed);
    }
    true
}

/// The largest side of a picture given as a file, and of all pictures together, in pixels.
const PICTURE: u32 = 2048;
const PIXELS: usize = 16 * 1024 * 1024;

/// A .jpg or .png file's pixels, decoded by Windows.
pub fn decode(file: &[u8]) -> Option<(usize, usize, Vec<[u8; 4]>)> {
    use windows::Win32::Graphics::Imaging::{
        CLSID_WICImagingFactory, GUID_WICPixelFormat32bppRGBA, IWICImagingFactory, WICBitmapDitherTypeNone, WICBitmapPaletteTypeCustom,
        WICDecodeMetadataCacheOnDemand,
    };
    use windows::Win32::System::Com::{CLSCTX_INPROC_SERVER, COINIT_MULTITHREADED, CoCreateInstance, CoInitializeEx};
    // Only these two: what a server sends is not trusted with Windows' other decoders.
    if !(file.starts_with(&[0xFF, 0xD8, 0xFF]) || file.starts_with(b"\x89PNG\r\n\x1a\n")) {
        return None;
    }
    // SAFETY: COM objects of this thread, used and released here; the buffers are ours, their sizes given.
    unsafe {
        let _ = CoInitializeEx(None, COINIT_MULTITHREADED);
        let factory: IWICImagingFactory = CoCreateInstance(&CLSID_WICImagingFactory, None, CLSCTX_INPROC_SERVER).ok()?;
        let stream = factory.CreateStream().ok()?;
        stream.InitializeFromMemory(file).ok()?;
        let decoder = factory.CreateDecoderFromStream(&stream, std::ptr::null(), WICDecodeMetadataCacheOnDemand).ok()?;
        let frame = decoder.GetFrame(0).ok()?;
        let (mut w, mut h) = (0, 0);
        frame.GetSize(&mut w, &mut h).ok()?;
        if w == 0 || h == 0 || w > PICTURE || h > PICTURE {
            return None;
        }
        let pixels = factory.CreateFormatConverter().ok()?;
        pixels.Initialize(&frame, &GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, None, 0.0, WICBitmapPaletteTypeCustom).ok()?;
        let mut out = vec![[0u8; 4]; w as usize * h as usize];
        pixels.CopyPixels(std::ptr::null(), w * 4, out.as_flattened_mut()).ok()?;
        Some((w as usize, h as usize, out))
    }
}

/// Sets an element, in the order first set. False past [`MOST`].
pub fn set(resource: &str, id: &str, element: Element) -> bool {
    let mut all = elements();
    let key = (resource.to_owned(), id.to_owned());
    if let Kind::Image {width,height,rgba,..}=&element.kind {
        if *width==0 || *height==0 || width.checked_mul(*height)!=Some(rgba.len()) {return false}
        let used:usize=all.iter().filter(|(k,_)| **k!=key).map(|(_,(_,e))| match &e.kind {
            Kind::Image{rgba,..}=>rgba.len(), _=>0
        }).sum();
        if used+rgba.len()>PIXELS {return false}
    }
    if let Some((_, old)) = all.get_mut(&key) {
        if *old != element {
            *old = element;
            CHANGED.store(true, Ordering::Relaxed);
        }
        return true;
    }
    let limit = if resource == "VIMP" { 1024 } else { MOST };
    if all.keys().filter(|(r, _)| r == resource).count() >= limit {
        return false;
    }
    all.insert(key, (NUMBER.fetch_add(1, Ordering::Relaxed), element));
    CHANGED.store(true, Ordering::Relaxed);
    true
}

pub fn remove(resource: &str, id: &str) {
    if elements().remove(&(resource.to_owned(), id.to_owned())).is_some() {
        CHANGED.store(true, Ordering::Relaxed);
    }
}

/// Takes a resource's elements away.
pub fn clear(resource: &str) {
    let mut all = elements();
    let before = all.len();
    all.retain(|(r, _), _| r != resource);
    if all.len() != before {
        CHANGED.store(true, Ordering::Relaxed);
    }
}

pub fn count(resource: &str) -> usize {
    elements().keys().filter(|(r, _)| r == resource).count()
}

/// Paints what changed and gives it to the overlay. Called often by the
/// scripts' thread; does nothing most times.
///
/// Two pictures: the elements that changed in the last second (a minimap that turns, a dot that
/// moves) and those over them, small, painted at each change; and all the still ones, painted only
/// when one of them changes. One picture of everything was as large as the screen as soon as two
/// elements were far apart, and was painted and sent whole at each frame of a turning minimap.
pub fn show() {
    static LAST: Mutex<(Option<Instant>, u64)> = Mutex::new((None, 0));
    static STILL: Mutex<Option<(Vec<Element>, (u32, u32))>> = Mutex::new(None);
    static MOVING: Mutex<Option<(Vec<Element>, (u32, u32))>> = Mutex::new(None);
    let mut last = LAST.lock().unwrap_or_else(|e| e.into_inner());
    let output = OUTPUT.load(Ordering::Relaxed);
    if !(CHANGED.load(Ordering::Relaxed) || output != last.1) || last.0.is_some_and(|at| at.elapsed() < EVERY) {
        return;
    }
    CHANGED.store(false, Ordering::Relaxed);
    let now = Instant::now();
    *last = (Some(now), output);
    let _slow = SlowPaint(now);
    let mut all: Vec<((String, String), u64, Element)> = elements().iter().map(|(k, (n, e))| (k.clone(), *n, e.clone())).collect();
    let numbered: Vec<(u64, Element)> = all.iter().map(|(_, n, e)| (*n, e.clone())).collect();
    prune(&numbered);
    let mut still_now = STILL.lock().unwrap_or_else(|e| e.into_inner());
    if all.is_empty() {
        *still_now = None;
        *MOVING.lock().unwrap_or_else(|e| e.into_inner()) = None;
        RECENT.lock().unwrap_or_else(|e| e.into_inner()).clear();
        viengine_gpu::overlay::pages(None);
        viengine_gpu::overlay::pages_busy(None);
        return;
    }
    all.sort_by_key(|(_, n, e)| (e.look.layer, *n));
    let size = if output == 0 { (1920, 1080) } else { ((output >> 32) as u32, output as u32) };
    // Walk in paint order. A background promoted to the upper texture also
    // promotes everything covering it, including labels outside the initial dirty area.
    let busy = busy_ones(&all, now);
    let (mut moving, mut still) = (Vec::new(), Vec::new());
    let mut upper: Vec<[i32; 4]> = Vec::new();
    for (i, (_, _, e)) in all.into_iter().enumerate() {
        let r = pixels_of(&e, size);
        if busy[i] || upper.iter().any(|a| r[0] < a[2] && r[2] > a[0] && r[1] < a[3] && r[3] > a[1]) {
            upper.push(r);
            moving.push(e);
        } else {
            still.push(e);
        }
    }
    // Both painted first, then changed together: an element that goes from one to the other is never in neither.
    let (mut new_still, mut new_moving) = (None, None);
    if still_now.as_ref().is_none_or(|(was, at)| *was != still || *at != size) {
        new_still = Some(picture_of(&still, size));
        *still_now = Some((still, size));
    }
    let mut previous = MOVING.lock().unwrap_or_else(|e| e.into_inner());
    if previous.as_ref().is_none_or(|(was, at)| *was != moving || *at != size) {
        new_moving = Some(picture_of(&moving, size));
        *previous = Some((moving, size));
    }
    viengine_gpu::overlay::pages_both(new_still, new_moving);
}

/// Says in the log, at most each 10 s, when painting the pages took long (a minimap that turns is
/// painted at each frame: over 12 ms it costs frames).
struct SlowPaint(Instant);
impl Drop for SlowPaint {
    fn drop(&mut self) {
        static SAID: Mutex<Option<Instant>> = Mutex::new(None);
        let took = self.0.elapsed();
        let mut said = SAID.lock().unwrap_or_else(|e| e.into_inner());
        if took > Duration::from_millis(12) && said.is_none_or(|at| at.elapsed() > Duration::from_secs(10)) {
            *said = Some(Instant::now());
            tracing::info!(ms = took.as_millis() as u64, "pages painted slowly (a map or minimap turning)");
        }
    }
}

/// How long an element counts as busy after it changed.
const BUSY: Duration = Duration::from_secs(1);
/// Each element as it was last painted, and when it last changed (none: never since it came).
static RECENT: Mutex<BTreeMap<(String, String), (Element, Option<Instant>)>> = Mutex::new(BTreeMap::new());

/// Which of `all` changed in the last [`BUSY`]; a new element is still until it changes.
fn busy_ones(all: &[((String, String), u64, Element)], now: Instant) -> Vec<bool> {
    let mut recent = RECENT.lock().unwrap_or_else(|e| e.into_inner());
    let keys: std::collections::BTreeSet<_> = all.iter().map(|(key, ..)| key).collect();
    recent.retain(|k, _| keys.contains(k));
    all.iter()
        .map(|(key, _, e)| {
            let entry = recent.entry(key.clone()).or_insert_with(|| (e.clone(), None));
            if entry.0 != *e {
                *entry = (e.clone(), Some(now));
            }
            entry.1.is_some_and(|at| now.duration_since(at) < BUSY)
        })
        .collect()
}

/// One picture of `elements` for the overlay; `None` when there is nothing to show.
fn picture_of(elements: &[Element], size: (u32, u32)) -> Option<viengine_gpu::overlay::Placed> {
    let (at, width, height, pixels) = (!elements.is_empty()).then(|| compose(elements, size)).flatten()?;
    let picture = Arc::new(pixels);
    Some((
        at,
        Arc::new(move |w, h| {
            OUTPUT.store(u64::from(w) << 32 | u64::from(h), Ordering::Relaxed);
            // Another output: painted anew for it at the next turn of the scripts' thread.
            ((w, h) == size).then(|| (width, height, picture.as_ref().clone()))
        }),
    ))
}

/// `element`'s pixels on an output of `size`: left, top, right, bottom.
fn pixels_of(element: &Element, (w, h): (u32, u32)) -> [i32; 4] {
    let [mut x, y, mut ew, eh] = element.place;
    if let Kind::Image{width,height,align,..}=&element.kind {
        if ew<=0.0 {ew=eh*h as f32 * *width as f32 / (*height as f32*w.max(1) as f32);}
        x-=match align {Align::Right=>ew,Align::Center=>ew*0.5,_=>0.0};
    }
    let on = |v: f32, size: u32| (v * size as f32).round().clamp(0.0, size as f32) as i32;
    let (mut x1, mut y1) = (x + ew.max(0.0), y + eh.max(0.0));
    let mut y = y;
    if let Kind::Image { clip, .. } = &element.kind {
        if element.look.turn != 0.0 {
            // The box around its turned corners.
            let (sw, sh, [px, py]) = (w as f32, h as f32, element.look.pivot);
            let (s, c) = element.look.turn.sin_cos();
            let turned = [[x, y], [x1, y], [x, y1], [x1, y1]].map(|[u, v]| {
                let (dx, dy) = ((u - px) * sw, (v - py) * sh);
                [px + (dx * c - dy * s) / sw, py + (dx * s + dy * c) / sh]
            });
            let least = |i: usize| turned.iter().fold(f32::MAX, |m, p| m.min(p[i]));
            let most = |i: usize| turned.iter().fold(f32::MIN, |m, p| m.max(p[i]));
            (x, y, x1, y1) = (least(0), least(1), most(0), most(1));
        }
        if let Some([left, top, wide, high]) = *clip {
            (x, y, x1, y1) = (x.max(left), y.max(top), x1.min(left + wide), y1.min(top + high));
        }
    }
    [on(x, w), on(y, h), on(x1, w), on(y1, h)]
}

type Painted = ((u32, u32), u32, u32, Vec<[u8; 4]>);

/// Elements painted alone, for an output size: what [`paint`] made of each.
type Kept = (Element, (u32, u32), Option<Arc<Painted>>);
static CACHE: Mutex<Vec<Kept>> = Mutex::new(Vec::new());

/// Forgets the kept pictures of elements no longer there.
fn prune(all: &[(u64, Element)]) {
    let mut cache = CACHE.lock().unwrap_or_else(|e| e.into_inner());
    cache.retain(|(e, ..)| all.iter().any(|(_, a)| a == e));
}

/// An element painted alone, kept until it changes.
fn painted(element: &Element, size: (u32, u32)) -> Option<Arc<Painted>> {
    let mut cache = CACHE.lock().unwrap_or_else(|e| e.into_inner());
    if let Some((.., p)) = cache.iter().find(|(e, s, _)| *s == size && e == element) {
        return p.clone();
    }
    let p = paint(std::slice::from_ref(element), size).map(Arc::new);
    if cache.len() >= 4 * MOST {
        cache.remove(0);
    }
    cache.push((element.clone(), size, p.clone()));
    p
}

/// The same picture as [`paint`], from each element's kept picture.
fn compose(elements: &[Element], size: (u32, u32)) -> Option<Painted> {
    let parts: Vec<Arc<Painted>> = elements.iter().filter_map(|e| painted(e, size)).collect();
    let mut all: [u32; 4] = [u32::MAX, u32::MAX, 0, 0];
    for p in &parts {
        let ((x, y), w, h, _) = **p;
        all = [all[0].min(x), all[1].min(y), all[2].max(x + w), all[3].max(y + h)];
    }
    if all[2] <= all[0] || all[3] <= all[1] {
        return None;
    }
    let (w, h) = ((all[2] - all[0]) as usize, (all[3] - all[1]) as usize);
    let mut out = vec![[0u8; 4]; w * h];
    for p in &parts {
        let ((x, y), pw, ph, ref pixels) = **p;
        let (x0, y0, pw) = ((x - all[0]) as usize, (y - all[1]) as usize, pw as usize);
        for row in 0..ph as usize {
            let line = &mut out[(y0 + row) * w + x0..][..pw];
            for (o, &c) in line.iter_mut().zip(&pixels[row * pw..][..pw]) {
                if c[3] != 0 {
                    over(o, c, 1.0);
                }
            }
        }
    }
    Some(((all[0], all[1]), w as u32, h as u32, out))
}

/// The elements in one picture: where its first pixel goes, its size, and
/// its pixels, their colour not multiplied by their alpha.
fn paint(elements: &[Element], size: (u32, u32)) -> Option<Painted> {
    let mut all: [i32; 4] = [i32::MAX, i32::MAX, 0, 0];
    for e in elements {
        let r = pixels_of(e, size);
        if r[2] > r[0] && r[3] > r[1] {
            all = [all[0].min(r[0]), all[1].min(r[1]), all[2].max(r[2]), all[3].max(r[3])];
        }
    }
    if all[2] <= all[0] || all[3] <= all[1] {
        return None;
    }
    let (w, h) = ((all[2] - all[0]) as usize, (all[3] - all[1]) as usize);
    let mut out = vec![[0u8; 4]; w * h];
    for e in elements {
        let r = pixels_of(e, size);
        let (ew, eh) = ((r[2] - r[0]).max(0) as usize, (r[3] - r[1]).max(0) as usize);
        if ew == 0 || eh == 0 {
            continue;
        }
        let (x0, y0) = ((r[0] - all[0]) as usize, (r[1] - all[1]) as usize);
        match &e.kind {
            Kind::Image {width,height,rgba,clip,align} => {
                let [left,top,wide,high]=clip.unwrap_or([0.,0.,1.,1.]);
                let [mut x_start,y_start,mut dw,dh]=e.place;
                let (sw,sh)=(size.0 as f32,size.1 as f32);
                if dw<=0. {dw=dh*sh * *width as f32 / (*height as f32*sw);}
                x_start-=match align {Align::Right=>dw,Align::Center=>dw*0.5,_=>0.0};
                let (sin,cos)=e.look.turn.sin_cos();
                let [px,py]=e.look.pivot;
                let alpha=e.colour[3] as f32 / 255.;
                let step=(1./(dw*sw),1./(dh*sh));
                let round=(e.look.round*sh).min(wide*sw/2.).min(high*sh/2.);
                // A whole picture made larger (a page's background): its pixels blended, many at a time.
                if e.look.turn==0. && round<=0. && clip.is_none() && alpha>=1. && step.0*(*width as f32)<1. && step.1*(*height as f32)<1. {
                    enlarge(rgba,(*width,*height),(&mut out[..],w),(x0,y0),(ew,eh));
                    continue;
                }
                // A straight picture (map tiles): made to its size once, then only copied where it
                // is, so moving it (a map dragged) costs a copy, not a new sampling of each pixel.
                let (pw, ph) = ((dw * sw).round().max(1.0) as usize, (dh * sh).round().max(1.0) as usize);
                if e.look.turn == 0. && round <= 0. && pw * ph <= PIXELS {
                    let scaled = scaled(rgba, (*width, *height), (pw, ph));
                    let (ox, oy) = ((x_start * sw).round() as i64, (y_start * sh).round() as i64);
                    let (cl, ct) = ((left * sw).round() as i64, (top * sh).round() as i64);
                    let (cr, cb) = (((left + wide) * sw).round() as i64, ((top + high) * sh).round() as i64);
                    for y in 0..eh {
                        let py = i64::from(r[1]) + y as i64;
                        let sy = py - oy;
                        if py < ct || py >= cb || sy < 0 || sy >= ph as i64 {
                            continue;
                        }
                        let row = &scaled[sy as usize * pw..][..pw];
                        for x in 0..ew {
                            let px = i64::from(r[0]) + x as i64;
                            let sx = px - ox;
                            if px < cl || px >= cr || sx < 0 || sx >= pw as i64 {
                                continue;
                            }
                            let c = row[sx as usize];
                            if c[3] != 0 {
                                over(&mut out[(y0 + y) * w + x0 + x], c, alpha);
                            }
                        }
                    }
                    continue;
                }
                // A turned picture (the minimap) is sampled from a copy made to the size it is drawn at, kept
                // like the straight ones: seen smaller, each of its pixels was the mean of up to 3 by 3
                // pixels of the original, at every pixel of every frame.
                let smaller = pw * 5 < *width * 4 || ph * 5 < *height * 4;
                let kept = (smaller && pw * ph <= PIXELS).then(|| scaled(rgba, (*width, *height), (pw, ph)));
                let (source, source_size): (&[[u8; 4]], (usize, usize)) = match &kept {
                    Some(k) => (&k[..], (pw, ph)),
                    None => (&rgba[..], (*width, *height)),
                };
                for y in 0..eh {
                    for x in 0..ew {
                        let (u,v)=((r[0] as f32+x as f32+0.5)/sw,(r[1] as f32+y as f32+0.5)/sh);
                        if u<left || u>=left+wide || v<top || v>=top+high {continue}
                        let (iu,iv)=if e.look.turn==0. {(u,v)} else {
                            let (dx,dy)=((u-px)*sw,(v-py)*sh);
                            (px+(dx*cos+dy*sin)/sw,py+(dy*cos-dx*sin)/sh)
                        };
                        let (iu,iv)=((iu-x_start)/dw,(iv-y_start)/dh);
                        if !(0. ..1.).contains(&iu) || !(0. ..1.).contains(&iv) {continue}
                        let mut cover=alpha;
                        if round>0. {
                            let ex=(round-((u-left)*sw).min((left+wide-u)*sw)).max(0.);
                            let ey=(round-((v-top)*sh).min((top+high-v)*sh)).max(0.);
                            // Away from the edges the cover stays 1: no square root there.
                            if ex>0. || ey>0. {cover*=(round-ex.hypot(ey)+0.5).clamp(0.,1.)}
                        }
                        over(&mut out[(y0+y)*w+x0+x],blend(source,source_size,(iu,iv)),cover);
                    }
                }
            }
            Kind::Rect { radius } => {
                let look = &e.look;
                let tall = size.1 as f32;
                let (half_w, half_h) = (ew as f32 / 2.0, eh as f32 / 2.0);
                let radius = (radius.max(0.0) * tall).min(half_w.min(half_h));
                let (line, soft) = ((look.line * tall).max(if look.line > 0.0 { 1.0 } else { 0.0 }), look.soft * tall);
                for y in 0..eh {
                    let row = &mut out[(y0 + y) * w + x0..][..ew];
                    let py = y as f32 + 0.5;
                    let dy = (py - half_h).abs() - (half_h - radius);
                    for (x, p) in row.iter_mut().enumerate() {
                        let px = x as f32 + 0.5;
                        let dx = (px - half_w).abs() - (half_w - radius);
                        let cover = if look.shape != Shape::Box {
                            shape_cover(look.shape, px / ew as f32, py / eh as f32, (0.5 / ew as f32, 0.5 / eh as f32))
                        } else {
                            // How far inside the edge, corners included.
                            let inside = radius - dx.max(0.0).hypot(dy.max(0.0)) - dx.max(dy).min(0.0);
                            if soft > 0.0 {
                                let t = (inside / soft).clamp(0.0, 1.0);
                                t * t
                            } else {
                                let edge = if radius > 0.0 { (inside + 0.5).clamp(0.0, 1.0) } else { 1.0 };
                                if line > 0.0 { edge * (line - inside + 0.5).clamp(0.0, 1.0) } else { edge }
                            }
                        };
                        if cover > 0.0 {
                            let along = if look.down { py / eh as f32 } else { px / ew as f32 };
                            over(p, look.to.map_or(e.colour, |to| between(e.colour, to, along)), cover);
                        }
                    }
                }
            }
            Kind::Text { text, size: text_size, bold, align } => {
                let Some(cover) = text_cover(text, (ew, eh), (text_size * size.1 as f32).max(6.0) as i32, Face::of(*bold, e.look.title), *align, e.look.middle) else {
                    continue;
                };
                for y in 0..eh {
                    let row = &mut out[(y0 + y) * w + x0..][..ew];
                    for (p, &c) in row.iter_mut().zip(&cover[y * ew..]) {
                        if c != 0 {
                            over(p, e.colour, f32::from(c) / 255.0);
                        }
                    }
                }
            }
        }
    }
    Some(((all[0] as u32, all[1] as u32), w as u32, h as u32, out))
}

/// Pictures made to a size in pixels, by the picture they come from: the newest last.
type Scaled = (Arc<Vec<[u8; 4]>>, (usize, usize), Arc<Vec<[u8; 4]>>);
static SCALED: Mutex<Vec<Scaled>> = Mutex::new(Vec::new());

/// `rgba` made `pw` by `ph` pixels, kept for the next time it is drawn at that size.
fn scaled(rgba: &Arc<Vec<[u8; 4]>>, (w, h): (usize, usize), (pw, ph): (usize, usize)) -> Arc<Vec<[u8; 4]>> {
    let mut kept = SCALED.lock().unwrap_or_else(|e| e.into_inner());
    if let Some(i) = kept.iter().position(|(from, size, _)| Arc::ptr_eq(from, rgba) && *size == (pw, ph)) {
        let entry = kept.remove(i);
        let out = entry.2.clone();
        kept.push(entry);
        return out;
    }
    let step = (1.0 / pw as f32, 1.0 / ph as f32);
    let mut out = Vec::with_capacity(pw * ph);
    for y in 0..ph {
        for x in 0..pw {
            out.push(sample(rgba, (w, h), ((x as f32 + 0.5) / pw as f32, (y as f32 + 0.5) / ph as f32), step));
        }
    }
    let out = Arc::new(out);
    kept.push((rgba.clone(), (pw, ph), out.clone()));
    // At most twice the pixels of all pictures together, the oldest forgotten first.
    let mut total: usize = kept.iter().map(|(_, (a, b), _)| a * b).sum();
    while total > 2 * PIXELS && kept.len() > 1 {
        let (_, (a, b), _) = kept.remove(0);
        total -= a * b;
    }
    out
}

/// Lays a picture over `w` by `h` pixels of `out` (its rows `out_w` wide) from `x0`, `y0`.
fn enlarge(rgba: &[[u8; 4]], (iw, ih): (usize, usize), (out, out_w): (&mut [[u8; 4]], usize), (x0, y0): (usize, usize), (w, h): (usize, usize)) {
    // Where a pixel is in the picture: the two pixels around it and, in 256ths, how near the second is.
    let at = |i: usize, n: usize, of: usize| {
        let p = ((i * 2 + 1) * of * 128 / n).saturating_sub(128);
        let a = (p >> 8).min(of - 1);
        (a, (a + 1).min(of - 1), (p & 255) as u32)
    };
    let columns: Vec<_> = (0..w).map(|x| at(x, w, iw)).collect();
    for y in 0..h {
        let (a, b, fy) = at(y, h, ih);
        let (above, below) = (&rgba[a * iw..][..iw], &rgba[b * iw..][..iw]);
        for (to, &(l, r, fx)) in out[(y0 + y) * out_w + x0..][..w].iter_mut().zip(&columns) {
            let colour: [u8; 4] = std::array::from_fn(|c| {
                let mix = |p: &[[u8; 4]]| u32::from(p[l][c]) * (256 - fx) + u32::from(p[r][c]) * fx;
                ((mix(above) * (256 - fy) + mix(below) * fy) >> 16) as u8
            });
            over(to, colour, 1.0);
        }
    }
}

fn between(a: [u8; 4], b: [u8; 4], t: f32) -> [u8; 4] {
    std::array::from_fn(|i| (f32::from(a[i]) + (f32::from(b[i]) - f32::from(a[i])) * t.clamp(0.0, 1.0)).round() as u8)
}

/// A picture's colour at a place (0 to 1), one pixel of the output being `step` of it: the mean
/// of up to 3 by 3 of its pixels when it is made smaller.
fn sample(rgba: &[[u8; 4]], (w, h): (usize, usize), (u, v): (f32, f32), step: (f32, f32)) -> [u8; 4] {
    let taps = |pixels: f32| (pixels.ceil() as usize).clamp(1, 3);
    let (nx, ny) = (taps(step.0 * w as f32 - 0.01), taps(step.1 * h as f32 - 0.01));
    let at = |u: f32, v: f32| rgba[((v * h as f32).max(0.0) as usize).min(h - 1) * w + ((u * w as f32).max(0.0) as usize).min(w - 1)];
    if nx * ny == 1 {
        return at(u, v);
    }
    let (mut sum, mut alpha) = ([0.0f32; 3], 0.0f32);
    for j in 0..ny {
        for i in 0..nx {
            let c = at(u + ((i as f32 + 0.5) / nx as f32 - 0.5) * step.0, v + ((j as f32 + 0.5) / ny as f32 - 0.5) * step.1);
            let a = f32::from(c[3]);
            for k in 0..3 {
                sum[k] += f32::from(c[k]) * a;
            }
            alpha += a;
        }
    }
    if alpha <= 0.0 {
        return [0; 4];
    }
    let part = |k: usize| (sum[k] / alpha).round() as u8;
    [part(0), part(1), part(2), (alpha / (nx * ny) as f32).round() as u8]
}

/// A picture's colour at a place (0 to 1), between the four pixels around it: a map that moves by less than
/// a pixel moves, instead of standing still and then jumping a whole one.
fn blend(rgba: &[[u8; 4]], (w, h): (usize, usize), (u, v): (f32, f32)) -> [u8; 4] {
    let at = |p: f32, n: usize| {
        let p = ((p * n as f32 - 0.5).max(0.0) * 256.0) as usize;
        let a = (p >> 8).min(n - 1);
        (a, (a + 1).min(n - 1), (p & 255) as u32)
    };
    let ((l, r, fx), (t, b, fy)) = (at(u, w), at(v, h));
    let near = [rgba[t * w + l], rgba[t * w + r], rgba[b * w + l], rgba[b * w + r]];
    let part = [(256 - fx) * (256 - fy), fx * (256 - fy), (256 - fx) * fy, fx * fy];
    if near.iter().all(|c| c[3] == 255) {
        let mix = |k: usize| ((0..4).map(|i| u32::from(near[i][k]) * part[i]).sum::<u32>() >> 16) as u8;
        return [mix(0), mix(1), mix(2), 255];
    }
    let solid: u64 = (0..4).map(|i| u64::from(near[i][3]) * u64::from(part[i])).sum();
    if solid == 0 {
        return [0; 4];
    }
    let mix = |k: usize| ((0..4).map(|i| u64::from(near[i][k]) * u64::from(near[i][3]) * u64::from(part[i])).sum::<u64>() / solid) as u8;
    [mix(0), mix(1), mix(2), (solid >> 16) as u8]
}

/// How much of a pixel at `x`, `y` (0 to 1 of its place, `half` a pixel) the shape covers.
fn shape_cover(shape: Shape, x: f32, y: f32, half: (f32, f32)) -> f32 {
    const BOLT: [[f32; 2]; 6] = [[0.62, 0.0], [0.1, 0.58], [0.45, 0.58], [0.36, 1.0], [0.9, 0.4], [0.54, 0.4]];
    let inside = |x: f32, y: f32| match shape {
        Shape::Box => true,
        Shape::Caret => y <= 1.0 - 2.0 * (x - 0.5).abs(),
        Shape::Shield => {
            let wide = if y < 0.45 { 0.5 } else { 0.5 * (1.0 - ((y - 0.45) / 0.55).powi(2)).max(0.0).sqrt() };
            y >= 0.12 - 0.12 * (1.0 - (x - 0.5).abs() * 2.0) && y <= 1.0 && (x - 0.5).abs() <= wide
        }
        Shape::Heart => {
            let (x, y) = ((x - 0.5) * 2.4, (0.54 - y) * 2.4);
            let d = x * x + y * y - 1.0;
            d * d * d - x * x * y * y * y <= 0.0
        }
        Shape::Bolt => {
            let (mut odd, mut j) = (false, BOLT.len() - 1);
            for i in 0..BOLT.len() {
                let (a, b) = (BOLT[i], BOLT[j]);
                if (a[1] > y) != (b[1] > y) && x < (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]) + a[0] {
                    odd = !odd;
                }
                j = i;
            }
            odd
        }
    };
    let mut n = 0u8;
    for j in 0..4 {
        for i in 0..4 {
            let off = |k: i32, half: f32| (k as f32 + 0.5 - 2.0) / 2.0 * half;
            n += u8::from(inside(x + off(i, half.0), y + off(j, half.1)));
        }
    }
    f32::from(n) / 16.0
}

/// `colour`, covering `cover` of the pixel, over what it holds.
fn over(under: &mut [u8; 4], colour: [u8; 4], cover: f32) {
    if colour[3] == 255 && cover >= 1.0 {
        *under = colour;
        return;
    }
    let a = f32::from(colour[3]) / 255.0 * cover;
    let b = f32::from(under[3]) / 255.0 * (1.0 - a);
    let alpha = a + b;
    if alpha <= 0.0 {
        return;
    }
    for c in 0..3 {
        under[c] = ((f32::from(colour[c]) * a + f32::from(under[c]) * b) / alpha).round() as u8;
    }
    under[3] = (alpha * 255.0).round() as u8;
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Face {
    Normal,
    Bold,
    Title,
}
impl Face {
    fn of(bold: bool, title: bool) -> Face {
        if title { Face::Title } else if bold { Face::Bold } else { Face::Normal }
    }
    /// A font `height` pixels high, the caller's to delete. All come with Windows 10.
    fn font(self, height: i32) -> HFONT {
        let (name, weight) = match self {
            Face::Normal => ("Segoe UI\0", FW_NORMAL),
            Face::Bold => ("Segoe UI\0", FW_BOLD),
            Face::Title => ("Bahnschrift SemiBold Condensed\0", FW_NORMAL),
        };
        let name: Vec<u16> = name.encode_utf16().collect();
        // SAFETY: the name ends with a zero and outlives the call.
        unsafe {
            CreateFontW(-height, 0, 0, 0, weight as i32, 0, 0, 0, DEFAULT_CHARSET as u32, 0, 0, ANTIALIASED_QUALITY as u32, 0, name.as_ptr())
        }
    }
}

/// A line's width, a part of the output's, for a size that is a part of its height.
pub fn measure(text: &str, size: f32, bold: bool, title: bool) -> f32 {
    let output = OUTPUT.load(Ordering::Relaxed);
    let (w, h) = if output == 0 { (1920.0, 1080.0) } else { ((output >> 32) as f32, output as u32 as f32) };
    let text: Vec<u16> = text.encode_utf16().take(1000).collect();
    let mut wide = SIZE { cx: 0, cy: 0 };
    // SAFETY: a device context and font of ours, each released once.
    unsafe {
        let dc = CreateCompatibleDC(std::ptr::null_mut());
        if dc.is_null() {
            return 0.0;
        }
        let font = Face::of(bold, title).font((size * h).max(6.0) as i32);
        let old = SelectObject(dc, font);
        GetTextExtentPoint32W(dc, text.as_ptr(), text.len() as i32, &mut wide);
        SelectObject(dc, old);
        DeleteObject(font);
        DeleteDC(dc);
    }
    (wide.cx + 2) as f32 / w
}

/// How much of each pixel `text` covers, broken into lines in a box of `size`, or on one in the
/// middle of its height: GDI gives no alpha, so it writes white on black.
/// A line in the title font, centred in a box of `size`: how much of each pixel it covers.
pub fn title_cover(text: &str, size: (usize, usize), height: i32) -> Option<Vec<u8>> {
    text_cover(text, size, height, Face::Title, Align::Center, true)
}

fn text_cover(text: &str, (w, h): (usize, usize), height: i32, face: Face, align: Align, middle: bool) -> Option<Vec<u8>> {
    let middle = middle && !text.contains('\n');
    let text: Vec<u16> = text.encode_utf16().collect();
    if text.is_empty() || w * h > 1 << 26 {
        return None;
    }
    // SAFETY: a bitmap and font of ours, read after the flush, each released once.
    unsafe {
        let mut info: BITMAPINFO = std::mem::zeroed();
        info.bmiHeader.biSize = size_of::<BITMAPINFOHEADER>() as u32;
        info.bmiHeader.biWidth = w as i32;
        info.bmiHeader.biHeight = -(h as i32);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        let mut bits: *mut core::ffi::c_void = std::ptr::null_mut();
        let dc = CreateCompatibleDC(std::ptr::null_mut());
        if dc.is_null() {
            return None;
        }
        let bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &mut bits, std::ptr::null_mut(), 0);
        if bitmap.is_null() || bits.is_null() {
            DeleteDC(dc);
            return None;
        }
        let font = face.font(height);
        let old = (SelectObject(dc, bitmap), SelectObject(dc, font));
        SetBkMode(dc, TRANSPARENT as i32);
        SetTextColor(dc, 0x00FF_FFFF);
        let mut r = RECT { left: 0, top: 0, right: w as i32, bottom: h as i32 };
        let side = match align {
            Align::Left => DT_LEFT,
            Align::Center => DT_CENTER,
            Align::Right => DT_RIGHT,
        };
        DrawTextW(dc, text.as_ptr(), text.len() as i32, &mut r, side | DT_NOPREFIX | if middle { DT_SINGLELINE | DT_VCENTER } else { DT_WORDBREAK });
        GdiFlush();
        let pixels = std::slice::from_raw_parts(bits.cast::<[u8; 4]>(), w * h);
        let cover = pixels.iter().map(|p| p[0].max(p[1]).max(p[2])).collect();
        SelectObject(dc, old.1);
        SelectObject(dc, old.0);
        DeleteObject(font);
        DeleteObject(bitmap);
        DeleteDC(dc);
        Some(cover)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn rect(place: [f32; 4], colour: [u8; 4]) -> Element {
        Element { kind: Kind::Rect { radius: 0.0 }, place, colour, look: Look::default() }
    }

    #[test]
    fn the_picture_is_as_large_as_what_is_drawn() {
        let e = [rect([0.5, 0.25, 0.1, 0.1], [255, 0, 0, 255]), rect([0.55, 0.3, 0.1, 0.1], [0, 0, 255, 128])];
        let (at, w, h, p) = paint(&e, (1000, 1000)).unwrap();
        assert_eq!((at, w, h), ((500, 250), 150, 150));
        assert_eq!(p[0], [255, 0, 0, 255]);
        // Half blue over red, and over nothing.
        assert_eq!(p[75 * 150 + 75], [127, 0, 128, 255]);
        assert_eq!(p[149 * 150 + 149], [0, 0, 255, 128]);
        // Where neither is, the game shows.
        assert_eq!(p[149][3], 0);
    }

    #[test]
    fn places_past_the_screen_are_cut() {
        let (at, w, h, _) = paint(&[rect([-1.0, 0.9, 5.0, 5.0], [1, 2, 3, 255])], (640, 480)).unwrap();
        assert_eq!((at, w, h), ((0, 432), 640, 48));
        assert!(paint(&[rect([2.0, 2.0, 1.0, 1.0], [1, 2, 3, 255])], (640, 480)).is_none());
    }

    #[test]
    fn text_covers_some_of_its_box() {
        let cover = text_cover("VIEngine", (200, 40), 24, Face::Bold, Align::Center, true).unwrap();
        assert!(cover.iter().any(|&c| c > 200) && cover[0] == 0);
    }

    #[test]
    fn edges_glows_gradients_and_shapes() {
        let at = |p: &[[u8; 4]], x: usize, y: usize| p[y * 100 + x];
        let drawn = |look: Look, radius: f32| {
            let e = Element { kind: Kind::Rect { radius }, place: [0.0, 0.0, 1.0, 1.0], colour: [200, 0, 0, 255], look };
            paint(&[e], (100, 100)).unwrap().3
        };
        let edge = drawn(Look { line: 0.02, ..Look::default() }, 0.1);
        assert_eq!((at(&edge, 50, 0)[3], at(&edge, 50, 50)[3], at(&edge, 0, 0)[3]), (255, 0, 0));
        let glow = drawn(Look { soft: 0.2, ..Look::default() }, 0.2);
        assert!(at(&glow, 50, 1)[3] < 10 && at(&glow, 50, 50)[3] == 255);
        let both = drawn(Look { to: Some([0, 0, 200, 255]), ..Look::default() }, 0.0);
        assert!(at(&both, 1, 50)[0] > 190 && at(&both, 98, 50)[2] > 190);
        for shape in [Shape::Heart, Shape::Bolt, Shape::Caret] {
            let p = drawn(Look { shape, ..Look::default() }, 0.0);
            assert!(at(&p, 50, 45)[3] == 255 && at(&p, 0, 99)[3] == 0, "{shape:?}");
        }
    }

    #[test]
    fn kept_pictures_lay_over_each_other_as_one() {
        let a = rect([0.1, 0.1, 0.2, 0.2], [255, 0, 0, 255]);
        let b = rect([0.15, 0.15, 0.2, 0.2], [0, 0, 255, 128]);
        let one = paint(&[a.clone(), b.clone()], (200, 100)).unwrap();
        let two = compose(&[a, b], (200, 100)).unwrap();
        assert_eq!((one.0, one.1, one.2), (two.0, two.1, two.2));
        assert!(one.3.iter().zip(&two.3).all(|(p, q)| p.iter().zip(q).all(|(x, y)| x.abs_diff(*y) <= 1)));
    }

    #[test]
    fn a_turned_picture_moves_by_less_than_a_pixel() {
        let two = [[0, 0, 0, 255], [200, 0, 0, 255]];
        assert_eq!(blend(&two, (2, 1), (0.25, 0.5)), [0, 0, 0, 255]);
        assert_eq!(blend(&two, (2, 1), (0.5, 0.5)), [100, 0, 0, 255]);
        assert_eq!(blend(&two, (2, 1), (0.75, 0.5)), [200, 0, 0, 255]);
        assert_eq!(blend(&[[200, 0, 0, 255], [0, 0, 0, 0]], (2, 1), (0.5, 0.5)), [200, 0, 0, 127]);
    }

    /// `cargo test --release -p VIEngine-hle minimap_cost -- --ignored --nocapture`
    #[test]
    #[ignore = "a measure, not a check"]
    fn minimap_cost() {
        let tile = Arc::new((0..512 * 512).map(|i| [i as u8, (i >> 8) as u8, 90, 255]).collect::<Vec<_>>());
        for (size, far) in [((2560, 1440), false), ((2560, 1440), true), ((3440, 1440), true)] {
            let (sw, sh) = (size.0 as f32, size.1 as f32);
            let clip = [0.012, 0.79, 325. / sw, 207. / sh];
            let began = Instant::now();
            for n in 0..200 {
                let mut all: Vec<Element> = (0..4)
                    .map(|i| Element {
                        kind: Kind::Image { width: 512, height: 512, rgba: tile.clone(), align: Align::Left, clip: Some(clip) },
                        place: [clip[0] + ((i % 2) as f32 * 512. - 350. + n as f32 * 0.1) / sw, clip[1] + ((i / 2) as f32 * 512. - 400.) / sh, 0., 513. / sh],
                        colour: [255; 4],
                        look: Look { turn: 0.3 + n as f32 * 0.01, pivot: [clip[0] + 162. / sw, clip[1] + 103. / sh], round: 0.01, ..Look::default() },
                    })
                    .collect();
                if far {
                    all.push(rect([0.8, 0.8, 0.15, 0.15], [1, 2, 3, 200]));
                }
                std::hint::black_box(compose(&all, size));
            }
            println!("{size:?} with a dashboard: {far}: {:?} a picture", began.elapsed() / 200);
        }
    }

    #[test]
    fn a_picture_made_smaller_is_the_mean_of_its_pixels() {
        let four = [[255, 0, 0, 255], [255, 0, 0, 255], [255, 0, 0, 0], [255, 0, 0, 0]];
        assert_eq!(sample(&four, (2, 2), (0.5, 0.5), (1.0, 1.0)), [255, 0, 0, 128]);
        assert_eq!(sample(&four, (2, 2), (0.2, 0.2), (0.1, 0.1)), [255, 0, 0, 255]);
    }
}

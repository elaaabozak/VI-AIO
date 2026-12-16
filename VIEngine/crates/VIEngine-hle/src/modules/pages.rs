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

use windows_sys::Win32::Foundation::RECT;
use windows_sys::Win32::Graphics::Gdi::{
    ANTIALIASED_QUALITY, BI_RGB, BITMAPINFO, BITMAPINFOHEADER, CreateCompatibleDC, CreateDIBSection, CreateFontW, DEFAULT_CHARSET,
    DIB_RGB_COLORS, DT_CENTER, DT_LEFT, DT_NOPREFIX, DT_RIGHT, DT_WORDBREAK, DeleteDC, DeleteObject, DrawTextW, FW_BOLD, FW_NORMAL,
    GdiFlush, SelectObject, SetBkMode, SetTextColor, TRANSPARENT,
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

/// Sizes are parts of the output: `place` is x, y, width and height, a
/// text's size and a rectangle's corners parts of its height.
#[derive(Clone, Debug, PartialEq)]
pub struct Element {
    pub kind: Kind,
    pub place: [f32; 4],
    /// Red, green, blue and how solid.
    pub colour: [u8; 4],
}

/// The most elements of one resource, and how often the picture is painted.
const MOST: usize = 256;
const EVERY: Duration = Duration::from_millis(50);

/// By resource and name, each with its number: later ones are drawn over earlier ones.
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
    if clip {*bounds=Some(rect)} else {e.place=rect}
    CHANGED.store(true,Ordering::Relaxed);
    true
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
        if used+rgba.len()>4*1024*1024 {return false}
    }
    if let Some((_, old)) = all.get_mut(&key) {
        if *old != element {
            *old = element;
            CHANGED.store(true, Ordering::Relaxed);
        }
        return true;
    }
    if all.keys().filter(|(r, _)| r == resource).count() >= MOST {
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
pub fn show() {
    static LAST: Mutex<(Option<Instant>, u64)> = Mutex::new((None, 0));
    let mut last = LAST.lock().unwrap_or_else(|e| e.into_inner());
    let output = OUTPUT.load(Ordering::Relaxed);
    if !(CHANGED.load(Ordering::Relaxed) || output != last.1) || last.0.is_some_and(|at| at.elapsed() < EVERY) {
        return;
    }
    CHANGED.store(false, Ordering::Relaxed);
    *last = (Some(Instant::now()), output);
    let mut all: Vec<(u64, Element)> = elements().values().cloned().collect();
    if all.is_empty() {
        viengine_gpu::overlay::pages(None);
        return;
    }
    all.sort_by_key(|(n, _)| *n);
    let size = if output == 0 { (1920, 1080) } else { ((output >> 32) as u32, output as u32) };
    let all: Vec<Element> = all.into_iter().map(|(_, e)| e).collect();
    let Some((at, width, height, pixels)) = paint(&all, size) else {
        viengine_gpu::overlay::pages(None);
        return;
    };
    let picture = Arc::new(pixels);
    viengine_gpu::overlay::pages(Some((
        at,
        Arc::new(move |w, h| {
            OUTPUT.store(u64::from(w) << 32 | u64::from(h), Ordering::Relaxed);
            // Another output: painted anew for it at the next turn of the scripts' thread.
            ((w, h) == size).then(|| (width, height, picture.as_ref().clone()))
        }),
    )));
}

/// `element`'s pixels on an output of `size`: left, top, right, bottom.
fn pixels_of(element: &Element, (w, h): (u32, u32)) -> [i32; 4] {
    let [mut x, y, mut ew, eh] = element.place;
    if let Kind::Image{width,height,align,..}=&element.kind {
        if ew<=0.0 {ew=eh*h as f32 * *width as f32 / (*height as f32*w.max(1) as f32);}
        x-=match align {Align::Right=>ew,Align::Center=>ew*0.5,_=>0.0};
    }
    let on = |v: f32, size: u32| (v * size as f32).round().clamp(0.0, size as f32) as i32;
    [on(x, w), on(y, h), on(x + ew.max(0.0), w), on(y + eh.max(0.0), h)]
}

type Painted = ((u32, u32), u32, u32, Vec<[u8; 4]>);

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
                for y in 0..eh {
                    for x in 0..ew {
                        let u=(r[0] as f32+x as f32+0.5)/sw;
                        let v=(r[1] as f32+y as f32+0.5)/sh;
                        if u<left || u>=left+wide || v<top || v>=top+high {continue}
                        let ix=(((u-x_start)/dw * *width as f32) as usize).min(width-1);
                        let iy=(((v-y_start)/dh * *height as f32) as usize).min(height-1);
                        let c=rgba[iy * *width + ix];
                        over(&mut out[(y0+y)*w+x0+x],c,e.colour[3] as f32 / 255.);
                    }
                }
            }
            Kind::Rect { radius } => {
                let radius = (radius.max(0.0) * size.1 as f32).min(ew.min(eh) as f32 / 2.0);
                for y in 0..eh {
                    let row = &mut out[(y0 + y) * w + x0..][..ew];
                    let dy = (radius - (y as f32 + 0.5)).max(y as f32 + 0.5 - (eh as f32 - radius)).max(0.0);
                    for (x, p) in row.iter_mut().enumerate() {
                        let dx = (radius - (x as f32 + 0.5)).max(x as f32 + 0.5 - (ew as f32 - radius)).max(0.0);
                        let cover = if dx > 0.0 && dy > 0.0 { (radius + 0.5 - dx.hypot(dy)).clamp(0.0, 1.0) } else { 1.0 };
                        over(p, e.colour, cover);
                    }
                }
            }
            Kind::Text { text, size: text_size, bold, align } => {
                let Some(cover) = text_cover(text, (ew, eh), (text_size * size.1 as f32).max(6.0) as i32, *bold, *align) else {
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

/// `colour`, covering `cover` of the pixel, over what it holds.
fn over(under: &mut [u8; 4], colour: [u8; 4], cover: f32) {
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

/// How much of each pixel `text` covers, broken into lines in a box of `size`:
/// GDI gives no alpha, so it writes white on black.
fn text_cover(text: &str, (w, h): (usize, usize), height: i32, bold: bool, align: Align) -> Option<Vec<u8>> {
    let text: Vec<u16> = text.encode_utf16().collect();
    if text.is_empty() || w * h > 1 << 26 {
        return None;
    }
    let face: Vec<u16> = "Segoe UI\0".encode_utf16().collect();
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
        let weight = if bold { FW_BOLD } else { FW_NORMAL };
        let font =
            CreateFontW(-height, 0, 0, 0, weight as i32, 0, 0, 0, DEFAULT_CHARSET as u32, 0, 0, ANTIALIASED_QUALITY as u32, 0, face.as_ptr());
        let old = (SelectObject(dc, bitmap), SelectObject(dc, font));
        SetBkMode(dc, TRANSPARENT as i32);
        SetTextColor(dc, 0x00FF_FFFF);
        let mut r = RECT { left: 0, top: 0, right: w as i32, bottom: h as i32 };
        let side = match align {
            Align::Left => DT_LEFT,
            Align::Center => DT_CENTER,
            Align::Right => DT_RIGHT,
        };
        DrawTextW(dc, text.as_ptr(), text.len() as i32, &mut r, side | DT_WORDBREAK | DT_NOPREFIX);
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
        Element { kind: Kind::Rect { radius: 0.0 }, place, colour }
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
        let cover = text_cover("VIEngine", (200, 40), 24, true, Align::Center).unwrap();
        assert!(cover.iter().any(|&c| c > 200) && cover[0] == 0);
    }
}

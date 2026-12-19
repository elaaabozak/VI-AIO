//! VI-SP: the loading screen, drawn by the runner itself over every frame it presents.
//!
//! From the title's first window until the title shows more than its menu screens, the
//! runner's overlay ([`viengine_gpu::overlay::show_loading`]) covers each presented frame with
//! an opaque picture painted here: the embedded VI loading artwork (or a server / sidecar
//! picture), a spinning ring with "Compiling shaders", and on the right a
//! bar with the real share of pipelines made ([`viengine_gpu::pipeline::loading_progress`]) and,
//! under it, how many of how many ("12 345 / 19 200").
//! The title's own screens (its profile / PLAYER prompt) are therefore never seen. When the
//! hold ends (the pipelines are made) startup input released
//! ([`confirm_now`]: the pad's A, through the runner's own pad state), and the cover goes
//! once the title draws its own loading screen or world (its draws per frame,
//! [`viengine_gpu::visp_draws_per_frame`]). `VI_LANG=fr` writes the text in French.
//!
//! Part of VI-SP, a modified version of LarpCity (GPL-3.0-or-later).

use std::sync::Arc;
use std::sync::atomic::{AtomicBool, AtomicU64, AtomicUsize, Ordering};
use std::time::{Duration, Instant};

use windows_sys::Win32::Foundation::{COLORREF, HWND, RECT};
use windows_sys::Win32::Graphics::Gdi::{
    ANTIALIASED_QUALITY, CLEARTYPE_QUALITY, BI_RGB, BITMAP, BITMAPINFO, BITMAPINFOHEADER, CreateCompatibleDC, CreateDIBSection, CreateFontW,
    DEFAULT_CHARSET, DIB_RGB_COLORS, DT_END_ELLIPSIS, DT_LEFT, DT_NOPREFIX, DT_RIGHT, DT_SINGLELINE, DT_VCENTER, DeleteDC, DeleteObject,
    DrawTextW, DT_CENTER, FW_BOLD, FW_NORMAL, GRADIENT_FILL_RECT_H, GRADIENT_FILL_RECT_V, GRADIENT_RECT, GdiFlush, GetObjectW, GradientFill,
    HALFTONE, HBITMAP, HDC, HFONT, SRCCOPY, SelectObject, SetBkMode, SetStretchBltMode, SetTextColor, StretchBlt, TRANSPARENT,
    TRIVERTEX,
};
use windows_sys::Win32::System::LibraryLoader::GetModuleHandleW;
use windows_sys::Win32::UI::WindowsAndMessaging::{self as wm, IMAGE_BITMAP, LR_CREATEDIBSECTION, LR_LOADFROMFILE, WS_CHILD};

/// The title's window (its title stays "VI-SP" / "VI-MP").
static PARENT: AtomicUsize = AtomicUsize::new(0);
/// Whether the hold was seen (the title's pipelines began).
static HOLD_SEEN: AtomicBool = AtomicBool::new(false);
static CLOSE_AT: AtomicU64 = AtomicU64::new(u64::MAX);
/// Whether the pipelines are made (the bar is full, "Starting the game").
static DONE: AtomicBool = AtomicBool::new(false);
/// Rotation of the loading ring, in degrees.
static ANGLE: AtomicU64 = AtomicU64::new(0);

/// Draws per frame from which the title shows more than its menu screens (its own loading
/// screen or its world); its profile screen draws about 11.
const SCENE_DRAWS: u64 = 40;
/// The cover goes at the latest this long after the pipelines are made.
const GIVE_UP_MS: u64 = 33_000;
/// Longest the cover stays without any hold seen (a title that never makes pipelines).
const NO_HOLD_MS: u64 = 120_000;
/// How often the picture is painted anew.
const EVERY: Duration = Duration::from_millis(150);

fn start() -> Instant {
    static START: std::sync::OnceLock<Instant> = std::sync::OnceLock::new();
    *START.get_or_init(Instant::now)
}

fn now_ms() -> u64 {
    start().elapsed().as_millis() as u64
}

/// Whether the title's intro movie may play (`bink`'s `BinkWait` keeps it on its frame
/// otherwise): once the pipelines are made, so the intro comes after the loading screen.
pub fn intro_may_play() -> bool {
    static RELEASED: AtomicBool = AtomicBool::new(false);
    if RELEASED.load(Ordering::Relaxed) {
        return true;
    }
    let may = DONE.load(Ordering::Relaxed) || !LOADING.load(Ordering::Relaxed);
    if may {
        // Once let go, never held again mid-movie.
        RELEASED.store(true, Ordering::Relaxed);
    }
    may
}

/// How long the intro is held without any pipeline made: a title that makes its
/// pipelines only after its intro is let go to play it.
const INTRO_NO_HOLD_MS: u64 = 15_000;

/// Whether the loading screen runs (it may hold the intro back).
static LOADING: AtomicBool = AtomicBool::new(false);

/// Pulses of A for the title's start screen: A held [`PRESS_MS`] of every [`PRESS_EVERY_MS`],
/// until the title opens its intro. The title sits on its start screen until a button comes on
/// its pad, and nothing else moves it on (the log shows no other change before the intro opens).
const PRESS_MS: u64 = 160;
const PRESS_EVERY_MS: u64 = 700;
/// The pulses stop this long after they began, whatever the title does (never A in its menus).
const PRESS_GIVE_UP_MS: u64 = 30_000;
static PRESS_FROM: AtomicU64 = AtomicU64::new(0);

/// Whether the title waits at its start screen: the pipelines are made and it has its input, and
/// its intro movie has not opened yet.
fn start_screen_waits() -> bool {
    DONE.load(Ordering::Relaxed)
        && (!solo() || PLAYED.load(Ordering::Relaxed))
        && !viengine_gpu::pipeline::holding_input()
        && !super::bink::intro_playing()
        && !super::bink::intro_over()
}

/// Solo with its loading screen: once the shaders are made, a "Play" button replaces the bar and
/// the title is started only when the player asks (click, Enter, Space; the pad's own A reaches
/// the title as it always did). A preload never reaches the start screen.
fn solo() -> bool {
    static SOLO: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
    *SOLO.get_or_init(|| {
        !multiplayer()
            && std::env::var_os("VI_BENCHMARK_OUT").is_none()
            && std::env::var("VI_VIMP_PREPARE").as_deref() != Ok("1")
            && std::env::var("VI_LOADING").map_or(true, |v| v.trim() != "0")
    })
}

/// Whether the player pressed "Play".
static PLAYED: AtomicBool = AtomicBool::new(false);
/// Whether the cursor is over the button.
static HOVER: AtomicBool = AtomicBool::new(false);


fn meter(w: i32) -> (i32, i32) {
    ((w as f64 * 0.732).round() as i32, (w as f64 * 0.972).round() as i32)
}

fn play_bounds(w: i32, h: i32) -> (i32, i32, i32, i32) {
    let px = |v: f64| (v * (h as f64 / 1080.0).max(0.5)) as i32;
    let right = meter(w).1;
    let cy = h - px(70.0);
    ((right - px(184.0)).max(0), cy - px(25.0), right, cy + px(25.0))
}

struct Frame {
    offset: (u32, u32),
    size: (u32, u32),
    canvas: (u32, u32),
}

impl Frame {
    fn new((bw, bh): (u32, u32), [cw, ch]: [u32; 2], selected: Option<(u32, u32)>) -> Self {
        let (rw, rh) = selected.unwrap_or((bw, bh));
        let fit = (cw as f64 / rw as f64).min(ch as f64 / rh as f64);
        let fit = if selected.is_some() { fit.min(1.0) } else { fit };
        let w = ((rw as f64 * fit * bw as f64 / cw as f64).round() as u32).min(bw);
        let h = ((rh as f64 * fit * bh as f64 / ch as f64).round() as u32).min(bh);
        let scale = (w as f64 / rw as f64).max(h as f64 / rh as f64);
        Self {
            offset: ((bw-w)/2, (bh-h)/2),
            size: (w,h),
            canvas: ((rw as f64 * scale).round() as u32, (rh as f64 * scale).round() as u32),
        }
    }

    fn current(w: u32, h: u32) -> Self {
        let client = viengine_gpu::overlay::loading_client().filter(|[x,y]| *x > 0 && *y > 0).unwrap_or([w,h]);
        Self::new((w,h), client, selected_size())
    }
}

fn selected_size() -> Option<(u32,u32)> {
    static SIZE: std::sync::OnceLock<Option<(u32,u32)>> = std::sync::OnceLock::new();
    *SIZE.get_or_init(|| {
        let size = std::env::var("VI_LOADING_SIZE").ok()?;
        let (w,h) = size.split_once('x')?;
        let pair = (w.parse().ok()?, h.parse().ok()?);
        matches!(pair, (320..=16384, 180..=8640)).then_some(pair)
    })
}


/// Whether the "Play" button is shown and waits for the player.
/// Whether the mouse is the player's, not the game's: from the cover's start until "Play" is pressed.
pub fn mouse_free() -> bool {
    LOADING.load(Ordering::Relaxed) && solo() && !PLAYED.load(Ordering::Relaxed)
}

/// A real press of A on a pad starts the game from the "Play" button.
pub fn pad_pressed_play() {
    if accept_solo_play() {
        tracing::info!("start screen: the player pressed Play on a pad");
    }
}

fn accept_solo_play() -> bool {
    if !play_waits() { return false; }
    // Signal the launcher before the title can advance to Bink.
    stop_music();
    !PLAYED.swap(true, Ordering::Release)
}

fn play_waits() -> bool {
    DONE.load(Ordering::Relaxed)
        && solo()
        && !PLAYED.load(Ordering::Relaxed)
        && !super::bink::intro_playing()
        && !super::bink::intro_over()
}

/// Hover and press of the "Play" button, read from the host (the title has no use for them).
fn poll_play() {
    use windows_sys::Win32::Foundation::{POINT, RECT as Rect};
    use windows_sys::Win32::Graphics::Gdi::ScreenToClient;
    use windows_sys::Win32::UI::Input::KeyboardAndMouse::{GetAsyncKeyState, VK_LBUTTON, VK_RETURN, VK_SPACE};
    if !play_waits() || !foreground() {
        HOVER.store(false, Ordering::Relaxed);
        return;
    }
    let hwnd = PARENT.load(Ordering::Relaxed) as HWND;
    if hwnd.is_null() {
        return;
    }
    let mut over = false;
    // SAFETY: plain queries on the title's window and the cursor; failures leave `over` false.
    unsafe {
        let mut at = POINT { x: 0, y: 0 };
        let mut client: Rect = std::mem::zeroed();
        if wm::GetCursorPos(&mut at) != 0 && ScreenToClient(hwnd, &mut at) != 0 && wm::GetClientRect(hwnd, &mut client) != 0 {
            let (w, h) = ((client.right - client.left) as f64, (client.bottom - client.top) as f64);
            if w > 0.0 && h > 0.0 {
                let frame = Frame::current(w as u32, h as u32);
                let (l,t,r,b) = play_bounds(frame.size.0 as i32, frame.size.1 as i32);
                over = (l..r).contains(&(at.x - frame.offset.0 as i32))
                    && (t..b).contains(&(at.y - frame.offset.1 as i32));
            }
        }
        HOVER.store(over, Ordering::Relaxed);
        let clicked = over && GetAsyncKeyState(i32::from(VK_LBUTTON)) < 0;
        let key = GetAsyncKeyState(i32::from(VK_RETURN)) < 0 || GetAsyncKeyState(i32::from(VK_SPACE)) < 0;
        if (clicked || key) && accept_solo_play() {
            tracing::info!(clicked, key, "start screen: the player pressed Play");
        }
    }
}

/// Whether the pad readings handed to the title carry a pulse of A now.
pub fn start_press() -> bool {
    // No window query here: this runs on the title's own thread, where USER32 calls crashed. The
    // mouse and keys are read by the loading thread ([`poll_play`]).
    if !start_screen_waits() {
        return false;
    }
    let t = now_ms();
    let from = match PRESS_FROM.compare_exchange(0, t.max(1), Ordering::AcqRel, Ordering::Acquire) {
        Ok(_) => {
            tracing::info!("start screen: the title waits for a button, pulses of A on its pad readings begin");
            t.max(1)
        }
        Err(from) => from,
    };
    if t.saturating_sub(from) > PRESS_GIVE_UP_MS {
        return false;
    }
    t.saturating_sub(from) % PRESS_EVERY_MS < PRESS_MS
}

/// The ring's and the bar's moving picture, painted for each present (the display's rate):
/// a neon ring turning on the clock, and a retro neon tube of segments that fill and glow in the
/// bar's colours. A tile across the bottom, transparent where nothing is drawn.
fn live(width: u32, height: u32) -> Option<viengine_gpu::overlay::SceneTile> {
    let f = Frame::current(width, height);
    let mut tile = live_frame(f.canvas.0, f.canvas.1)?;
    let map = |y: u32| (y as f64 * f.size.1 as f64 / f.canvas.1 as f64).round() as u32;
    let top = map(tile.origin.1);
    let rows = map(tile.origin.1 + tile.size.1) - top;
    tile.origin = (f.offset.0, f.offset.1 + top);
    Some(viengine_gpu::overlay::fit_loading(tile, (f.size.0, rows)))
}

fn live_frame(width: u32, height: u32) -> Option<viengine_gpu::overlay::SceneTile> {
    if width < 64 || height < 36 {
        return None;
    }
    let (w, h) = (width as i32, height as i32);
    let scale = (h as f64 / 1080.0).max(0.5);
    let px = |v: f64| (v * scale) as i32;
    let cy = h - px(70.0);
    let band = px(40.0);
    let (top, bottom) = ((cy - band).max(0), (cy + band).min(h));
    if bottom <= top {
        return None;
    }
    let mut pixels = vec![[0u8; 4]; (w * (bottom - top)) as usize];
    let t = now_ms();
    let secs = (t % 100000) as f32 / 1000.0;
    let at = |x: i32, y: i32| ((y - top) * w + x) as usize;

    // The ring: one turn in 1.4 s, from the clock, so it never steps. Not while the "Play" button waits.
    let waiting = DONE.load(Ordering::Relaxed) && solo() && !PLAYED.load(Ordering::Relaxed);
    if !waiting {
        let (cx, rad) = (px(68.0), px(16.0).max(6));
        let a0 = (t % 1400) as f32 / 1400.0 * std::f32::consts::TAU;
        let radius = rad as f32;
        let half = radius * 0.145;
        for y in (cy - 2 * rad).max(top)..(cy + 2 * rad).min(bottom) {
            for x in (cx - 2 * rad).max(0)..(cx + 2 * rad).min(w) {
                let (dx, dy) = ((x - cx) as f32 + 0.5, (y - cy) as f32 + 0.5);
                let d = (dx.hypot(dy) - radius).abs();
                let u = (dy.atan2(dx) - a0).rem_euclid(std::f32::consts::TAU) / std::f32::consts::TAU;
                let cyan = (1.0 - ((u - 0.45) * 3.2).abs()).max(0.0);
                let pink = (1.0 - ((u - 0.79) * 4.6).abs()).max(0.0);
                let color = [74. + 6. * cyan + 181. * pink, 65. + 170. * cyan + 40. * pink, 98. + 150. * cyan + 84. * pink];
                let alpha = (half + 0.5 - d).clamp(0., 1.).max(0.24 * (-d * d / (12. * half * half)).exp());
                pixels[at(x, y)] = [color[0] as u8, color[1] as u8, color[2] as u8, (alpha * 255.) as u8];
            }
        }
    }

    // The bar (`draw_meter`). None once the shaders are made.
    let done = DONE.load(Ordering::Relaxed);
    let (_, total) = viengine_gpu::pipeline::loading_progress();
    if !connecting() && total > 0 && !done {
        let share = bar_share(t) as f32;
        draw_meter(&mut pixels, w, h, top, bottom, share, secs);
    }
    Some(viengine_gpu::overlay::SceneTile { origin: (0, top as u32), size: (width, (bottom - top) as u32), pixels })
}

/// A number from 0 to 1 for spark `n` of burst `turn`, the same at every present (`salt`: which of its traits).
fn spark(n: u32, turn: u32, salt: u32) -> f32 {
    let mut x = n.wrapping_mul(0x9E37_79B1) ^ turn.wrapping_mul(0x85EB_CA77) ^ salt.wrapping_mul(0xC2B2_AE3D);
    x = (x ^ (x >> 15)).wrapping_mul(0x2C1B_3C6D);
    x = (x ^ (x >> 12)).wrapping_mul(0x297A_2D39);
    ((x ^ (x >> 15)) & 0xFFFF) as f32 / 65535.0
}

/// The neon bar: pink, then cyan, light along its rim, and a white burst where the two meet that
/// throws short-lived sparks every way. Nothing in it turns.
fn draw_meter(pixels: &mut [[u8;4]], w: i32, h: i32, top: i32, bottom: i32, share: f32, secs: f32) {
    let scale = (h as f64 / 1080.0).max(0.5);
    let px = |v: f64| (v * scale) as i32;
    let cy = h - px(70.0);
    let at = |x: i32, y: i32| ((y - top) * w + x) as usize;
    let (left, right) = meter(w);
    let barw = (right - left) as f32;
    let radius = (px(5.0).max(2) as f32).min(barw * 0.5);
    let glow = px(7.0).max(3) as f32;
    let (first, last) = (left as f32 + radius, right as f32 - radius);
    let fill_w = barw * share;
    let fill_end = (left as f32 + fill_w - radius).max(first);
    // Where pink meets cyan. On a short fill everything about it is smaller, so it never is a blob.
    let head = left as f32 + fill_w * 0.60;
    let grown = (fill_w / (glow * 16.0)).clamp(0.0, 1.0);
    let burst = (0.86 + 0.09 * (secs * 11.0).sin() + 0.05 * (secs * 27.0).sin()) * (0.35 + 0.65 * grown);
    let flare_w = glow * (0.5 + 1.1 * grown);
    let reach = glow * 3.2;
    for y in (cy - (radius + reach) as i32).max(top)..(cy + (radius + reach) as i32 + 1).min(bottom) {
        let dy = (y - cy) as f32;
        for x in (left - reach as i32).max(0)..(right + reach as i32).min(w) {
            let xf = x as f32 + 0.5;
            // The dim track.
            let d_track = (xf - xf.clamp(first, last)).hypot(dy) - radius;
            let track = (0.5 - d_track).clamp(0.0, 1.0) * 0.78;
            let mut alpha = track;
            let mut premultiplied = [70.0 * track, 73.0 * track, 92.0 * track];
            if fill_w > 0.5 {
                let d_fill = (xf - xf.clamp(first, fill_end)).hypot(dy) - radius;
                if d_fill < reach {
                    let along = ((xf - left as f32) / fill_w.max(1.0)).clamp(0.0, 1.0);
                    // Hot pink that pales towards the meeting point, then straight to cyan.
                    let pale = (along / 0.60).clamp(0.0, 1.0).powi(3);
                    let to_cyan = ((xf - head) / (glow * 0.9) + 0.5).clamp(0.0, 1.0);
                    let far = ((along - 0.60) / 0.40).clamp(0.0, 1.0);
                    let pink = [252.0, 42.0 + 96.0 * pale, 150.0 + 62.0 * pale];
                    let cyan = [64.0 + 40.0 * far, 190.0 + 50.0 * far, 246.0 + 6.0 * far];
                    let mix = |c: usize| pink[c] + (cyan[c] - pink[c]) * to_cyan;
                    let base = [mix(0), mix(1), mix(2)];
                    // A light running along the bar, fast.
                    let run = (secs * 1.5).fract() * (fill_w + glow * 16.0) - glow * 8.0;
                    let sweep = (-((xf - left as f32 - run) / (glow * 3.0)).powi(2)).exp() * 0.32;
                    let rim = (-((d_fill + radius * 0.24) / (radius * 0.20)).powi(2)).exp() * 0.62;
                    let flare = (-((xf - head) / flare_w).powi(2)).exp() * burst;
                    let body = (0.5 - d_fill).clamp(0.0, 1.0);
                    let white = (1.0 - (1.0 - rim) * (1.0 - sweep) * (1.0 - 0.96 * flare)).clamp(0.0, 1.0);
                    for c in 0..3 {
                        let lit = base[c] + (255.0 - base[c]) * white;
                        premultiplied[c] = lit * body + premultiplied[c] * (1.0 - body);
                    }
                    alpha = body + alpha * (1.0 - body);
                    // The halo in the bar's colour, whiter and wider at the burst.
                    let wide = glow * (1.0 + 0.55 * flare);
                    let halo = ((0.50 + 0.34 * flare) * (-(d_fill.max(0.0) / wide).powi(2)).exp()).clamp(0.0, 1.0);
                    for c in 0..3 {
                        let tint = base[c] + ([244.0, 206.0, 255.0][c] - base[c]) * 0.6 * flare;
                        premultiplied[c] += tint * halo * (1.0 - alpha);
                    }
                    alpha += halo * (1.0 - alpha);
                }
            }
            if alpha <= 0.004 {
                continue;
            }
            pixels[at(x, y)] = [
                (premultiplied[0] / alpha).min(255.0) as u8,
                (premultiplied[1] / alpha).min(255.0) as u8,
                (premultiplied[2] / alpha).min(255.0) as u8,
                (alpha * 255.0) as u8,
            ];
        }
    }
    if fill_w < radius * 2.0 {
        return;
    }
    // The sparks: each lives a third to four fifths of a second, then is thrown again another way.
    let room = (cy - top).min(bottom - cy) as f32 - 2.0;
    for n in 0..46u32 {
        let life = 0.34 + 0.46 * spark(n, 0, 1);
        let clock = secs / life + spark(n, 0, 2);
        let (turn, age) = (clock as u32, clock.fract());
        let angle = std::f32::consts::TAU * spark(n, turn, 3);
        let power = spark(n, turn, 4);
        // Fast out, then slowing down.
        let gone = 1.0 - (1.0 - age) * (1.0 - age);
        let far = glow * (1.2 + 7.0 * power * power) * gone * (0.45 + 0.55 * grown);
        let x = head + (spark(n, turn, 5) - 0.5) * flare_w + angle.cos() * far * 1.35;
        let y = cy as f32 + (angle.sin() * far).clamp(-room, room);
        let light = (1.0 - age).powf(0.8) * (0.45 + 0.55 * spark(n, turn, 6));
        let size = (glow * (0.12 + 0.20 * spark(n, turn, 7).powi(2))).max(0.85);
        let color = match n % 4 {
            0 => [255.0, 150.0, 220.0],
            1 => [190.0, 236.0, 255.0],
            _ => [255.0, 244.0, 255.0],
        };
        let d = (size * 2.2).ceil() as i32;
        for yy in (y as i32 - d).max(top)..=(y as i32 + d).min(bottom - 1) {
            for xx in (x as i32 - d).max(0)..=(x as i32 + d).min(w - 1) {
                let r = (xx as f32 + 0.5 - x).hypot(yy as f32 + 0.5 - y) / size;
                let a = light * (-r * r).exp();
                if a <= 0.01 {
                    continue;
                }
                let p = &mut pixels[at(xx, yy)];
                let old = p[3] as f32 / 255.0 * (1.0 - a);
                for c in 0..3 {
                    p[c] = ((p[c] as f32 * old + color[c] * a) / (old + a)) as u8;
                }
                p[3] = ((old + a) * 255.0) as u8;
            }
        }
    }
}

/// The share the bar shows: the real one, eased so that it glides between the counts.
static SHOWN_SHARE: AtomicU64 = AtomicU64::new(0);
static SHOWN_AT: AtomicU64 = AtomicU64::new(0);
fn bar_share(t: u64) -> f64 {
    let (made, total) = viengine_gpu::pipeline::loading_progress();
    let target = if DONE.load(Ordering::Relaxed) {
        1.0
    } else if total == 0 {
        0.0
    } else {
        (made as f64 / total as f64).clamp(0.0, 1.0)
    };
    let last = SHOWN_AT.swap(t.max(1), Ordering::Relaxed);
    let shown = f64::from_bits(SHOWN_SHARE.load(Ordering::Relaxed));
    let next = if last == 0 {
        target
    } else {
        let dt = t.saturating_sub(last) as f64 / 1000.0;
        shown + (target - shown) * (1.0 - (-dt / 0.2).exp())
    };
    SHOWN_SHARE.store(next.to_bits(), Ordering::Relaxed);
    next
}

/// Whether the moving parts are registered with the overlay.
static LIVE_ON: AtomicBool = AtomicBool::new(false);

/// Puts the cover (and, once, its moving parts) on screen.
fn show_cover(painter: &viengine_gpu::overlay::Painter) {
    viengine_gpu::overlay::show_loading(painter.clone());
    if !LIVE_ON.swap(true, Ordering::Relaxed) {
        viengine_gpu::overlay::loading_live(Some(Arc::new(live)));
    }
}

/// Takes the cover and its moving parts off the screen.
fn hide_cover() {
    LIVE_ON.store(false, Ordering::Relaxed);
    viengine_gpu::overlay::loading_live(None);
    viengine_gpu::overlay::hide_loading();
}

/// Whether the loading screen is over (the benchmark waits for it).
pub fn cover_gone() -> bool {
    !LOADING.load(Ordering::Relaxed)
}

/// Whether `hwnd` is the title's window (its title stays "VI-SP" / "VI-MP").
pub fn is_title_window(hwnd: HWND) -> bool {
    !hwnd.is_null() && PARENT.load(Ordering::Relaxed) == hwnd as usize
}

/// The launcher's language (`VI_LANG`): 0 English, 1 French, 2 Russian.
fn lang() -> u8 {
    match std::env::var("VI_LANG").map(|v| v.trim().to_ascii_lowercase()).as_deref() {
        Ok("fr") => 1,
        Ok("ru") => 2,
        Ok("it") => 3,
        Ok("es") => 4,
        Ok("de") => 5,
        _ => 0,
    }
}

/// Whether the game was started from VI-MP (`VI_MODE=mp`), or runs as VI-MP's own game
/// program (`Content\bin\VI-MP.exe`: the same program as VI-SP.exe under another name, so both
/// share the shader and pipeline caches): its window then has VI-MP's title and icon.
fn connecting() -> bool {
    static JOIN: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
    *JOIN.get_or_init(|| multiplayer() && std::env::var("VI_VIMP_PREPARE").as_deref() != Ok("1"))
}

fn multiplayer() -> bool {
    std::env::var("VI_MODE").is_ok_and(|m| m.trim().eq_ignore_ascii_case("mp"))
        || std::env::current_exe()
            .ok()
            .and_then(|e| e.file_stem().map(|s| s.to_string_lossy().to_ascii_lowercase()))
            .is_some_and(|s| s.starts_with("vi-mp"))
}

/// The title's window text: "VI-SP" in solo, "VI-MP" from VI-MP.
pub fn window_title() -> &'static str {
    "VIEngine"
}

// --- The loading music: VI's launcher plays it (hidden) while this screen shows, and
// stops on solo Play or when the multiplayer cover goes away.
fn stop_music() {
    static SENT: AtomicBool = AtomicBool::new(false);
    if SENT.load(Ordering::Acquire) { return; }
    use windows_sys::Win32::System::Threading::{EVENT_MODIFY_STATE, OpenEventW, SetEvent};
    let name = wide(r"Local\VIEngine.MusicStop");
    // SAFETY: a NUL-terminated name; the handle is closed at once.
    unsafe {
        let event = OpenEventW(EVENT_MODIFY_STATE, 0, name.as_ptr());
        if !event.is_null() {
            if SetEvent(event) != 0 {
                SENT.store(true, Ordering::Release);
                tracing::info!("VIEngine: launcher music stop signalled");
            }
            windows_sys::Win32::Foundation::CloseHandle(event);
        }
    }
}

const WORLD_WAIT_MS: u64 = 240_000;
static WORLD_READY: AtomicBool = AtomicBool::new(false);
/// The line a server's script shows while the player joins ("": our own).
static STATUS: std::sync::Mutex<String> = std::sync::Mutex::new(String::new());
pub fn set_status(text: &str) {
    text.clone_into(&mut STATUS.lock().unwrap_or_else(|e| e.into_inner()));
}
pub fn mark_world_ready() {
    if WORLD_READY.swap(true, Ordering::AcqRel) { return; }
    use windows_sys::Win32::System::Threading::{CreateEventW, SetEvent};
    let name = wide(r"Local\VIMP.InWorld");
    // The launcher keeps the game silent until this event is set. It stays with this process.
    // SAFETY: a NUL-terminated name; the handle is kept on purpose.
    unsafe {
        let event = CreateEventW(std::ptr::null(), 1, 0, name.as_ptr());
        if event.is_null() || SetEvent(event) == 0 {
            tracing::warn!("VIMP: the launcher was not told that the player is in the world");
        }
    }
}
pub fn in_world() -> bool { WORLD_READY.load(Ordering::Acquire) }

/// A server's script keeps its loading screen after the player is in the world, until it says go
/// (`SetLoadingScreenHeld`, `ShutdownLoadingScreen`; VIMPFreeroam: until its menu shows. User,
/// 2026-12-18 12:24). Never longer than [`HOLD_MOST_MS`] in the world: a script that forgets is no trap.
static HELD: AtomicBool = AtomicBool::new(false);
/// When the player was first in the world while it was held (ms of the cover's clock), `u64::MAX` none.
static HELD_SINCE: AtomicU64 = AtomicU64::new(u64::MAX);
const HOLD_MOST_MS: u64 = 60_000;
/// Keeps (`true`) or lets go (`false`) the server's loading screen once the player is in the world.
pub fn hold_cover(on: bool) {
    if HELD.swap(on, Ordering::AcqRel) != on {
        tracing::info!(held = on, "VIEngine loading screen: a server's script holds it until it says go");
    }
    if !on {
        HELD_SINCE.store(u64::MAX, Ordering::Relaxed);
    }
}
/// Whether the cover still stays for a script, at `t`.
fn held_by_script(t: u64) -> bool {
    if !HELD.load(Ordering::Acquire) {
        return false;
    }
    let since = HELD_SINCE.load(Ordering::Relaxed);
    if since == u64::MAX {
        HELD_SINCE.store(t, Ordering::Relaxed);
        return true;
    }
    if t.saturating_sub(since) >= HOLD_MOST_MS {
        HELD.store(false, Ordering::Release);
        tracing::warn!("VIEngine loading screen: a server's script held it a minute in the world and never said go; it goes");
        return false;
    }
    true
}



// --- The time left: pipelines made per second over the last [`RATE_WINDOW_MS`], the
// estimate eased so it does not jump; shown after [`ESTIMATE_AFTER_MS`] of data.
const RATE_WINDOW_MS: u64 = 45_000;
const ESTIMATE_AFTER_MS: u64 = 10_000;
/// Seconds left as shown (eased), u64::MAX while estimating.
static ETA_S: AtomicU64 = AtomicU64::new(u64::MAX);

fn estimate(t: u64, made: u64, of: u64) {
    use std::collections::VecDeque;
    static SAMPLES: std::sync::Mutex<VecDeque<(u64, u64)>> = std::sync::Mutex::new(VecDeque::new());
    static FIRST: AtomicU64 = AtomicU64::new(u64::MAX);
    if of == 0 {
        return;
    }
    let mut samples = SAMPLES.lock().unwrap_or_else(|e| e.into_inner());
    if samples.back().is_some_and(|&(_, m)| made < m) {
        samples.clear(); // a new count (the pipelines began again)
        ETA_S.store(u64::MAX, Ordering::Relaxed);
        FIRST.store(u64::MAX, Ordering::Relaxed);
    }
    samples.push_back((t, made));
    while samples.front().is_some_and(|&(t0, _)| t0 + RATE_WINDOW_MS < t) {
        samples.pop_front();
    }
    let first = FIRST.load(Ordering::Relaxed);
    if first == u64::MAX {
        FIRST.store(t, Ordering::Relaxed);
        return;
    }
    let (t0, m0) = samples[0];
    if t < first + ESTIMATE_AFTER_MS || t <= t0 || made <= m0 {
        return;
    }
    let rate = (made - m0) as f64 / ((t - t0) as f64 / 1000.0);
    let left = (of.saturating_sub(made)) as f64 / rate;
    let shown = ETA_S.load(Ordering::Relaxed);
    let next = if shown == u64::MAX {
        left
    } else {
        // Eased toward the new estimate, also counting down between samples.
        let prev = shown as f64 - EVERY.as_secs_f64();
        prev + (left - prev) * 0.03
    };
    ETA_S.store(next.max(1.0) as u64, Ordering::Relaxed);
}

/// "About 12 min remaining" (rounded: seconds under a minute, then minutes, then "1 h 05").
fn time_left(lang: u8) -> String {
    let s = ETA_S.load(Ordering::Relaxed);
    if s == u64::MAX {
        return match lang {
            1 => "Estimation du temps restant...".into(),
            2 => "Оценка оставшегося времени...".into(),
            3 => "Stima del tempo rimanente...".into(),
            4 => "Calculando el tiempo restante...".into(),
            5 => "Restzeit wird geschätzt...".into(),
            _ => "Estimating time remaining...".into(),
        };
    }
    let amount = if s < 60 {
        format!("{} s", s.div_ceil(5) * 5)
    } else if s < 3_600 {
        format!("{} min", s.div_ceil(60))
    } else {
        let m = s.div_ceil(60);
        format!("{} h {:02}", m / 60, m % 60)
    };
    match lang {
        1 => format!("Environ {amount} restantes"),
        2 => format!("Осталось примерно {}", amount.replace("min", "мин").replace(" s", " с").replace(" h ", " ч ")),
        3 => format!("Circa {amount} rimanenti"),
        4 => format!("Quedan unos {amount}"),
        5 => format!("Noch etwa {amount}"),
        _ => format!("About {amount} remaining"),
    }
}

/// 12345 -> "12 345" (a space between thousands).
fn grouped(n: u64) -> String {
    let digits = n.to_string();
    let mut out = String::new();
    for (i, c) in digits.chars().enumerate() {
        if i > 0 && (digits.len() - i) % 3 == 0 {
            out.push(' ');
        }
        out.push(c);
    }
    out
}

fn wide(s: &str) -> Vec<u16> {
    s.encode_utf16().chain(std::iter::once(0)).collect()
}

fn rgb(r: u8, g: u8, b: u8) -> COLORREF {
    r as u32 | (g as u32) << 8 | (b as u32) << 16
}

/// The dark ink of the "Play" button: white is not readable on the logo's cyan. Drawn without a shadow.
fn play_ink() -> COLORREF {
    rgb(10, 26, 38)
}

/// The loading picture (loaded once; null when none): a joined VI-MP server's image takes
/// priority, then the VI artwork embedded in the executable, then a `loading.bmp` sidecar.
fn picture() -> HBITMAP {
    static PICTURE: AtomicUsize = AtomicUsize::new(usize::MAX);
    let p = PICTURE.load(Ordering::Relaxed);
    if p != usize::MAX {
        return p as HBITMAP;
    }
    let server = std::env::var_os("VI_LOADING_IMAGE").map(std::path::PathBuf::from).filter(|p| p.exists());
    let from_file = |path: &std::path::Path| {
        let w = wide(&path.to_string_lossy());
        // SAFETY: a NUL-terminated path; the bitmap is kept for the process.
        unsafe {
            wm::LoadImageW(std::ptr::null_mut(), w.as_ptr(), IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION) as HBITMAP
        }
    };
    let bmp = if let Some(path) = server.as_deref() {
        from_file(path)
    } else if connecting() {
        std::ptr::null_mut()
    } else {
        // Resource 3 is the supplied VI loading artwork embedded by `vi-sp.rc`.
        // SAFETY: the executable module owns this numeric bitmap resource for the process lifetime.
        let bundled = unsafe {
            wm::LoadImageW(GetModuleHandleW(std::ptr::null()), 3usize as *const u16, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION) as HBITMAP
        };
        #[cfg(test)]
        let bundled = if bundled.is_null() { from_file(&std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../apps/viengine/resources/shader-screen.bmp")) } else { bundled };
        if !bundled.is_null() {
            bundled
        } else {
            std::env::current_exe()
                .ok()
                .map(|e| e.with_file_name("loading.bmp"))
                .filter(|p| p.exists())
                .map_or(std::ptr::null_mut(), |path| from_file(&path))
        }
    };
    PICTURE.store(bmp as usize, Ordering::Relaxed);
    bmp
}

fn gradient(dc: HDC, r: &RECT, a: (u8, u8, u8), b: (u8, u8, u8), vertical: bool) {
    let v = [
        TRIVERTEX { x: r.left, y: r.top, Red: (a.0 as u16) << 8, Green: (a.1 as u16) << 8, Blue: (a.2 as u16) << 8, Alpha: 0 },
        TRIVERTEX { x: r.right, y: r.bottom, Red: (b.0 as u16) << 8, Green: (b.1 as u16) << 8, Blue: (b.2 as u16) << 8, Alpha: 0 },
    ];
    let g = GRADIENT_RECT { UpperLeft: 0, LowerRight: 1 };
    // SAFETY: two vertices and one rectangle, on a DC of ours.
    unsafe {
        GradientFill(dc, v.as_ptr(), 2, (&raw const g).cast(), 1, if vertical { GRADIENT_FILL_RECT_V } else { GRADIENT_FILL_RECT_H });
    }
}

fn font(height: i32, weight: i32) -> HFONT {
    font_of(height, weight, CLEARTYPE_QUALITY as u32)
}

fn font_of(height: i32, weight: i32, quality: u32) -> HFONT {
    // Softer faces: Segoe UI Semilight for text, Semibold (at normal weight) where bold was asked.
    let face = wide(if weight >= 600 { "Segoe UI Semibold" } else { "Segoe UI Semilight" });
    // SAFETY: a NUL-terminated face name.
    unsafe { CreateFontW(height, 0, 0, 0, FW_NORMAL as i32, 0, 0, 0, DEFAULT_CHARSET as u32, 0, 0, quality, 0, face.as_ptr()) }
}

fn text(dc: HDC, s: &str, r: RECT, format: u32, color: COLORREF) {
    if s.is_empty() { return; }
    use windows_sys::Win32::Graphics::Gdi::{GetCurrentObject, OBJ_FONT, LOGFONTW, CreateFontIndirectW};
    let (w,h) = (r.right-r.left,r.bottom-r.top);
    if w <= 0 || h <= 0 { return; }
    // Supersample only glyph rectangles; keep the rest of the output at native size.
    unsafe {
        let mut lf: LOGFONTW = std::mem::zeroed();
        let mut bi: BITMAPINFO = std::mem::zeroed();
        let mut bits = std::ptr::null_mut();
        let tmp = CreateCompatibleDC(dc);
        if tmp.is_null() || GetObjectW(GetCurrentObject(dc,OBJ_FONT as u32),size_of::<LOGFONTW>() as i32,(&raw mut lf).cast()) == 0 {
            if !tmp.is_null() { DeleteDC(tmp); }
            return draw_text(dc,s,r,format,color);
        }
        let k = 3;
        bi.bmiHeader.biSize = size_of::<BITMAPINFOHEADER>() as u32;
        bi.bmiHeader.biWidth = w*k;
        bi.bmiHeader.biHeight = -h*k;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        lf.lfHeight *= k;
        let face = CreateFontIndirectW(&lf);
        let bmp = CreateDIBSection(tmp,&bi,DIB_RGB_COLORS,&mut bits,std::ptr::null_mut(),0);
        if !face.is_null() && !bmp.is_null() {
            let prev = SelectObject(tmp,bmp);
            let old = SelectObject(tmp,face);
            SetBkMode(tmp,TRANSPARENT as i32);
            StretchBlt(tmp,0,0,w*k,h*k,dc,r.left,r.top,w,h,SRCCOPY);
            draw_text(tmp,s,RECT{left:0,top:0,right:w*k,bottom:h*k},format,color);
            let mode = SetStretchBltMode(dc,HALFTONE);
            StretchBlt(dc,r.left,r.top,w,h,tmp,0,0,w*k,h*k,SRCCOPY);
            SetStretchBltMode(dc,mode);
            SelectObject(tmp,old);
            SelectObject(tmp,prev);
        } else {
            draw_text(dc,s,r,format,color);
        }
        if !face.is_null() { DeleteObject(face); }
        if !bmp.is_null() { DeleteObject(bmp); }
        DeleteDC(tmp);
    }
}

fn draw_text(dc: HDC, s: &str, mut r: RECT, format: u32, color: COLORREF) {
    let w: Vec<u16> = s.encode_utf16().collect();
    // An empty text has a dangling pointer, which DrawTextW reads: nothing to draw.
    if w.is_empty() {
        return;
    }
    // SAFETY: a DC of ours, the text's length given.
    unsafe {
        let mut shadow = RECT { left: r.left + 2, top: r.top + 2, right: r.right + 2, bottom: r.bottom + 2 };
        if format & DT_RIGHT == 0 && color != play_ink() {
            SetTextColor(dc, rgb(15, 8, 22));
            DrawTextW(dc, w.as_ptr(), w.len() as i32, &mut shadow, format);
        }
        SetTextColor(dc, color);
        DrawTextW(dc, w.as_ptr(), w.len() as i32, &mut r, format);
    }
}

/// Blend a soft neon glow into the painted frame (RGB order); avoids blocky GDI sparkle pixels.
#[allow(dead_code)]
fn soft_glow(bits: *mut core::ffi::c_void, width: i32, height: i32, cx: i32, cy: i32, radius: i32, color: (u8, u8, u8), strength: f32) {
    if bits.is_null() || radius <= 0 {
        return;
    }
    let radius_sq = (radius * radius) as f32;
    let pixels = bits.cast::<u8>();
    for y in (cy - radius).max(0)..(cy + radius).min(height) {
        for x in (cx - radius).max(0)..(cx + radius).min(width) {
            let distance_sq = ((x - cx) * (x - cx) + (y - cy) * (y - cy)) as f32;
            if distance_sq >= radius_sq {
                continue;
            }
            let falloff = 1.0 - distance_sq / radius_sq;
            let alpha = falloff * falloff * strength;
            let offset = ((y as usize * width as usize + x as usize) * 4) as isize;
            // SAFETY: the DIB has `width * height` four-byte pixels; coordinates are clipped above.
            unsafe {
                let p = pixels.offset(offset);
                *p = (*p as f32 * (1.0 - alpha) + color.2 as f32 * alpha) as u8;
                *p.offset(1) = (*p.offset(1) as f32 * (1.0 - alpha) + color.1 as f32 * alpha) as u8;
                *p.offset(2) = (*p.offset(2) as f32 * (1.0 - alpha) + color.0 as f32 * alpha) as u8;
            }
        }
    }
}

fn percent_glow(out: &mut [[u8;4]], w: i32, h: i32, cy: i32, right: i32, r: i32) {
    // Limit the blur to the bright pink glyphs above the track.
    let x0 = (right-27*r).max(0);
    let y0 = (cy-12*r).max(0);
    let cols = ((right+4*r).min(w)-x0) as usize;
    let rows = ((cy-r).min(h)-y0).max(0) as usize;
    let index = |i: usize| (y0 as usize+i/cols)*w as usize+x0 as usize+i%cols;
    let mut mask: Vec<f32> = (0..rows*cols).map(|i| {
        let p = out[index(i)];
        p[0].saturating_sub(140) as f32 / 115.0
    }).collect();
    let mut temp = vec![0.0; mask.len()];
    let radius = r as usize;
    for _ in 0..2 {
        for (len, lines, step, pitch) in [(cols,rows,1,cols),(rows,cols,cols,1)] {
            for line in 0..lines {
                let base = line*pitch;
                let mut sum = 0.0;
                for k in 0..len+radius {
                    if k < len { sum += mask[base+k*step]; }
                    if k > 2*radius { sum -= mask[base+(k-2*radius-1)*step]; }
                    if k >= radius { temp[base+(k-radius)*step] = sum/(2*radius+1) as f32; }
                }
            }
            std::mem::swap(&mut mask,&mut temp);
        }
    }
    for (i,a) in mask.into_iter().enumerate() {
        let p = &mut out[index(i)];
        let glow = a * (1.0-p[0] as f32/255.0);
        for c in 0..3 { p[c] = (p[c] as f32 + glow*[206.,42.,138.][c]) as u8; }
    }
}

fn paint(width: u32, height: u32, cache: &std::sync::Mutex<(u32, u32, Vec<u8>)>) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    let f = Frame::current(width, height);
    let (_,_,pixels) = paint_frame(f.canvas.0,f.canvas.1,cache,viengine_gpu::pipeline::loading_progress())?;
    let tile = viengine_gpu::overlay::SceneTile { origin: f.offset, size: f.canvas, pixels };
    let tile = viengine_gpu::overlay::fit_loading(tile, f.size);
    if tile.size == (width,height) {
        return Some((width,height,tile.pixels));
    }
    let mut out = vec![[0,0,0,255]; width as usize * height as usize];
    for (row, line) in tile.pixels.chunks_exact(tile.size.0 as usize).enumerate() {
        let start = (row + f.offset.1 as usize) * width as usize + f.offset.0 as usize;
        out[start..start+line.len()].copy_from_slice(line);
    }
    Some((width,height,out))
}

fn paint_frame(width:u32,height:u32,cache:&std::sync::Mutex<(u32,u32,Vec<u8>)>, (made,total):(u64,u64)) -> Option<(u32,u32,Vec<[u8;4]>)> {
    let bytes = (width as usize).checked_mul(height as usize)?.checked_mul(4)?;
    if width < 64 || height < 36 || bytes > i32::MAX as usize {
        return None;
    }
    let (w, h) = (width as i32, height as i32);
    // SAFETY: GDI drawing into a DIB section of ours, read back after GdiFlush.
    unsafe {
        let mut bi: BITMAPINFO = std::mem::zeroed();
        bi.bmiHeader.biSize = size_of::<BITMAPINFOHEADER>() as u32;
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        let mut bits: *mut core::ffi::c_void = std::ptr::null_mut();
        let dc = CreateCompatibleDC(std::ptr::null_mut());
        let dib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &mut bits, std::ptr::null_mut(), 0);
        if dc.is_null() || dib.is_null() || bits.is_null() {
            if !dib.is_null() {
                DeleteObject(dib);
            }
            if !dc.is_null() {
                DeleteDC(dc);
            }
            return None;
        }
        let old = SelectObject(dc, dib);
        let c = RECT { left: 0, top: 0, right: w, bottom: h };
        // The picture, cover-fit; else the VI neon gradient.
        let pic = picture();
        // A single scaled background per loading session. Keep dynamic text and progress out of it.
        let mut background = cache.lock().unwrap_or_else(|e| e.into_inner());
        let mut drawn = background.0 == width && background.1 == height && background.2.len() == bytes;
        if drawn {
            std::ptr::copy_nonoverlapping(background.2.as_ptr(), bits.cast::<u8>(), bytes);
        }
        if !drawn && !pic.is_null() {
            let mut bm: BITMAP = std::mem::zeroed();
            if GetObjectW(pic, size_of::<BITMAP>() as i32, (&raw mut bm).cast()) != 0 && bm.bmWidth > 0 && bm.bmHeight > 0 {
                let scale = (w as f64 / bm.bmWidth as f64).max(h as f64 / bm.bmHeight as f64);
                let (sw, sh) = ((w as f64 / scale) as i32, (h as f64 / scale) as i32);
                let (sx, sy) = ((bm.bmWidth - sw) / 2, (bm.bmHeight - sh) / 2);
                let src = CreateCompatibleDC(dc);
                let o = SelectObject(src, pic);
                SetStretchBltMode(dc, HALFTONE);
                // The embedded 3840x2160 artwork holds the heading and an empty footer: drawn whole.
                // An output wider than 16:9 keeps it centred and mirrors it on both sides.
                let embedded = std::env::var_os("VI_LOADING_IMAGE").is_none() && (bm.bmWidth, bm.bmHeight) == (3840, 2160);
                let art = h * 16 / 9;
                drawn = if embedded && art < w {
                    let x = (w - art) / 2;
                    let side = w - x - art;
                    let from = ((side as i64 * bm.bmHeight as i64 / h as i64) as i32).clamp(1, bm.bmWidth);
                    StretchBlt(dc, side, 0, -(side + 1), h, src, 0, 0, from, bm.bmHeight, SRCCOPY);
                    StretchBlt(dc, w, 0, -(side + 2), h, src, bm.bmWidth - from, 0, from, bm.bmHeight, SRCCOPY);
                    StretchBlt(dc, x, 0, art, h, src, 0, 0, bm.bmWidth, bm.bmHeight, SRCCOPY) != 0
                } else {
                    StretchBlt(dc, 0, 0, w, h, src, sx, sy, sw, sh, SRCCOPY) != 0
                };
                SelectObject(src, o);
                DeleteDC(src);
                if drawn && bytes <= 32 * 1024 * 1024 && GdiFlush() != 0 {
                    let source = std::slice::from_raw_parts(bits.cast::<u8>(), bytes);
                    *background = (width, height, source.to_vec());
                }
            }
        }
        if !drawn {
            gradient(dc, &c, (10, 8, 34), (93, 34, 96), true);
        }
        drop(background);
        SetBkMode(dc, TRANSPARENT as i32);
        let scale = (h as f64 / 1080.0).max(0.5);
        let px = |v: f64| (v * scale) as i32;
        if !drawn && !connecting() && std::env::var_os("VI_LOADING_TITLE").is_none() {
            let heading = font(-px(28.0), FW_BOLD as i32);
            let saved_font = SelectObject(dc, heading);
            text(dc, "COMPILING SHADERS", RECT { left: 0, top: px(175.0), right: w, bottom: px(215.0) }, DT_CENTER | DT_SINGLELINE | DT_VCENTER, rgb(255, 244, 255));
            SelectObject(dc, saved_font);
            DeleteObject(heading);
            let subtitle = font(-px(17.0), FW_NORMAL as i32);
            let saved_font = SelectObject(dc, subtitle);
            text(dc, "OPTIMIZING GAME ASSETS", RECT { left: 0, top: px(215.0), right: w, bottom: px(245.0) }, DT_CENTER | DT_SINGLELINE | DT_VCENTER, rgb(218, 198, 230));
            SelectObject(dc, saved_font);
            DeleteObject(subtitle);
        }
        let cy = h - px(70.0);
        // Bottom left: a thin neon ring and the live status message.
        let (cx, rad) = (px(68.0), px(16.0).max(6));
        let a0 = ANGLE.load(Ordering::Relaxed) as f64 * std::f64::consts::PI / 180.0;
        GdiFlush();
        let pixels = std::slice::from_raw_parts_mut(bits.cast::<u8>(), bytes);
        let radius = rad as f32;
        let half = radius * 0.145;
        // The ring and the bar move in the live layer (each present); the cover draws them
        // only while that layer is not on screen.
        let live = viengine_gpu::overlay::loading_live_drawn();
        let waiting = DONE.load(Ordering::Relaxed) && solo() && !PLAYED.load(Ordering::Relaxed);
        let ring_rows = if live || waiting { 0..0 } else { (cy-2*rad).max(0)..(cy+2*rad).min(h) };
        for y in ring_rows {
            for x in (cx-2*rad).max(0)..(cx+2*rad).min(w) {
                let (dx,dy) = ((x-cx) as f32 + 0.5,(y-cy) as f32 + 0.5);
                let d = (dx.hypot(dy)-radius).abs();
                let t = (dy.atan2(dx)-a0 as f32).rem_euclid(std::f32::consts::TAU)/std::f32::consts::TAU;
                let cyan = (1.0-((t-0.45)*3.2).abs()).max(0.0);
                let pink = (1.0-((t-0.79)*4.6).abs()).max(0.0);
                let color = [98.+150.*cyan+84.*pink,65.+170.*cyan+40.*pink,74.+6.*cyan+181.*pink];
                let alpha = (half+0.5-d).clamp(0.,1.).max(0.24*(-d*d/(12.*half*half)).exp());
                let i = ((y*w+x)*4) as usize;
                for c in 0..3 {
                    pixels[i+c] = (pixels[i+c] as f32*(1.-alpha)+color[c]*alpha) as u8;
                }
            }
        }
        let normal = font(-px(23.0), FW_NORMAL as i32);
        let bold = font(-px(46.0), FW_BOLD as i32);
        let of = SelectObject(dc, normal);
        let done = DONE.load(Ordering::Relaxed);
        let button = done && solo() && !PLAYED.load(Ordering::Relaxed);
        let lang = lang();
        // VIMP: the joined server's name, its line and its Discord (server.cfg: name, loading_text,
        // discord_link), top left, in white; smoothed in greys, without ClearType's coloured edges.
        let said = |name: &str| std::env::var(name).ok().filter(|t| !t.trim().is_empty());
        let server = said("VI_LOADING_TITLE");
        if connecting() {
            let mut top = px(40.0);
            for (line, size, weight) in [
                (server.clone(), 44.0, FW_BOLD),
                (said("VI_LOADING_TEXT"), 24.0, FW_NORMAL),
                (said("VI_LOADING_DISCORD"), 24.0, FW_NORMAL),
            ] {
                let Some(line) = line else { continue };
                let high = px(size * 1.45);
                let face = font_of(-px(size), weight as i32, ANTIALIASED_QUALITY as u32);
                SelectObject(dc, face);
                text(
                    dc,
                    line.trim(),
                    RECT { left: cx - rad, top, right: w - px(48.0), bottom: top + high },
                    DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS,
                    rgb(255, 255, 255),
                );
                SelectObject(dc, normal);
                DeleteObject(face);
                top += high;
            }
        }
        let status = STATUS.lock().unwrap_or_else(|e| e.into_inner()).clone();
        let message = if connecting() && !status.is_empty() {
            status
        } else if connecting() {
            let name = server.as_deref().unwrap_or("VIEngine");
            match lang {
                1 => format!("Connexion à {name}…"),
                2 => format!("Подключение к {name}…"),
                3 => format!("Connessione a {name}…"),
                4 => format!("Conectando a {name}…"),
                5 => format!("Verbindung mit {name}…"),
                _ => format!("Connecting to {name}…"),
            }
        } else if button {
            String::new()
        } else { match (done, lang) {
            (true, 1) => "Lancement du jeu...".to_owned(),
            (true, 2) => "Запуск игры...".to_owned(),
            (true, 3) => "Avvio del gioco...".to_owned(),
            (true, 4) => "Iniciando el juego...".to_owned(),
            (true, 5) => "Spiel wird gestartet...".to_owned(),
            (true, _) => "Starting the game...".to_owned(),
            (false, 1) => format!("Compilation des shaders, veuillez patienter. {}", time_left(1)),
            (false, 2) => format!("Компиляция шейдеров, подождите. {}", time_left(2)),
            (false, 3) => format!("Compilazione degli shader, attendere. {}", time_left(3)),
            (false, 4) => format!("Compilando shaders, espera. {}", time_left(4)),
            (false, 5) => format!("Shader werden kompiliert, bitte warten. {}", time_left(5)),
            (false, _) => format!("Compiling shaders, please wait. {}", time_left(0)),
        } };
        text(
            dc,
            &message,
            RECT { left: cx + rad + px(14.0), top: cy - px(16.0), right: if connecting() { w - px(48.0) } else { meter(w).0 - px(24.0) }, bottom: cy + px(16.0) },
            DT_LEFT | DT_VCENTER | DT_SINGLELINE,
            rgb(238, 233, 248),
        );
        // Bottom right: the real share of pipelines made, and under the bar how many of how many.
        // VI-MP: once the shaders are made, no bar and no pipeline count: only "Entering the server...".
        if button {
            let (left, top, right, bottom) = play_bounds(w,h);
            // A squarer button: a small corner radius, the neon cyan of the logo's "VI" and its halo.
            let r = px(7.0).max(2);
            let (cxm, cym) = ((left + right) as f32 / 2.0, (top + bottom) as f32 / 2.0);
            let (half_w, half_h) = ((right - left) as f32 / 2.0, (bottom - top) as f32 / 2.0);
            let hover = HOVER.load(Ordering::Relaxed);
            GdiFlush();
            let pixels = std::slice::from_raw_parts_mut(bits.cast::<u8>(), bytes);
            let halo = px(9.0).max(3);
            for y in (top - halo * 2).max(0)..(bottom + halo * 2).min(h) {
                for x in (left - halo * 2).max(0)..(right + halo * 2).min(w) {
                    let dx = ((x as f32 + 0.5 - cxm).abs() - (half_w - r as f32)).max(0.0);
                    let dy = ((y as f32 + 0.5 - cym).abs() - (half_h - r as f32)).max(0.0);
                    let d = dx.hypot(dy) - r as f32;
                    let body = (0.5 - d).clamp(0.0, 1.0);
                    let light = if hover { 0.62 } else { 0.42 } * (-(d.max(0.0) / halo as f32).powi(2)).exp();
                    let a = body.max(light);
                    if a <= 0.01 {
                        continue;
                    }
                    // The "VI" of the logo: (91, 221, 248) at its top, (124, 242, 255) at its foot.
                    let t = ((y - top) as f32 / (bottom - top).max(1) as f32).clamp(0.0, 1.0);
                    let lift = if hover { 0.45 } else { 0.0 };
                    let color = [91.0 + 33.0 * t, 221.0 + 21.0 * t, 248.0 + 7.0 * t].map(|c| c + (255.0 - c) * lift);
                    let i = ((y * w + x) * 4) as usize;
                    for c in 0..3 {
                        // GDI order is BGR: colour channels are given as R, G, B.
                        pixels[i + 2 - c] = (pixels[i + 2 - c] as f32 * (1.0 - a) + color[c].min(255.0) * a) as u8;
                    }
                }
            }
            // The button that starts the game, as the device used last: key, A, cross or B.
            let kind = match super::gameinput::last_input() {
                Some(super::gameinput::LastInput::Pad) => 1,
                Some(super::gameinput::LastInput::PlayStationPad) => 2,
                Some(super::gameinput::LastInput::NintendoPad) => 3,
                _ => 0,
            };
            let (bx, by) = (left + px(39.0), (top + bottom) / 2);
            let (bhw, bhh, br) = if kind == 0 {
                (px(32.0) as f32, px(14.0) as f32, px(5.0) as f32)
            } else {
                (px(16.0) as f32, px(16.0) as f32, px(16.0) as f32)
            };
            let thick = px(2.0).max(1) as f32;
            GdiFlush();
            let pixels = std::slice::from_raw_parts_mut(bits.cast::<u8>(), bytes);
            for y in (by - px(20.0)).max(0)..(by + px(20.0)).min(h) {
                for x in (bx - bhw as i32 - 3).max(0)..(bx + bhw as i32 + 3).min(w) {
                    let (u, v) = (x as f32 + 0.5 - bx as f32, y as f32 + 0.5 - by as f32);
                    let dx = (u.abs() - (bhw - br)).max(0.0);
                    let dy = (v.abs() - (bhh - br)).max(0.0);
                    let d = dx.hypot(dy) - br;
                    let mut a = (thick * 0.5 + 0.5 - (d + thick * 0.5).abs()).clamp(0.0, 1.0);
                    if kind == 2 {
                        let c = px(7.0) as f32;
                        if u.abs() <= c + 1.0 && v.abs() <= c + 1.0 {
                            let dd = (u - v).abs().min((u + v).abs()) / std::f32::consts::SQRT_2;
                            a = a.max((thick * 0.5 + 0.5 - dd).clamp(0.0, 1.0));
                        }
                    }
                    if a > 0.0 {
                        let i = ((y * w + x) * 4) as usize;
                        for k in 0..3 {
                            pixels[i + 2 - k] = (pixels[i + 2 - k] as f32 * (1.0 - a) + [10.0, 26.0, 38.0][k] * a) as u8;
                        }
                    }
                }
            }
            let badge = match kind {
                0 => if lang == 1 { "Entrée" } else { "Enter" },
                1 => "A",
                3 => "B",
                _ => "",
            };
            if !badge.is_empty() {
                let badge_font = font(-px(if kind == 0 { 15.0 } else { 22.0 }), FW_BOLD as i32);
                SelectObject(dc, badge_font);
                text(
                    dc,
                    badge,
                    RECT { left: bx - px(34.0), top: by - px(16.0), right: bx + px(34.0), bottom: by + px(16.0) },
                    DT_CENTER | DT_SINGLELINE | DT_VCENTER,
                    play_ink(),
                );
                SelectObject(dc, normal);
                DeleteObject(badge_font);
            }
            let label = match lang {
                1 => "Jouer",
                2 => "Играть",
                3 => "Gioca",
                4 => "Jugar",
                5 => "Spielen",
                _ => "Play",
            };
            let label_font = font(-px(24.0), FW_BOLD as i32);
            SelectObject(dc, label_font);
            text(dc, label, RECT { left: left + px(70.0), top, right, bottom }, DT_CENTER | DT_SINGLELINE | DT_VCENTER, play_ink());
            SelectObject(dc, normal);
            DeleteObject(label_font);
        }
        if !done && !connecting() && total > 0 {
            let share = made as f64 / total.max(1) as f64;
            let (left, count_right) = meter(w);
            let bar = RECT { left, top: cy - px(5.0), right: count_right, bottom: cy + px(5.0) };
            if !live {
                GdiFlush();
                let pixels = std::slice::from_raw_parts_mut(bits.cast::<u8>(), bytes);
                let top = (cy-px(40.0)).max(0);
                let bottom = (cy+px(40.0)).min(h);
                let mut strip = vec![[0;4]; ((bottom-top)*w) as usize];
                draw_meter(&mut strip, w, h, top, bottom, share as f32, 0.0);
                for (p, ink) in pixels[(top*w*4) as usize..].chunks_exact_mut(4).zip(strip) {
                    let a = ink[3] as f32 / 255.0;
                    for c in 0..3 {
                        p[c] = (p[c] as f32*(1.0-a) + ink[2-c] as f32*a) as u8;
                    }
                }
            }
            SelectObject(dc, bold);
            text(
                dc,
                &format!("{}%", made * 100 / total),
                RECT { left: bar.left, top: cy - px(66.0), right: count_right, bottom: cy - px(6.0) },
                DT_RIGHT | DT_SINGLELINE | DT_VCENTER,
                rgb(255, 166, 223),
            );
            if total > 0 {
                SelectObject(dc, normal);
                text(
                    dc,
                    &format!("{} / {}", grouped(made), grouped(total)),
                    RECT { left: bar.left - px(120.0), top: cy + px(11.0), right: count_right, bottom: cy + px(43.0) },
                    DT_RIGHT | DT_SINGLELINE | DT_VCENTER,
                    rgb(172, 173, 191),
                );
            }
        }
        SelectObject(dc, of);
        DeleteObject(normal);
        DeleteObject(bold);
        GdiFlush();
        // BGRA (GDI) to RGBA, opaque.
        let src = std::slice::from_raw_parts(bits as *const u8, (w * h * 4) as usize);
        let mut out: Vec<[u8; 4]> = src.chunks_exact(4).map(|p| [p[2], p[1], p[0], 255]).collect();
        SelectObject(dc, old);
        DeleteObject(dib);
        DeleteDC(dc);
        if !done && !connecting() && total > 0 {
            percent_glow(&mut out, w, h, cy, meter(w).1, px(7.0).max(1));
        }
        Some((width, height, out))
    }
}

/// Whether the foreground window is one of this process's.
fn foreground() -> bool {
    use windows_sys::Win32::System::Threading::GetCurrentProcessId;
    let mut process = 0;
    // SAFETY: plain queries; a null window gives process 0.
    unsafe {
        wm::GetWindowThreadProcessId(wm::GetForegroundWindow(), &mut process);
        process == GetCurrentProcessId()
    }
}

/// The title window whose deactivation was kept from the title (0: none).
static HIDDEN_DEACTIVATION: AtomicUsize = AtomicUsize::new(0);

/// Whether the loading screen or its confirm presses still run.
fn loading_active() -> bool {
    LOADING.load(Ordering::Relaxed)
}

/// Whether the title's window `message` is a deactivation to keep from the title: while the
/// loading screen runs, the title stays active when the player uses another window, so its
/// first screens are still confirmed in the background (the title ignores the pad when
/// inactive). The deactivation is given to the title once the presses are over ([`deliver_deactivation`]).
pub fn hide_deactivation(hwnd: HWND, message: u32, wparam: usize) -> bool {
    if !is_title_window(hwnd) || !loading_active() {
        return false;
    }
    let deactivates = match message {
        wm::WM_ACTIVATEAPP => wparam == 0,
        wm::WM_ACTIVATE => (wparam & 0xFFFF) as u32 == wm::WA_INACTIVE,
        wm::WM_KILLFOCUS => true,
        _ => false,
    };
    if deactivates {
        HIDDEN_DEACTIVATION.store(hwnd as usize, Ordering::Relaxed);
    }
    deactivates
}

/// After the presses: the title learns it is inactive if the player is still elsewhere.
fn deliver_deactivation() {
    let hwnd = HIDDEN_DEACTIVATION.swap(0, Ordering::Relaxed);
    if hwnd == 0 || foreground() {
        return;
    }
    tracing::info!("VIEngine loading screen: the window is in the background, the title is told now");
    // SAFETY: messages posted to the title's window; a destroyed one just fails.
    unsafe {
        wm::PostMessageW(hwnd as HWND, wm::WM_ACTIVATE, wm::WA_INACTIVE as usize, 0);
        wm::PostMessageW(hwnd as HWND, wm::WM_ACTIVATEAPP, 0, 0);
    }
}

/// One step of the loading screen (every [`EVERY`]): the bar, the presses, the end.
/// False when the cover is gone.
fn step(painter: &viengine_gpu::overlay::Painter) -> bool {
    ANGLE.store((ANGLE.load(Ordering::Relaxed) + 14) % 360, Ordering::Relaxed);
    let t = now_ms();
    let holding = viengine_gpu::pipeline::holding_input();
    if holding {
        HOLD_SEEN.store(true, Ordering::Relaxed);
    }
    let (made, of) = viengine_gpu::pipeline::loading_progress();
    if !DONE.load(Ordering::Relaxed) {
        estimate(t, made, of);
    }
    // Keep the cover until the preload worker finishes writing the cache.
    static PREPARING: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
    if *PREPARING.get_or_init(|| std::env::var("VI_VIMP_PREPARE").as_deref() == Ok("1")) {
        show_cover(&painter);
        return true;
    }
    let hold_over = HOLD_SEEN.load(Ordering::Relaxed) && !holding;
    if holding && DONE.load(Ordering::Relaxed) && !PLAYED.load(Ordering::Acquire) && !super::bink::intro_playing() {
        // The pipelines began after the intro: the loading screen again until they are made.
        DONE.store(false, Ordering::Relaxed);
        CLOSE_AT.store(u64::MAX, Ordering::Relaxed);
        tracing::info!("VIEngine loading screen: the pipelines began after the intro");
    }
    let intro_waits = !HOLD_SEEN.load(Ordering::Relaxed) && super::bink::intro_playing() && t > INTRO_NO_HOLD_MS;
    if !DONE.load(Ordering::Relaxed) && !holding && (hold_over || intro_waits || (!HOLD_SEEN.load(Ordering::Relaxed) && t > NO_HOLD_MS)) {
        // The title gets its input: its first screens are confirmed, under the cover.
        DONE.store(true, Ordering::Relaxed);
        CLOSE_AT.store(t + GIVE_UP_MS, Ordering::Relaxed);
        tracing::info!("VIEngine loading screen: pipelines made, the title's first screens are confirmed for the player");
    }
    if DONE.load(Ordering::Relaxed) && solo() {
        // The cover waits for the player's "Play"; after it, the usual give-up time counts.
        if !PLAYED.load(Ordering::Relaxed) {
            CLOSE_AT.store(u64::MAX, Ordering::Relaxed);
        } else if CLOSE_AT.load(Ordering::Relaxed) == u64::MAX {
            CLOSE_AT.store(t + GIVE_UP_MS, Ordering::Relaxed);
        }
    }
    if connecting() {
        // Only the plugin knows when the player is ready. Draw counts spike on Player too.
        if in_world() && !held_by_script(t) {
            hide_cover();
            LOADING.store(false, Ordering::Relaxed);
            return false;
        }
        if DONE.load(Ordering::Relaxed) {
            static JOIN_START: std::sync::OnceLock<u64> = std::sync::OnceLock::new();
            if t.saturating_sub(*JOIN_START.get_or_init(|| t)) >= WORLD_WAIT_MS {
                tracing::error!("VIEngine: world readiness timed out");
                std::process::exit(0x564A);
            }
        }
        show_cover(&painter);
        return true;
    }
    if DONE.load(Ordering::Relaxed) && (super::bink::intro_playing() || super::bink::intro_over()) {
        hide_cover();
        LOADING.store(false, Ordering::Relaxed);
        return false;
    }
    if DONE.load(Ordering::Relaxed) && CLOSE_AT.load(Ordering::Relaxed) > t + 1_000 {
        let draws = viengine_gpu::visp_draws_per_frame();
        static LOGGED: AtomicU64 = AtomicU64::new(u64::MAX);
        if LOGGED.swap(draws, Ordering::Relaxed) != draws {
            tracing::info!(draws, "VIEngine loading screen: the title's draws per frame");
        }
        if draws >= SCENE_DRAWS {
            // The title's own loading screen (or its world): no more presses, the cover goes
            // (VI-MP: it stays, the server's, until the player is in the world).
            {
                CLOSE_AT.store(t + 800, Ordering::Relaxed);
                tracing::info!(draws, "VIEngine loading screen: the title shows more than its menu, the cover goes");
            }
        }
    }
    if t >= CLOSE_AT.load(Ordering::Relaxed) {
        hide_cover();
        LOADING.store(false, Ordering::Relaxed);
        tracing::info!("VIEngine loading screen: gone");
        return false;
    }
    show_cover(&painter);
    true
}

/// Starts the loading screen when the title makes its first top-level window (once per process),
/// and gives that window the title "VI-SP" (or "VI-MP") and its icon. `VI_LOADING=0` turns the cover off.
pub fn attach(parent: HWND) {
    static ATTACHED: AtomicBool = AtomicBool::new(false);
    if parent.is_null() {
        return;
    }
    // SAFETY: a window the title's thread just created; a top-level one only.
    unsafe {
        if !wm::GetParent(parent).is_null() || (wm::GetWindowLongW(parent, wm::GWL_STYLE) as u32 & WS_CHILD) != 0 {
            return;
        }
    }
    if ATTACHED.swap(true, Ordering::Relaxed) {
        return;
    }
    let _ = start();
    PARENT.store(parent as usize, Ordering::Relaxed);
    // SAFETY: the title's window, on its own thread: our title and the program's icon.
    unsafe {
        let vi = wide(window_title());
        wm::SetWindowTextW(parent, vi.as_ptr());
        // Icon 1: VI-SP's logo; icon 2: VI-MP's (vi-sp.rc). Each size loaded at its own size.
        let id = if multiplayer() { 2usize } else { 1 };
        let module = GetModuleHandleW(std::ptr::null());
        for (which, cx, cy) in [
            (wm::ICON_BIG, wm::GetSystemMetrics(wm::SM_CXICON), wm::GetSystemMetrics(wm::SM_CYICON)),
            (wm::ICON_SMALL, wm::GetSystemMetrics(wm::SM_CXSMICON), wm::GetSystemMetrics(wm::SM_CYSMICON)),
        ] {
            let icon = wm::LoadImageW(module, id as _, wm::IMAGE_ICON, cx, cy, wm::LR_DEFAULTCOLOR);
            if !icon.is_null() {
                wm::SendMessageW(parent, wm::WM_SETICON, which as usize, icon as isize);
            }
        }
    }
    if !multiplayer() && std::env::var("VI_VIMP_PREPARE").as_deref() != Ok("1") {
        super::discord::start(lang());
    }
    if std::env::var("VI_LOADING").map(|v| v.trim() == "0").unwrap_or(false) {
        super::vi_bench::start(parent);
        return;
    }
    // Shown before the first present, so no frame of the title's is ever seen; the
    // intro waits on its first frame until the pipelines are made.
    let cache = std::sync::Mutex::new((0, 0, Vec::new()));
    let painter: viengine_gpu::overlay::Painter = Arc::new(move |w,h| paint(w,h,&cache));
    LOADING.store(true, Ordering::Relaxed);
    super::debug_panel::start();
    show_cover(&painter);
    super::vi_bench::start(parent);
    let spawned = std::thread::Builder::new().name("vi-sp-loading".into()).spawn(move || {
        tracing::info!("VIEngine loading screen: shown over the title's frames");
        let mut music = true;
        loop {
            let on = step(&painter);
            // The music goes (faded by the launcher) when the intro plays or the cover goes; in
            // VI-MP (the server's music) only with the cover, once the player is in the world.
            let done = DONE.load(Ordering::Relaxed);
            if music && (!on || (done && !multiplayer() && super::bink::intro_playing())) {
                stop_music();
                music = false;
            }
            if !on {
                break;
            }
            // Sleep in short slices so a click on "Play" is seen at once.
            let until = Instant::now() + EVERY;
            while Instant::now() < until {
                poll_play();
                std::thread::sleep(Duration::from_millis(10));
            }
        }
        deliver_deactivation();
    });
    if let Err(e) = spawned {
        tracing::warn!("VIEngine loading screen: no thread ({e})");
    }
}

#[test]
#[ignore = "manual native render preview"]
fn preview_shader_footer() {
    let cache = std::sync::Mutex::new((0,0,Vec::new()));
    let (_,_,pixels) = paint_frame(2560,1440,&cache,(34200,94999)).unwrap();
    assert!(pixels.iter().all(|p| p[3]==255));
    let out = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../build/neon/snap/footer-polish.rgb");
    std::fs::create_dir_all(out.parent().unwrap()).unwrap();
    std::fs::write(out,pixels.into_iter().skip(2560*1240).flat_map(|p| [p[0],p[1],p[2]]).collect::<Vec<_>>()).unwrap();
}

#[test]
fn loading_layout() {
    let f = Frame::new((2560,1440), [2560,1440], Some((1920,1080)));
    assert_eq!(f.offset,(320,180));
    assert_eq!(f.size,(1920,1080));
    let f = Frame::new((1920,1080), [3440,1440], Some((2560,1440)));
    assert_eq!(f.canvas,(1920,1080));
    assert_eq!(f.size,(1429,1080));
    for (w,h) in [(1280,720),(1920,1080),(2560,1440),(3840,2160)] {
        let (l,_,r,_) = play_bounds(w,h);
        assert_eq!(meter(w).1,r);
        assert!(l > meter(w).0);
    }
}

/// With `VI_MODE=mp` and the `VI_LOADING_*` variables set: the top of a server's loading screen.
#[test]
#[ignore = "manual native render preview"]
fn preview_server_heading() {
    let cache = std::sync::Mutex::new((0,0,Vec::new()));
    let (_,_,pixels) = paint_frame(2560,1440,&cache,(0,0)).unwrap();
    let out = std::path::PathBuf::from(std::env::var_os("VI_PREVIEW_OUT").unwrap());
    std::fs::write(out,pixels.into_iter().take(2560*360).flat_map(|p| [p[0],p[1],p[2]]).collect::<Vec<_>>()).unwrap();
}

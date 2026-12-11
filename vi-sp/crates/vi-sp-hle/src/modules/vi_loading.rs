//! VI-SP: the loading screen, drawn by the runner itself over every frame it presents.
//!
//! From the title's first window until the title shows more than its menu screens, the
//! runner's overlay ([`vi_sp_gpu::overlay::show_painted`]) covers each presented frame with
//! an opaque picture painted here: the loading picture (`loading.bmp` beside the exe, else
//! a pink and violet gradient), a spinning arc with "Compiling shaders", and on the right a
//! bar with the real share of pipelines made ([`vi_sp_gpu::pipeline::loading_progress`]) and,
//! under it, how many of how many ("12 345 / 19 200 pipelines").
//! The title's own screens (its profile / PLAYER prompt) are therefore never seen. When the
//! hold ends (the pipelines are made) the title's first screens are confirmed for the player
//! ([`confirm_now`]: the pad's A, through the runner's own pad state), and the cover goes
//! once the title draws its own loading screen or world (its draws per frame,
//! [`vi_sp_gpu::visp_draws_per_frame`]). `VI_LANG=fr` writes the text in French.
//!
//! Part of VI-SP, a modified version of LarpCity (GPL-3.0-or-later).

use std::sync::Arc;
use std::sync::atomic::{AtomicBool, AtomicU64, AtomicUsize, Ordering};
use std::time::{Duration, Instant};

use windows_sys::Win32::Foundation::{COLORREF, HWND, RECT};
use windows_sys::Win32::Graphics::Gdi::{
    Arc as GdiArc, BI_RGB, BITMAP, BITMAPINFO, BITMAPINFOHEADER, CLEARTYPE_QUALITY, CreateCompatibleDC, CreateDIBSection, CreateFontW,
    CreatePen, CreateSolidBrush, DEFAULT_CHARSET, DIB_RGB_COLORS, DT_LEFT, DT_RIGHT, DT_SINGLELINE, DT_VCENTER, DeleteDC, DeleteObject,
    DrawTextW, FW_BOLD, FW_NORMAL, FillRect, GRADIENT_FILL_RECT_H, GRADIENT_FILL_RECT_V, GRADIENT_RECT, GdiFlush, GetObjectW, GradientFill,
    HALFTONE, HBITMAP, HDC, HFONT, PS_SOLID, SRCCOPY, SelectObject, SetBkMode, SetStretchBltMode, SetTextColor, StretchBlt, TRANSPARENT,
    TRIVERTEX,
};
use windows_sys::Win32::System::LibraryLoader::GetModuleHandleW;
use windows_sys::Win32::UI::WindowsAndMessaging::{self as wm, IMAGE_BITMAP, LR_CREATEDIBSECTION, LR_LOADFROMFILE, WS_CHILD};

/// The title's window (its title stays "VI-SP" / "VI-MP").
static PARENT: AtomicUsize = AtomicUsize::new(0);
/// Whether the hold was seen (the title's pipelines began).
static HOLD_SEEN: AtomicBool = AtomicBool::new(false);
/// Milliseconds since [`start`]: when the confirm presses begin and end, and when the cover goes.
static CONFIRM_FROM: AtomicU64 = AtomicU64::new(0);
static CONFIRM_UNTIL: AtomicU64 = AtomicU64::new(0);
static CLOSE_AT: AtomicU64 = AtomicU64::new(u64::MAX);
/// Whether the pipelines are made (the bar is full, "Starting the game").
static DONE: AtomicBool = AtomicBool::new(false);
/// The bar's shown share, in ten-thousandths (it only grows).
static SHOWN: AtomicU64 = AtomicU64::new(0);
static ANGLE: AtomicU64 = AtomicU64::new(0);

/// Confirm presses after the pipelines are made, 1.5 s apart.
const PRESSES: u64 = 8;
/// Draws per frame from which the title shows more than its menu screens (its own loading
/// screen or its world); its profile screen draws about 11.
const SCENE_DRAWS: u64 = 40;
/// The cover goes at the latest this long after the pipelines are made.
const GIVE_UP_MS: u64 = 1_000 + PRESSES * 1_500 + 20_000;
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

/// Whether the title's confirm (pad A) is to be pressed for the player now: a press of
/// 200 ms every 1.5 s in the press windows.
pub fn confirm_now() -> bool {
    let t = now_ms();
    let from = CONFIRM_FROM.load(Ordering::Relaxed);
    // Never during the intro: it is the player's to watch.
    !super::bink::intro_playing()
        && t >= from && t < CONFIRM_UNTIL.load(Ordering::Relaxed) && (t - from) % 1_500 < 200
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
fn multiplayer() -> bool {
    std::env::var("VI_MODE").is_ok_and(|m| m.trim().eq_ignore_ascii_case("mp"))
        || std::env::current_exe()
            .ok()
            .and_then(|e| e.file_stem().map(|s| s.to_string_lossy().to_ascii_lowercase()))
            .is_some_and(|s| s.starts_with("vi-mp"))
}

/// The title's window text: "VI-SP" in solo, "VI-MP" from VI-MP.
pub fn window_title() -> &'static str {
    if multiplayer() { "VI-MP" } else { "VI-SP" }
}

// --- The loading music: VI's launcher plays it (hidden) while this screen shows, and
// fades it out when the event "Local\VI-SP.MusicStop" is set: when the intro starts or
// the cover goes. (Playing it here, through MCI, crashed the runner.)
fn stop_music() {
    use windows_sys::Win32::System::Threading::{EVENT_MODIFY_STATE, OpenEventW, SetEvent};
    let name = wide(r"Local\VI-SP.MusicStop");
    // SAFETY: a NUL-terminated name; the handle is closed at once.
    unsafe {
        let event = OpenEventW(EVENT_MODIFY_STATE, 0, name.as_ptr());
        if !event.is_null() {
            SetEvent(event);
            windows_sys::Win32::Foundation::CloseHandle(event);
        }
    }
}

// --- VI-MP: the cover stays over the game's own loading screen until the player is in the
// world (VI-MP's mod sets "Local\VI-MP.InWorld"), at most [`WORLD_WAIT_MS`].
const WORLD_WAIT_MS: u64 = 240_000;
/// When the wait for the world began (u64::MAX: not waiting).
static WORLD_FROM: AtomicU64 = AtomicU64::new(u64::MAX);

fn in_world() -> bool {
    use windows_sys::Win32::System::Threading::{OpenEventW, WaitForSingleObject};
    let name = wide(r"Local\VI-MP.InWorld");
    // SAFETY: a NUL-terminated name; the handle is closed at once.
    unsafe {
        let event = OpenEventW(0x0010_0000 /* SYNCHRONIZE */, 0, name.as_ptr());
        if event.is_null() {
            return false;
        }
        let set = WaitForSingleObject(event, 0) == 0;
        windows_sys::Win32::Foundation::CloseHandle(event);
        set
    }
}

fn waiting_for_world() -> bool {
    WORLD_FROM.load(Ordering::Relaxed) != u64::MAX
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

/// The loading picture (loaded once; null when none): in VI-MP the joined server's own one
/// (`VI_LOADING_IMAGE`, a .bmp VI-MP made from the server's picture), else `loading.bmp`
/// beside the exe.
fn picture() -> HBITMAP {
    static PICTURE: AtomicUsize = AtomicUsize::new(usize::MAX);
    let p = PICTURE.load(Ordering::Relaxed);
    if p != usize::MAX {
        return p as HBITMAP;
    }
    let server = std::env::var_os("VI_LOADING_IMAGE").map(std::path::PathBuf::from).filter(|p| p.exists());
    let path = server.or_else(|| std::env::current_exe().ok().map(|e| e.with_file_name("loading.bmp")));
    let bmp = path
        .filter(|p| p.exists())
        .map(|p| {
            let w = wide(&p.to_string_lossy());
            // SAFETY: a NUL-terminated path; the bitmap is kept for the process.
            unsafe {
                wm::LoadImageW(std::ptr::null_mut(), w.as_ptr(), IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION) as HBITMAP
            }
        })
        .unwrap_or(std::ptr::null_mut());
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
    let face = wide("Segoe UI");
    // SAFETY: a NUL-terminated face name.
    unsafe { CreateFontW(height, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET as u32, 0, 0, CLEARTYPE_QUALITY as u32, 0, face.as_ptr()) }
}

fn text(dc: HDC, s: &str, mut r: RECT, format: u32, color: COLORREF) {
    let w: Vec<u16> = s.encode_utf16().collect();
    // SAFETY: a DC of ours, the text's length given.
    unsafe {
        let mut shadow = RECT { left: r.left + 2, top: r.top + 2, right: r.right + 2, bottom: r.bottom + 2 };
        SetTextColor(dc, rgb(15, 8, 22));
        DrawTextW(dc, w.as_ptr(), w.len() as i32, &mut shadow, format);
        SetTextColor(dc, color);
        DrawTextW(dc, w.as_ptr(), w.len() as i32, &mut r, format);
    }
}

/// The loading screen for an output `width` x `height`, opaque RGBA rows top to bottom.
fn paint(width: u32, height: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    if width < 64 || height < 36 {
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
        // The picture, cover-fit; else the gradient.
        let pic = picture();
        let mut drawn = false;
        if !pic.is_null() {
            let mut bm: BITMAP = std::mem::zeroed();
            if GetObjectW(pic, size_of::<BITMAP>() as i32, (&raw mut bm).cast()) != 0 && bm.bmWidth > 0 && bm.bmHeight > 0 {
                let scale = (w as f64 / bm.bmWidth as f64).max(h as f64 / bm.bmHeight as f64);
                let (sw, sh) = ((w as f64 / scale) as i32, (h as f64 / scale) as i32);
                let (sx, sy) = ((bm.bmWidth - sw) / 2, (bm.bmHeight - sh) / 2);
                let src = CreateCompatibleDC(dc);
                let o = SelectObject(src, pic);
                SetStretchBltMode(dc, HALFTONE);
                StretchBlt(dc, 0, 0, w, h, src, sx, sy, sw, sh, SRCCOPY);
                SelectObject(src, o);
                DeleteDC(src);
                drawn = true;
            }
        }
        if !drawn {
            gradient(dc, &c, (58, 24, 92), (236, 120, 110), true);
        }
        SetBkMode(dc, TRANSPARENT as i32);
        let scale = (h as f64 / 1080.0).max(0.5);
        let px = |v: f64| (v * scale) as i32;
        let cy = h - px(60.0);
        // Bottom left: a spinning pink arc and the message.
        let (cx, rad) = (px(68.0), px(11.0).max(6));
        let pen = CreatePen(PS_SOLID, px(4.0).max(2), rgb(233, 30, 140));
        let op = SelectObject(dc, pen);
        let a0 = ANGLE.load(Ordering::Relaxed) as f64 * std::f64::consts::PI / 180.0;
        let a1 = a0 + 4.2;
        GdiArc(
            dc,
            cx - rad,
            cy - rad,
            cx + rad,
            cy + rad,
            cx + (rad as f64 * a0.cos()) as i32,
            cy + (rad as f64 * a0.sin()) as i32,
            cx + (rad as f64 * a1.cos()) as i32,
            cy + (rad as f64 * a1.sin()) as i32,
        );
        SelectObject(dc, op);
        DeleteObject(pen);
        let normal = font(-px(22.0), FW_NORMAL as i32);
        let bold = font(-px(26.0), FW_BOLD as i32);
        let of = SelectObject(dc, normal);
        let done = DONE.load(Ordering::Relaxed);
        let lang = lang();
        // VI-MP: the joined server's name, its line and its Discord, top left.
        let server = std::env::var("VI_LOADING_TITLE").ok().filter(|t| !t.trim().is_empty());
        if multiplayer() {
            if let Some(name) = &server {
                let big = font(-px(44.0), FW_BOLD as i32);
                SelectObject(dc, big);
                text(dc, name, RECT { left: px(68.0), top: px(54.0), right: w - px(68.0), bottom: px(110.0) }, DT_LEFT | DT_SINGLELINE, rgb(255, 255, 255));
                SelectObject(dc, normal);
                let mut y = px(116.0);
                for key in ["VI_LOADING_TEXT", "VI_LOADING_DISCORD"] {
                    if let Some(line) = std::env::var(key).ok().filter(|t| !t.trim().is_empty()) {
                        let line = if key == "VI_LOADING_DISCORD" { format!("Discord : {line}") } else { line };
                        text(dc, &line, RECT { left: px(70.0), top: y, right: w - px(68.0), bottom: y + px(30.0) }, DT_LEFT | DT_SINGLELINE, rgb(255, 170, 215));
                        y += px(32.0);
                    }
                }
                DeleteObject(big);
            }
        }
        let joining = multiplayer() && server.is_some();
        let world = waiting_for_world();
        let message = match (done, lang) {
            (true, 1) if world => "Entrée sur le serveur...".to_owned(),
            (true, 2) if world => "Вход на сервер...".to_owned(),
            (true, 3) if world => "Ingresso nel server...".to_owned(),
            (true, 4) if world => "Entrando en el servidor...".to_owned(),
            (true, 5) if world => "Server wird betreten...".to_owned(),
            (true, _) if world => "Entering the server...".to_owned(),
            (true, 1) if joining => format!("Connexion à {}...", server.as_deref().unwrap_or("")),
            (true, 2) if joining => format!("Подключение к {}...", server.as_deref().unwrap_or("")),
            (true, 3) if joining => format!("Connessione a {}...", server.as_deref().unwrap_or("")),
            (true, 4) if joining => format!("Conectando a {}...", server.as_deref().unwrap_or("")),
            (true, 5) if joining => format!("Verbinden mit {}...", server.as_deref().unwrap_or("")),
            (true, _) if joining => format!("Joining {}...", server.as_deref().unwrap_or("")),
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
        };
        text(
            dc,
            &message,
            RECT { left: cx + rad + px(14.0), top: cy - px(16.0), right: w - px(480.0), bottom: cy + px(16.0) },
            DT_LEFT | DT_VCENTER | DT_SINGLELINE,
            rgb(255, 255, 255),
        );
        // Bottom right: the real share of pipelines made, and under the bar how many of how many.
        // VI-MP: once the shaders are made, no bar and no pipeline count: only "Entering the server...".
        let (made, total) = vi_sp_gpu::pipeline::loading_progress();
        if (total > 0 || done) && !(done && multiplayer()) {
            let share = SHOWN.load(Ordering::Relaxed) as f64 / 10_000.0;
            let bar = RECT { left: w - px(70.0) - px(360.0), top: cy - px(4.0), right: w - px(70.0), bottom: cy + px(4.0) };
            let back = CreateSolidBrush(rgb(90, 70, 110));
            FillRect(dc, &bar, back);
            DeleteObject(back);
            let fill = ((bar.right - bar.left) as f64 * share) as i32;
            if fill > 0 {
                gradient(dc, &RECT { right: bar.left + fill, ..bar }, (233, 30, 140), (120, 50, 200), false);
            }
            SelectObject(dc, bold);
            text(
                dc,
                &format!("{} %", (share * 100.0) as u32),
                RECT { left: bar.left, top: cy - px(44.0), right: bar.right, bottom: cy - px(10.0) },
                DT_RIGHT | DT_SINGLELINE,
                rgb(255, 255, 255),
            );
            if total > 0 {
                SelectObject(dc, normal);
                text(
                    dc,
                    &format!("{} / {} pipelines", grouped(if done { total } else { made.min(total) }), grouped(total)),
                    RECT { left: bar.left - px(120.0), top: cy + px(10.0), right: bar.right, bottom: cy + px(40.0) },
                    DT_RIGHT | DT_SINGLELINE,
                    rgb(235, 225, 245),
                );
            }
        }
        SelectObject(dc, of);
        DeleteObject(normal);
        DeleteObject(bold);
        GdiFlush();
        // BGRA (GDI) to RGBA, opaque.
        let src = std::slice::from_raw_parts(bits as *const u8, (w * h * 4) as usize);
        let out: Vec<[u8; 4]> = src.chunks_exact(4).map(|p| [p[2], p[1], p[0], 255]).collect();
        SelectObject(dc, old);
        DeleteObject(dib);
        DeleteDC(dc);
        Some((width, height, out))
    }
}

/// Whether the player used the keyboard or mouse since the pipelines were made
/// (`GetLastInputInfo`, the system's own last-input time; our presses go through the
/// runner's pad state and are not counted).
fn user_input_since_done() -> bool {
    use windows_sys::Win32::UI::Input::KeyboardAndMouse::{GetLastInputInfo, LASTINPUTINFO};
    static AT_DONE: AtomicU64 = AtomicU64::new(u64::MAX);
    let mut info = LASTINPUTINFO { cbSize: size_of::<LASTINPUTINFO>() as u32, dwTime: 0 };
    // SAFETY: a sized structure of ours.
    if unsafe { GetLastInputInfo(&mut info) } == 0 {
        return false;
    }
    let now = info.dwTime as u64;
    let at = AT_DONE.load(Ordering::Relaxed);
    if at == u64::MAX || !foreground() {
        // Input in another program (the window behind) is not the player's to the game.
        AT_DONE.store(now, Ordering::Relaxed);
        return false;
    }
    now != at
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
fn auto_confirm_running() -> bool {
    LOADING.load(Ordering::Relaxed) || now_ms() < CONFIRM_UNTIL.load(Ordering::Relaxed)
}

/// Whether the title's window `message` is a deactivation to keep from the title: while the
/// loading screen runs, the title stays active when the player uses another window, so its
/// first screens are still confirmed in the background (the title ignores the pad when
/// inactive). The deactivation is given to the title once the presses are over ([`deliver_deactivation`]).
pub fn hide_deactivation(hwnd: HWND, message: u32, wparam: usize) -> bool {
    if !is_title_window(hwnd) || !auto_confirm_running() {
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
    tracing::info!("VI-SP loading screen: the window is in the background, the title is told now");
    // SAFETY: messages posted to the title's window; a destroyed one just fails.
    unsafe {
        wm::PostMessageW(hwnd as HWND, wm::WM_ACTIVATE, wm::WA_INACTIVE as usize, 0);
        wm::PostMessageW(hwnd as HWND, wm::WM_ACTIVATEAPP, 0, 0);
    }
}

/// One step of the loading screen (every [`EVERY`]): the bar, the presses, the end.
/// False when the cover is gone.
fn step() -> bool {
    ANGLE.store((ANGLE.load(Ordering::Relaxed) + 14) % 360, Ordering::Relaxed);
    let t = now_ms();
    let holding = vi_sp_gpu::pipeline::holding_input();
    if holding {
        HOLD_SEEN.store(true, Ordering::Relaxed);
    }
    let (made, of) = vi_sp_gpu::pipeline::loading_progress();
    if !DONE.load(Ordering::Relaxed) {
        estimate(t, made, of);
    }
    let target = if DONE.load(Ordering::Relaxed) {
        10_000
    } else if of > 0 {
        ((made.min(of) * 10_000) / of).min(9_900)
    } else {
        0
    };
    let shown = SHOWN.load(Ordering::Relaxed);
    if target > shown {
        SHOWN.store(shown + ((target - shown) / 4).max(1), Ordering::Relaxed);
    }
    let hold_over = HOLD_SEEN.load(Ordering::Relaxed) && !holding;
    if holding && DONE.load(Ordering::Relaxed) && !super::bink::intro_playing() {
        // The pipelines began after the intro: the loading screen again until they are made.
        DONE.store(false, Ordering::Relaxed);
        CONFIRM_UNTIL.store(0, Ordering::Relaxed);
        CLOSE_AT.store(u64::MAX, Ordering::Relaxed);
        SHOWN.store(0, Ordering::Relaxed);
        tracing::info!("VI-SP loading screen: the pipelines began after the intro");
    }
    let intro_waits = !HOLD_SEEN.load(Ordering::Relaxed) && super::bink::intro_playing() && t > INTRO_NO_HOLD_MS;
    if !DONE.load(Ordering::Relaxed) && !holding && (hold_over || intro_waits || (!HOLD_SEEN.load(Ordering::Relaxed) && t > NO_HOLD_MS)) {
        // The title gets its input: its first screens are confirmed, under the cover.
        DONE.store(true, Ordering::Relaxed);
        CONFIRM_FROM.store(t + 1_000, Ordering::Relaxed);
        CONFIRM_UNTIL.store(t + 1_000 + PRESSES * 1_500, Ordering::Relaxed);
        CLOSE_AT.store(t + GIVE_UP_MS, Ordering::Relaxed);
        tracing::info!("VI-SP loading screen: pipelines made, the title's first screens are confirmed for the player");
    }
    if waiting_for_world() {
        // VI-MP: the server's loading screen until the player is in the world.
        if in_world() || t.saturating_sub(WORLD_FROM.load(Ordering::Relaxed)) > WORLD_WAIT_MS {
            WORLD_FROM.store(u64::MAX, Ordering::Relaxed);
            CONFIRM_UNTIL.store(0, Ordering::Relaxed);
            vi_sp_gpu::overlay::hide();
            LOADING.store(false, Ordering::Relaxed);
            tracing::info!("VI-MP loading screen: the player is in the world, the cover goes");
            return false;
        } else {
            vi_sp_gpu::overlay::show_painted(Arc::new(paint));
            return true;
        }
    }
    if DONE.load(Ordering::Relaxed) && (super::bink::intro_playing() || super::bink::intro_over()) {
        // The intro starts: the cover goes for good, from its first frame. No presses
        // during it; after it, the title's PLAYER screen is still confirmed (seen).
        static UNCOVERED: AtomicBool = AtomicBool::new(false);
        // VI-MP: the server's loading screen stays over the intro and the game's own loading screen
        // (their sounds muted by VI-MP), until the player is in the world.
        if multiplayer() && !waiting_for_world() {
            if super::bink::intro_playing() {
                CONFIRM_FROM.store(t + 1_500, Ordering::Relaxed);
                CONFIRM_UNTIL.store(t + 1_500 + PRESSES * 1_500, Ordering::Relaxed);
            } else if t > CONFIRM_UNTIL.load(Ordering::Relaxed) || vi_sp_gpu::visp_draws_per_frame() >= SCENE_DRAWS {
                CONFIRM_UNTIL.store(0, Ordering::Relaxed);
                WORLD_FROM.store(t, Ordering::Relaxed);
                CLOSE_AT.store(u64::MAX, Ordering::Relaxed);
                tracing::info!("VI-MP loading screen: after the intro, the cover stays until the player is in the world");
            }
            vi_sp_gpu::overlay::show_painted(Arc::new(paint));
            return true;
        }
        if !UNCOVERED.swap(true, Ordering::Relaxed) {
            vi_sp_gpu::overlay::hide();
            tracing::info!("VI-SP loading screen: the intro movie plays, the cover is gone");
        }
        if super::bink::intro_playing() {
            CONFIRM_FROM.store(t + 1_500, Ordering::Relaxed);
            CONFIRM_UNTIL.store(t + 1_500 + PRESSES * 1_500, Ordering::Relaxed);
            return true;
        }
        if t > CONFIRM_UNTIL.load(Ordering::Relaxed) || vi_sp_gpu::visp_draws_per_frame() >= SCENE_DRAWS {
            CONFIRM_UNTIL.store(0, Ordering::Relaxed);
            LOADING.store(false, Ordering::Relaxed);
            return false;
        }
        return true;
    }
    if DONE.load(Ordering::Relaxed) && user_input_since_done() && !multiplayer() {
        // The player pressed a key or moved the mouse: the game is theirs, the cover goes.
        CONFIRM_UNTIL.store(0, Ordering::Relaxed);
        CLOSE_AT.store(t, Ordering::Relaxed);
        tracing::info!("VI-SP loading screen: the player's input, the cover goes");
    }
    if DONE.load(Ordering::Relaxed) && CLOSE_AT.load(Ordering::Relaxed) > t + 1_000 {
        let draws = vi_sp_gpu::visp_draws_per_frame();
        static LOGGED: AtomicU64 = AtomicU64::new(u64::MAX);
        if LOGGED.swap(draws, Ordering::Relaxed) != draws {
            tracing::info!(draws, "VI-SP loading screen: the title's draws per frame");
        }
        if draws >= SCENE_DRAWS {
            // The title's own loading screen (or its world): no more presses, the cover goes
            // (VI-MP: it stays, the server's, until the player is in the world).
            CONFIRM_UNTIL.store(0, Ordering::Relaxed);
            if multiplayer() && !in_world() {
                WORLD_FROM.store(t, Ordering::Relaxed);
                CLOSE_AT.store(u64::MAX, Ordering::Relaxed);
                tracing::info!(draws, "VI-MP loading screen: the title loads its world, the cover stays until the player is in it");
            } else {
                CLOSE_AT.store(t + 800, Ordering::Relaxed);
                tracing::info!(draws, "VI-SP loading screen: the title shows more than its menu, the cover goes");
            }
        }
    }
    if t >= CLOSE_AT.load(Ordering::Relaxed) {
        vi_sp_gpu::overlay::hide();
        LOADING.store(false, Ordering::Relaxed);
        tracing::info!("VI-SP loading screen: gone");
        return false;
    }
    vi_sp_gpu::overlay::show_painted(Arc::new(paint));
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
    if std::env::var("VI_LOADING").map(|v| v.trim() == "0").unwrap_or(false) {
        super::vi_bench::start(parent);
        return;
    }
    // Shown before the first present, so no frame of the title's is ever seen; the
    // intro waits on its first frame until the pipelines are made.
    LOADING.store(true, Ordering::Relaxed);
    vi_sp_gpu::overlay::show_painted(Arc::new(paint));
    super::vi_bench::start(parent);
    let spawned = std::thread::Builder::new().name("vi-sp-loading".into()).spawn(|| {
        tracing::info!("VI-SP loading screen: shown over the title's frames");
        let mut music = true;
        loop {
            let on = step();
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
            std::thread::sleep(EVERY);
        }
        // The presses may run on after the cover: until then the title stays active.
        while auto_confirm_running() {
            std::thread::sleep(EVERY);
        }
        deliver_deactivation();
    });
    if let Err(e) = spawned {
        tracing::warn!("VI-SP loading screen: no thread ({e})");
    }
}

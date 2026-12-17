//! Debug mode's log panel (the launcher's "Debug mode (profiler)" option, `VI_DEBUG_PANEL=1`): the
//! engine's own last log lines, painted in the bottom left corner of the game's frames by the
//! engine's overlay, as the frame rate counter is. It is part of the frame, so it stays whichever
//! window has the focus (the launcher's former see-through window went away with it). F9 hides it
//! and shows it again; the frame rate counter is not its own and stays.

use std::sync::Arc;

use windows_sys::Win32::Foundation::COLORREF;
use windows_sys::Win32::Graphics::Gdi::{
    BI_RGB, BITMAPINFO, BITMAPINFOHEADER, CLEARTYPE_QUALITY, CreateCompatibleDC, CreateDIBSection, CreateFontW, DEFAULT_CHARSET,
    DIB_RGB_COLORS, DT_END_ELLIPSIS, DT_LEFT, DT_NOPREFIX, DT_SINGLELINE, DT_VCENTER, DeleteDC, DeleteObject, DrawTextW, FW_BOLD,
    FW_NORMAL, GdiFlush, SelectObject, SetBkMode, SetTextColor, TRANSPARENT,
};
use windows_sys::Win32::Foundation::RECT;

/// How often the panel looks for new lines.
const EVERY: std::time::Duration = std::time::Duration::from_millis(250);
/// How often F9 is looked at.
const KEY: std::time::Duration = std::time::Duration::from_millis(30);
/// The most lines it shows.
const ROWS: usize = 40;

/// Starts the panel's thread if `VI_DEBUG_PANEL=1` (once).
pub fn start() {
    static ONCE: std::sync::Once = std::sync::Once::new();
    if !std::env::var("VI_DEBUG_PANEL").is_ok_and(|v| v.trim() == "1") {
        return;
    }
    ONCE.call_once(|| {
        let spawned = std::thread::Builder::new().name("vi-debug-panel".into()).spawn(|| {
            let (mut shown, mut hidden, mut held, mut looked) = (u64::MAX, false, false, None::<std::time::Instant>);
            loop {
                std::thread::sleep(KEY);
                let down = f9_down();
                if down && !held {
                    hidden = !hidden;
                    shown = u64::MAX;
                    if hidden {
                        viengine_gpu::overlay::hide_debug();
                    }
                }
                held = down;
                if hidden || looked.is_some_and(|at| at.elapsed() < EVERY) && shown != u64::MAX {
                    continue;
                }
                looked = Some(std::time::Instant::now());
                let (total, lines) = viengine_core::logging::recent(ROWS);
                if total != shown {
                    shown = total;
                    let painter: viengine_gpu::overlay::Painter = Arc::new(move |w, h| paint(w, h, &lines));
                    viengine_gpu::overlay::show_debug(painter);
                }
            }
        });
        if let Err(e) = spawned {
            tracing::warn!("debug panel: no thread ({e})");
        }
    });
}

/// Whether F9 is down while the game has the focus.
fn f9_down() -> bool {
    use windows_sys::Win32::UI::Input::KeyboardAndMouse::{GetAsyncKeyState, VK_F9};
    use windows_sys::Win32::UI::WindowsAndMessaging::{GetForegroundWindow, GetWindowThreadProcessId};
    let mut pid = 0;
    // SAFETY: the window in front may be none; only its process and one key are read.
    unsafe {
        GetWindowThreadProcessId(GetForegroundWindow(), &mut pid);
        pid == std::process::id() && GetAsyncKeyState(i32::from(VK_F9)) < 0
    }
}

fn wide(s: &str) -> Vec<u16> {
    s.encode_utf16().chain(std::iter::once(0)).collect()
}

fn rgb(r: u8, g: u8, b: u8) -> COLORREF {
    u32::from(r) | u32::from(g) << 8 | u32::from(b) << 16
}

/// Draws `s` in `r` (nothing for an empty text: DrawTextW reads a character even then).
///
/// # Safety
/// `dc` is a device context of ours.
unsafe fn draw(dc: windows_sys::Win32::Graphics::Gdi::HDC, s: &str, r: (i32, i32, i32, i32), color: COLORREF) {
    let w: Vec<u16> = s.encode_utf16().collect();
    if w.is_empty() {
        return;
    }
    let mut rect = RECT { left: r.0, top: r.1, right: r.2, bottom: r.3 };
    // SAFETY: a DC of ours, the text's length given.
    unsafe {
        SetTextColor(dc, color);
        DrawTextW(dc, w.as_ptr(), w.len() as i32, &mut rect, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX | DT_VCENTER);
    }
}

/// The panel's picture for an output `width` x `height`: the last lines, newest at the bottom,
/// over a see-through dark ground.
fn paint(width: u32, height: u32, lines: &[(u8, u64, String)]) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    if width < 320 || height < 240 {
        return None;
    }
    let k = (f64::from(height) / 1080.0).clamp(0.75, 2.5);
    let px = |v: f64| (v * k).round() as i32;
    let pw = px(760.0).min(width as i32 / 2).max(240);
    let ph = px(330.0).min(height as i32 / 2).max(120);
    // SAFETY: GDI drawing into a DIB section of ours, read back after GdiFlush.
    unsafe {
        let mut bi: BITMAPINFO = std::mem::zeroed();
        bi.bmiHeader.biSize = size_of::<BITMAPINFOHEADER>() as u32;
        bi.bmiHeader.biWidth = pw;
        bi.bmiHeader.biHeight = -ph;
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
        // The ground (BGRA) and the pink bar at its left.
        let ground = std::slice::from_raw_parts_mut(bits.cast::<u8>(), (pw * ph * 4) as usize);
        for (i, p) in ground.chunks_exact_mut(4).enumerate() {
            let x = (i as i32) % pw;
            let c = if x < px(4.0).max(2) { [170, 110, 240] } else { [22, 8, 14] };
            p[0] = c[0];
            p[1] = c[1];
            p[2] = c[2];
            p[3] = 255;
        }
        SetBkMode(dc, TRANSPARENT as i32);
        let head_face = wide("Segoe UI");
        let mono_face = wide("Consolas");
        let head = CreateFontW(-px(15.0), 0, 0, 0, FW_BOLD as i32, 0, 0, 0, DEFAULT_CHARSET as u32, 0, 0, CLEARTYPE_QUALITY as u32, 0, head_face.as_ptr());
        let mono = CreateFontW(-px(13.0), 0, 0, 0, FW_NORMAL as i32, 0, 0, 0, DEFAULT_CHARSET as u32, 0, 0, CLEARTYPE_QUALITY as u32, 0, mono_face.as_ptr());
        let (mut errors, mut warnings) = (0, 0);
        for l in lines {
            match l.0 {
                3 => errors += 1,
                2 => warnings += 1,
                _ => {}
            }
        }
        let left = px(14.0);
        let prev = SelectObject(dc, head);
        draw(
            dc,
            &format!("VI DEBUG  \u{2022}  {errors} errors, {warnings} warnings  \u{2022}  VIEngine"),
            (left, px(4.0), pw - px(10.0), px(26.0)),
            rgb(255, 255, 255),
        );
        SelectObject(dc, mono);
        let (row, top) = (px(16.0).max(8), px(30.0));
        let rows = ((ph - top - px(4.0)) / row).max(1) as usize;
        let first = lines.len().saturating_sub(rows);
        let mut y = top;
        for (level, seconds, text) in &lines[first..] {
            let (tag, color) = match level {
                3 => ("ERROR", rgb(255, 90, 100)),
                2 => ("WARN ", rgb(255, 200, 80)),
                0 => ("DEBUG", rgb(140, 130, 160)),
                _ => ("INFO ", rgb(120, 200, 255)),
            };
            draw(dc, &format!("{}:{:02}", seconds / 60, seconds % 60), (left, y, px(80.0), y + row), rgb(160, 150, 175));
            draw(dc, tag, (px(84.0), y, px(134.0), y + row), color);
            let text_color = if *level == 1 { rgb(235, 230, 240) } else { color };
            draw(dc, text, (px(138.0), y, pw - px(8.0), y + row), text_color);
            y += row;
        }
        SelectObject(dc, prev);
        DeleteObject(head);
        DeleteObject(mono);
        GdiFlush();
        // BGRA (GDI) to RGBA, a little see-through.
        let src = std::slice::from_raw_parts(bits as *const u8, (pw * ph * 4) as usize);
        let out: Vec<[u8; 4]> = src.chunks_exact(4).map(|p| [p[2], p[1], p[0], 215]).collect();
        SelectObject(dc, old);
        DeleteObject(dib);
        DeleteDC(dc);
        Some((pw as u32, ph as u32, out))
    }
}

//! Input is routed only to the current resource. Never forward arbitrary typing to scripts.
use super::page_keys;
use std::collections::VecDeque;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Mutex, MutexGuard};
use windows_sys::Win32::UI::WindowsAndMessaging as wm;

#[derive(Default)]
struct Input {
    owner: Option<String>,
    typing: bool,
    events: VecDeque<(String, String)>,
    pad: u32,
    high: Option<u16>,
}
/// Our pause menu is there: Escape and the pads' Menu button are its, not the game's.
static PAUSE: AtomicBool = AtomicBool::new(false);
/// A script just gave the input back: the keys that closed it are not for the game until they are up.
static CLOSED: AtomicBool = AtomicBool::new(false);
static INPUT: std::sync::LazyLock<Mutex<Input>> = std::sync::LazyLock::new(Default::default);
fn state() -> MutexGuard<'static, Input> {
    INPUT.lock().unwrap_or_else(|e| e.into_inner())
}
pub fn captured() -> bool {
    state().owner.is_some()
}
pub fn typing() -> bool {
    state().typing
}
pub fn owned_by(resource: &str) -> bool {
    state().owner.as_deref() == Some(resource)
}
pub fn own_pause(on: bool) {
    PAUSE.store(on, Ordering::Relaxed);
}
pub fn pause_owned() -> bool {
    PAUSE.load(Ordering::Relaxed)
}
/// Whether the game is still kept from the keys that closed a script's page; `down`: one of them is.
pub(super) fn closing(down: bool) -> bool {
    if !down {
        CLOSED.store(false, Ordering::Relaxed);
    }
    down && CLOSED.load(Ordering::Relaxed)
}
pub fn capture(resource: &str, mode: &str) -> bool {
    let mut s = state();
    if s.owner.as_deref().is_some_and(|o| o != resource) {
        return false;
    }
    if mode == "off" && s.owner.is_some() {
        CLOSED.store(true, Ordering::Relaxed);
    }
    s.owner = (mode != "off").then(|| resource.into());
    if mode != "off" {
        s.released(None);
    }
    s.typing = mode == "text";
    s.high = None;
    true
}
pub fn clear(resource: &str) {
    let mut s = state();
    if s.owner.as_deref() == Some(resource) {
        s.owner = None;
        s.typing = false;
        s.high = None;
    }
    page_keys::remove(resource);
    s.events.retain(|(r, _)| r != resource);
}
pub fn drain() -> Vec<(String, String)> {
    state().events.drain(..).collect()
}

impl Input {
    fn send(&mut self, value: String) {
        if self.events.len() >= 128 {
            return;
        }
        if let Some(owner) = &self.owner {
            self.events.push_back((owner.clone(), value));
        } else {
            self.run(page_keys::down(&value));
        }
    }
    /// Commands whose key is let go (`None`: all of them).
    fn released(&mut self, key: Option<&str>) {
        self.run(page_keys::up(key));
    }
    fn run(&mut self, commands: Vec<(String, String)>) {
        for (resource, command) in commands {
            if self.events.len() < 128 {
                self.events.push_back((resource, format!("run:{command}")));
            }
        }
    }
}
pub(super) fn pad(buttons: u32, menu: u32, keys: &[(u32, &str)]) -> bool {
    let mut s = state();
    let pressed = buttons & !s.pad;
    s.pad = buttons;
    if s.owner.is_none() {
        if pause_owned() && keys.iter().any(|&(bit, key)| key == "ESCAPE" && bit & menu != 0 && pressed & bit != 0) {
            s.run(page_keys::down("ESCAPE"));
        }
        return false;
    }
    for &(bit, key) in keys {
        if pressed & bit != 0 {
            s.send(key.into());
        }
    }
    true
}

pub(super) fn message(
    hwnd: windows_sys::Win32::Foundation::HWND,
    msg: u32,
    wp: usize,
    lp: isize,
) -> bool {
    if !matches!(
        msg,
        wm::WM_KILLFOCUS
            | wm::WM_KEYDOWN
            | wm::WM_KEYUP
            | wm::WM_MBUTTONDOWN
            | wm::WM_MBUTTONUP
            | wm::WM_XBUTTONDOWN
            | wm::WM_XBUTTONUP
            | wm::WM_CHAR
            | wm::WM_MOUSEMOVE
            | wm::WM_LBUTTONDOWN
            | wm::WM_MOUSEWHEEL
    ) {
        return false;
    }
    let mut s = state();
    let active = s.owner.is_some();
    if msg == wm::WM_KILLFOCUS {
        s.events.clear();
        s.released(None);
        if active {
            s.send("LOST".into());
            s.owner = None;
            s.typing = false;
            s.high = None;
        }
        return false;
    }
    // The mouse's middle and side buttons are keys like the others.
    let button = match msg {
        wm::WM_MBUTTONDOWN | wm::WM_MBUTTONUP => Some("MOUSE3"),
        wm::WM_XBUTTONDOWN | wm::WM_XBUTTONUP => Some(if wp >> 16 == 1 { "MOUSE4" } else { "MOUSE5" }),
        _ => None,
    };
    if matches!(msg, wm::WM_KEYUP | wm::WM_MBUTTONUP | wm::WM_XBUTTONUP) {
        if let Some(key) = button.map(str::to_owned).or_else(|| page_keys::of_vk(wp)) {
            s.released(Some(&key));
        }
        return active;
    }
    if let Some(button) = button {
        if !s.typing {
            s.send(button.into());
        }
        return active;
    }
    if !active && msg != wm::WM_KEYDOWN {
        return false;
    }
    if msg == wm::WM_KEYDOWN {
        if lp & (1 << 30) != 0 && !(s.typing && wp == 8) {
            return active;
        }
        let Some(key) = page_keys::of_vk(wp) else { return active };
        s.send(key);
    } else if s.typing && msg == wm::WM_CHAR {
        let c = wp as u16;
        if (0xd800..=0xdbff).contains(&c) {
            s.high = Some(c);
        } else if let Some(Ok(ch)) = char::decode_utf16(s.high.take().into_iter().chain([c])).next()
        {
            if !ch.is_control() {
                s.send(format!("char:{ch}"));
            }
        }
    } else if !s.typing && msg == wm::WM_MOUSEWHEEL {
        s.send(
            if (wp >> 16) as i16 > 0 {
                "WHEELUP"
            } else {
                "WHEELDOWN"
            }
            .into(),
        );
    } else if !s.typing && matches!(msg, wm::WM_MOUSEMOVE | wm::WM_LBUTTONDOWN) {
        drop(s);
        let mut rect = windows_sys::Win32::Foundation::RECT::default();
        // SAFETY: this is the current host window and our writable client rectangle.
        if unsafe { wm::GetClientRect(hwnd, &mut rect) } != 0 && rect.right > 0 && rect.bottom > 0 {
            let mut s = state();
            if s.owner.is_none() || s.typing {
                return false;
            }
            const LEFT: usize = 1;
            let kind = if msg == wm::WM_MOUSEMOVE {
                if wp & LEFT != 0 { "drag" } else { "hover" }
            } else {
                "click"
            };
            if kind != "click"
                && s.events
                    .back()
                    .is_some_and(|(_, v)| v.starts_with(&format!("{kind}:")))
            {
                s.events.pop_back();
            }
            s.send(format!(
                "{kind}:{}:{}",
                lp as i16 as f32 / rect.right as f32,
                (lp >> 16) as i16 as f32 / rect.bottom as f32
            ));
        }
    }
    active
}

/// Puts a text in the clipboard.
pub fn copy_text(text: &str) -> bool {
    use windows_sys::Win32::System::{
        DataExchange::{CloseClipboard, EmptyClipboard, OpenClipboard, SetClipboardData},
        Memory::{GMEM_MOVEABLE, GlobalAlloc, GlobalLock, GlobalUnlock},
    };
    use windows_sys::Win32::Foundation::GlobalFree;
    const UNICODE: u32 = 13;
    let wide: Vec<u16> = text.encode_utf16().chain([0]).collect();
    // SAFETY: a movable block of the text's size, filled while locked; Windows owns it once it is set.
    unsafe {
        if OpenClipboard(std::ptr::null_mut()) == 0 {
            return false;
        }
        EmptyClipboard();
        let block = GlobalAlloc(GMEM_MOVEABLE, wide.len() * 2);
        let to = if block.is_null() { std::ptr::null_mut() } else { GlobalLock(block).cast::<u16>() };
        let mut good = false;
        if !to.is_null() {
            std::ptr::copy_nonoverlapping(wide.as_ptr(), to, wide.len());
            GlobalUnlock(block);
            good = !SetClipboardData(UNICODE, block).is_null();
        }
        if !good && !block.is_null() {
            GlobalFree(block);
        }
        CloseClipboard();
        good
    }
}

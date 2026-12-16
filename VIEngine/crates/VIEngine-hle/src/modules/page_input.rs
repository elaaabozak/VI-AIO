//! Input is routed only to the current resource. Never forward arbitrary typing to scripts.
use std::collections::{BTreeMap, VecDeque};
use std::sync::{Mutex, MutexGuard};
use windows_sys::Win32::UI::WindowsAndMessaging as wm;

#[derive(Default)]
struct Input {
    owner: Option<String>,
    typing: bool,
    bindings: BTreeMap<String, Vec<String>>,
    events: VecDeque<(String, String)>,
    pad: u32,
    high: Option<u16>,
}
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
pub fn bind(resource: &str, key: &str) -> bool {
    if key.is_empty() || key.len() > 20 {
        return false;
    }
    let mut s = state();
    let keys = s.bindings.entry(resource.into()).or_default();
    if keys.iter().any(|k| k == key) {
        return true;
    }
    if keys.len() >= 64 {
        return false;
    }
    keys.push(key.into());
    true
}
pub fn capture(resource: &str, mode: &str) -> bool {
    let mut s = state();
    if s.owner.as_deref().is_some_and(|o| o != resource) {
        return false;
    }
    s.owner = (mode != "off").then(|| resource.into());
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
    s.bindings.remove(resource);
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
        } else if let Some((r, _)) = self.bindings.iter().find(|(_, ks)| ks.contains(&value)) {
            self.events.push_back((r.clone(), format!("bind:{value}")));
        }
    }
}
pub(super) fn pad(buttons: u32, keys: &[(u32, &str)]) -> bool {
    let mut s = state();
    let pressed = buttons & !s.pad;
    s.pad = buttons;
    if s.owner.is_none() {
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
        if active {
            s.send("LOST".into());
            s.owner = None;
            s.typing = false;
            s.high = None;
        }
        return false;
    }
    if !active && (msg != wm::WM_KEYDOWN || s.bindings.is_empty()) {
        return false;
    }
    if msg == wm::WM_KEYDOWN {
        if lp & (1 << 30) != 0 && !(s.typing && wp == 8) {
            return active;
        }
        let key = match wp {
            8 => "BACK".into(),
            9 => "TAB".into(),
            13 => "RETURN".into(),
            27 => "ESCAPE".into(),
            32 => "SPACE".into(),
            33 => "PAGEUP".into(),
            34 => "PAGEDOWN".into(),
            37 => "LEFT".into(),
            38 => "UP".into(),
            39 => "RIGHT".into(),
            40 => "DOWN".into(),
            48..=57 | 65..=90 => (wp as u8 as char).to_string(),
            112..=123 => format!("F{}", wp - 111),
            _ => return active,
        };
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
            let kind = if msg == wm::WM_MOUSEMOVE {
                "hover"
            } else {
                "click"
            };
            if kind == "hover"
                && s.events
                    .back()
                    .is_some_and(|(_, v)| v.starts_with("hover:"))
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

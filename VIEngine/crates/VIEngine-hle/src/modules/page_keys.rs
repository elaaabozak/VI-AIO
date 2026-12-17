//! The keys a server's scripts ask for (`RegisterKeyMapping`), and the player's own choices: each
//! command has the key its script gives it until the player picks another one in the pause menu.
//! The choices stay on this PC (`VI_MP_KEYS`), by resource and command, for every server.

use std::collections::BTreeMap;
use std::path::PathBuf;
use std::sync::{Mutex, MutexGuard};

/// The most keys of one resource, and the longest text of each part.
const MOST: usize = 64;

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Mapping {
    pub resource: String,
    /// What runs; `+name` runs when the key goes down and `-name` when it comes up.
    pub command: String,
    pub description: String,
    /// The script's key, and the one in use (empty: none).
    pub default: String,
    pub key: String,
}

#[derive(Default)]
struct Keys {
    list: Vec<Mapping>,
    /// `resource:command` to the player's key.
    chosen: BTreeMap<String, String>,
    loaded: bool,
    /// The `+` commands whose key is down: key, resource, command.
    held: Vec<(String, String, String)>,
}
static KEYS: Mutex<Option<Keys>> = Mutex::new(None);

struct Held(MutexGuard<'static, Option<Keys>>);
impl std::ops::Deref for Held {
    type Target = Keys;
    fn deref(&self) -> &Keys {
        self.0.as_ref().expect("made by keys()")
    }
}
impl std::ops::DerefMut for Held {
    fn deref_mut(&mut self) -> &mut Keys {
        self.0.as_mut().expect("made by keys()")
    }
}
fn keys() -> Held {
    let mut k = KEYS.lock().unwrap_or_else(|e| e.into_inner());
    let k_mut = k.get_or_insert_with(Keys::default);
    if !k_mut.loaded {
        k_mut.loaded = true;
        if let Some(text) = file().and_then(|f| std::fs::read_to_string(f).ok()) {
            k_mut.chosen = parse(&text);
        }
    }
    Held(k)
}

fn file() -> Option<PathBuf> {
    std::env::var_os("VI_MP_KEYS").filter(|v| !v.is_empty()).map(PathBuf::from)
}
fn parse(text: &str) -> BTreeMap<String, String> {
    text.lines()
        .filter_map(|l| l.split_once(" = "))
        .filter_map(|(name, key)| {
            let key = if key.trim() == "NONE" { String::new() } else { canonical(key)? };
            Some((name.trim().to_owned(), key))
        })
        .take(4096)
        .collect()
}
fn save(chosen: &BTreeMap<String, String>) {
    let Some(path) = file() else { return };
    let text: String = chosen.iter().map(|(n, k)| format!("{n} = {}\n", if k.is_empty() { "NONE" } else { k })).collect();
    if let Some(dir) = path.parent() {
        let _ = std::fs::create_dir_all(dir);
    }
    let new = path.with_extension("new");
    if let Err(error) = std::fs::write(&new, text).and_then(|()| std::fs::rename(&new, &path)) {
        tracing::warn!(%error, "the players' own keys were not saved");
    }
}

const NAMED: &[(u8, &str)] = &[
    (0x04, "MOUSE3"), (0x05, "MOUSE4"), (0x06, "MOUSE5"), (0x08, "BACK"), (0x09, "TAB"), (0x0D, "RETURN"), (0x10, "SHIFT"),
    (0x11, "CTRL"), (0x14, "CAPSLOCK"), (0x1B, "ESCAPE"), (0x20, "SPACE"), (0x21, "PAGEUP"), (0x22, "PAGEDOWN"), (0x23, "END"),
    (0x24, "HOME"), (0x25, "LEFT"), (0x26, "UP"), (0x27, "RIGHT"), (0x28, "DOWN"), (0x2D, "INSERT"), (0x2E, "DELETE"),
    (0x6A, "MULTIPLY"), (0x6B, "ADD"), (0x6D, "SUBTRACT"), (0x6E, "DECIMAL"), (0x6F, "DIVIDE"), (0xBA, "SEMICOLON"), (0xBB, "PLUS"),
    (0xBC, "COMMA"), (0xBD, "MINUS"), (0xBE, "PERIOD"), (0xBF, "SLASH"), (0xC0, "GRAVE"), (0xDB, "LBRACKET"), (0xDC, "BACKSLASH"),
    (0xDD, "RBRACKET"), (0xDE, "QUOTE"), (0xDF, "OEM_8"), (0xE2, "OEM_102"),
];
/// The other names scripts give the same keys.
const ALSO: &[(&str, &str)] = &[
    ("ENTER", "RETURN"), ("ESC", "ESCAPE"), ("BACKSPACE", "BACK"), ("LSHIFT", "SHIFT"), ("RSHIFT", "SHIFT"), ("LCONTROL", "CTRL"),
    ("RCONTROL", "CTRL"), ("CONTROL", "CTRL"), ("CAPITAL", "CAPSLOCK"), ("PRIOR", "PAGEUP"), ("NEXT", "PAGEDOWN"), ("PGUP", "PAGEUP"),
    ("PGDN", "PAGEDOWN"), ("DEL", "DELETE"), ("INS", "INSERT"), ("MOUSE_MIDDLE", "MOUSE3"), ("MOUSE_EXTRABTN1", "MOUSE4"),
    ("MOUSE_EXTRABTN2", "MOUSE5"), ("EQUALS", "PLUS"), ("TILDE", "GRAVE"), ("OEM_1", "SEMICOLON"), ("OEM_2", "SLASH"), ("OEM_3", "GRAVE"),
    ("OEM_4", "LBRACKET"), ("OEM_5", "BACKSLASH"), ("OEM_6", "RBRACKET"), ("OEM_7", "QUOTE"),
];

/// A key's name here from any of its names; nothing for what is no key of ours.
pub fn canonical(name: &str) -> Option<String> {
    let name = name.trim().to_ascii_uppercase();
    let name = ALSO.iter().find(|a| a.0 == name).map_or(name.as_str(), |a| a.1);
    let single = name.len() == 1 && name.as_bytes()[0].is_ascii_alphanumeric();
    let numbered = |prefix: &str, from: u8, to: u8| {
        name.strip_prefix(prefix).and_then(|n| n.parse::<u8>().ok().filter(|v| v.to_string() == n)).is_some_and(|n| (from..=to).contains(&n))
    };
    (single || numbered("F", 1, 24) || numbered("NUMPAD", 0, 9) || NAMED.iter().any(|k| k.1 == name)).then(|| name.to_owned())
}
/// A Windows key's name.
pub fn of_vk(vk: usize) -> Option<String> {
    let vk = u8::try_from(vk).ok()?;
    Some(match vk {
        b'0'..=b'9' | b'A'..=b'Z' => char::from(vk).to_string(),
        0x60..=0x69 => format!("NUMPAD{}", vk - 0x60),
        0x70..=0x87 => format!("F{}", vk - 0x6F),
        _ => NAMED.iter().find(|k| k.0 == vk)?.1.to_owned(),
    })
}
/// The Windows key of a name.
pub fn vk(name: &str) -> Option<u8> {
    let name = canonical(name)?;
    (1..=255u8).find(|vk| of_vk(usize::from(*vk)).as_deref() == Some(&name))
}

/// A script's command on a key, the player's own when they chose one. False when it cannot be kept.
pub fn add(resource: &str, command: &str, description: &str, default: &str) -> bool {
    let plain = |t: &str, most: usize| t.len() <= most && !t.chars().any(char::is_control);
    if command.is_empty() || !plain(command, 64) || command.contains([' ', '=']) || !plain(description, 160) {
        return false;
    }
    let default = if default.trim().is_empty() {
        String::new()
    } else {
        match canonical(default) {
            Some(key) => key,
            None => return false,
        }
    };
    let command = command.to_ascii_lowercase();
    let mut k = keys();
    let key = k.chosen.get(&format!("{resource}:{command}")).cloned().unwrap_or_else(|| default.clone());
    if let Some(old) = k.list.iter_mut().find(|m| m.resource == resource && m.command == command) {
        (old.description, old.default, old.key) = (description.to_owned(), default, key);
        return true;
    }
    if k.list.iter().filter(|m| m.resource == resource).count() >= MOST {
        return false;
    }
    k.list.push(Mapping { resource: resource.to_owned(), command, description: description.to_owned(), default, key });
    true
}
/// The player's key for a command; nothing: back to the script's own.
pub fn choose(resource: &str, command: &str, key: Option<&str>) -> bool {
    let key = match key {
        Some("") => Some(String::new()),
        Some(name) => match canonical(name) {
            Some(key) => Some(key),
            None => return false,
        },
        None => None,
    };
    let mut k = keys();
    let Some(m) = k.list.iter_mut().find(|m| m.resource == resource && m.command == command) else { return false };
    m.key = key.clone().unwrap_or_else(|| m.default.clone());
    let same = m.key == m.default;
    let name = format!("{resource}:{command}");
    match key {
        Some(key) if !same => k.chosen.insert(name, key),
        _ => k.chosen.remove(&name),
    };
    save(&k.chosen);
    true
}
pub fn list() -> Vec<Mapping> {
    keys().list.clone()
}
pub fn key_of(resource: &str, command: &str) -> Option<String> {
    let k = keys();
    let of = |own: bool| k.list.iter().find(|m| m.command.eq_ignore_ascii_case(command) && (!own || m.resource == resource));
    of(true).or_else(|| of(false)).map(|m| m.key.clone())
}
pub fn remove(resource: &str) {
    let mut k = keys();
    k.list.retain(|m| m.resource != resource);
    k.held.retain(|h| h.1 != resource);
}
/// What a key going down runs: resource and command, for each command on it.
pub fn down(key: &str) -> Vec<(String, String)> {
    let mut k = keys();
    let run: Vec<_> = k.list.iter().filter(|m| !m.key.is_empty() && m.key == key).map(|m| (m.resource.clone(), m.command.clone())).collect();
    for (resource, command) in &run {
        if command.starts_with('+') && !k.held.iter().any(|h| h.1 == *resource && h.2 == *command) {
            k.held.push((key.to_owned(), resource.clone(), command.clone()));
        }
    }
    run
}
/// What a key coming up runs; nothing given: every key is let go (the game lost the keyboard).
pub fn up(key: Option<&str>) -> Vec<(String, String)> {
    let mut k = keys();
    let mut run = Vec::new();
    k.held.retain(|(held, resource, command)| {
        let keep = key.is_some_and(|key| key != held);
        if !keep {
            run.push((resource.clone(), format!("-{}", &command[1..])));
        }
        keep
    });
    run
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn names_of_keys() {
        for vk in 1..=255usize {
            if let Some(name) = of_vk(vk) {
                assert_eq!(canonical(&name).as_deref(), Some(&*name));
                assert_eq!(super::vk(&name).map(usize::from), Some(vk), "{name}");
            }
        }
        assert_eq!(canonical("lmenu"), None);
        assert_eq!(canonical("oem_3").as_deref(), Some("GRAVE"));
        assert_eq!((canonical("f25"), canonical("F01"), canonical("numpad10")), (None, None, None));
    }

    #[test]
    fn the_players_keys() {
        let dir = std::env::temp_dir().join(format!("vimp-keys-{}", std::process::id()));
        let path = dir.join("keys.txt");
        // SAFETY: the only test that reads or writes this variable.
        unsafe { std::env::set_var("VI_MP_KEYS", &path) };
        assert!(add("cars", "Lights", "The lights", "l") && add("cars", "+horn", "The horn", "") && add("phone", "call", "Call", "L"));
        assert!(!add("cars", "two words", "", "K") && !add("cars", "x", "", "NOTAKEY"));
        assert_eq!(down("L"), [("cars".to_owned(), "lights".to_owned()), ("phone".to_owned(), "call".to_owned())]);
        assert!(choose("cars", "+horn", Some("h")) && choose("phone", "call", Some("")));
        assert_eq!((down("H").len(), down("H").len(), up(Some("L")).len()), (1, 1, 0));
        assert_eq!(up(None), [("cars".to_owned(), "-horn".to_owned())]);
        assert_eq!(std::fs::read_to_string(&path).unwrap(), "cars:+horn = H\nphone:call = NONE\n");
        // The resource comes back: the player's key again, until it is given back to the script.
        remove("cars");
        assert!(add("cars", "+horn", "The horn", "J") && key_of("", "+horn").as_deref() == Some("H"));
        assert!(choose("cars", "+horn", None) && key_of("cars", "+horn").as_deref() == Some("J"));
        assert_eq!(parse(&std::fs::read_to_string(&path).unwrap()), BTreeMap::from([("phone:call".to_owned(), String::new())]));
        remove("cars");
        remove("phone");
        let _ = std::fs::remove_dir_all(dir);
    }
}

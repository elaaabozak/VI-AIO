//! Apply the launcher language at initial startup and on each profile read.
use std::sync::LazyLock;

use windows_sys::Win32::Foundation::{ERROR_INSUFFICIENT_BUFFER, SetLastError};

use crate::HleModule;

fn locale(code: &str) -> Option<Vec<u16>> {
    let tag = match code.trim() {
        "en" => "en-US",
        "fr" => "fr-FR",
        "ru" => "ru-RU",
        "it" => "it-IT",
        "es" => "es-ES",
        "de" => "de-DE",
        _ => return None,
    };
    Some(tag.encode_utf16().chain([0]).collect())
}

/// The profile's data and the header the title keeps beside it.
pub(super) const PROFILE: &str = "SettingsProfileSettings";
pub(super) const DATA: &str = "Save Game Data";
pub(super) const HEADER: &str = "Save Game Header";

// The checksum inside the ASAV v2 data covers its 368-byte header only, but
// the companion header also signs the whole data (`sign`). Only the eight hex
// digits in the JSON payload are replaced, never the disk files.
pub(super) fn apply_profile(data: &mut [u8]) {
    let Some(tag) = DEFAULT.as_deref() else {
        return;
    };
    apply_tag(data, tag);
}

/// The companion header for the data `apply_profile` changes: without it the
/// title refuses the profile and shows its "Load error" page.
pub(super) fn apply_header(header: &mut [u8], data: &[u8]) {
    if DEFAULT.is_none() {
        return;
    }
    let mut changed = data.to_vec();
    apply_profile(&mut changed);
    sign(header, data, &changed);
}

/// The title's hash: Jenkins one-at-a-time, each byte sign-extended.
fn joaat(data: &[u8], seed: u32) -> u32 {
    let mut h = seed;
    for &b in data {
        h = h.wrapping_add(b as i8 as u32).wrapping_mul(1025);
        h ^= h >> 6;
    }
    h = h.wrapping_mul(9);
    h ^= h >> 11;
    h.wrapping_mul(32769)
}

/// The header's hash of its own fields, in the order the title reads them.
fn header_hash(header: &[u8]) -> u32 {
    [
        0x10..0x18,
        0x24..0x124,
        0x18..0x1c,
        0x1c..0x20,
        0x20..0x24,
        0x08..0x0c,
    ]
    .into_iter()
    .fold(0, |h, range| joaat(&header[range], h))
}

/// Signs `header` again for `changed`, when it was valid for `data`: one that
/// was not stays refused by the title, as without the language.
fn sign(header: &mut [u8], data: &[u8], changed: &[u8]) {
    if header.len() != 0x128
        || header[0x08..0x0c] != joaat(data, 0).to_le_bytes()
        || header[0x0c..0x10] != header_hash(header).to_le_bytes()
    {
        return;
    }
    header[0x08..0x0c].copy_from_slice(&joaat(changed, 0).to_le_bytes());
    let hash = header_hash(header);
    header[0x0c..0x10].copy_from_slice(&hash.to_le_bytes());
}

fn apply_tag(data: &mut [u8], tag: &[u16]) {
    const START: usize = 368;
    if data.len() < START
        || !data.starts_with(b"ASAV\x02\0\0\0")
        || data[20..24] != (START as u32).to_le_bytes()
        || data[28..32] != (data.len() as u32).to_le_bytes()
        || data[360..364] != data[28..32]
        || !data[296..].starts_with(b"SettingsProfileSettings\0")
    {
        return;
    }
    let Ok(json) = std::str::from_utf8(&data[START..]) else {
        return;
    };
    // JOAAT("language"), followed by its hashed two-letter code.
    let Some((_, rest)) = json.split_once(r#""$0x4b62d3b2""#) else {
        return;
    };
    let mut field = rest;
    for part in [":", "{", r#""$data""#, ":", "\"0x"] {
        let Some(next) = field.trim_start().strip_prefix(part) else {
            return;
        };
        field = next;
    }
    if field.as_bytes().get(8) != Some(&b'"')
        || !field.as_bytes()[..8].iter().all(u8::is_ascii_hexdigit)
    {
        return;
    }
    let offset = data.len() - field.len();
    let mut hash = 0u32;
    for &unit in &tag[..2] {
        hash = hash.wrapping_add(u32::from(unit)).wrapping_mul(1025);
        hash ^= hash >> 6;
    }
    hash = hash.wrapping_mul(9);
    hash ^= hash >> 11;
    hash = hash.wrapping_mul(32769);
    data[offset..offset + 8].copy_from_slice(format!("{hash:08x}").as_bytes());
}

static DEFAULT: LazyLock<Option<Vec<u16>>> =
    LazyLock::new(|| locale(&std::env::var("VI_LANG").ok()?));

pub(super) fn module() -> Option<HleModule> {
    // Leave the original Windows import intact for standalone launches.
    DEFAULT.as_ref()?;
    Some(HleModule {
        name: "title locale",
        dlls: &["api-ms-win-core-localization-l1-2-0.dll"],
        exports: vec![crate::hle_export!(GetUserDefaultLocaleName)],
    })
}

#[allow(non_snake_case)]
unsafe extern "system" fn GetUserDefaultLocaleName(out: *mut u16, capacity: i32) -> i32 {
    let Some(tag) = DEFAULT.as_deref() else {
        return 0;
    };
    // SAFETY: the title supplies the output buffer under the Windows ABI.
    unsafe { write_locale(tag, out, capacity) }
}

unsafe fn write_locale(tag: &[u16], out: *mut u16, capacity: i32) -> i32 {
    if out.is_null() || capacity < tag.len() as i32 {
        // SAFETY: only changes the calling thread's last error.
        unsafe { SetLastError(ERROR_INSUFFICIENT_BUFFER) };
        return 0;
    }
    // SAFETY: caller provides capacity writable units distinct from our tag.
    unsafe { std::ptr::copy_nonoverlapping(tag.as_ptr(), out, tag.len()) };
    tag.len() as i32
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn existing_profile_changes_only_the_language_value() {
        let mut data = vec![0; 368];
        data[..8].copy_from_slice(b"ASAV\x02\0\0\0");
        data[20..24].copy_from_slice(&368u32.to_le_bytes());
        data[296..319].copy_from_slice(b"SettingsProfileSettings");
        data.extend_from_slice(br#"{"$0x4b62d3b2": {"$data": "0xaa176149"}}"#);
        let size = (data.len() as u32).to_le_bytes();
        data[28..32].copy_from_slice(&size);
        data[360..364].copy_from_slice(&size);
        let original = data.clone();
        apply_tag(&mut data, &locale("en").unwrap());
        assert_eq!(&data[368..], br#"{"$0x4b62d3b2": {"$data": "0x08659ed8"}}"#);
        apply_tag(&mut data, &locale("fr").unwrap());
        assert_eq!(data, original);
    }

    #[test]
    fn the_header_follows_the_changed_data_only_when_it_was_valid() {
        // Bytes above 0x7f are sign-extended.
        assert_eq!(joaat(b"fr", 0), 0xaa17_6149);
        assert_eq!(joaat(&[0xea, 0x00, 0x7f], 0), 0x257b_ec8e);
        let (data, changed) = (b"{\"a\": 1}".as_slice(), b"{\"a\": 2}".as_slice());
        let mut header = vec![0u8; 0x128];
        header[..4].copy_from_slice(&6u32.to_le_bytes());
        header[0x24..0x2a].copy_from_slice(b"P\0r\0\xea\0");
        let broken = header.clone();
        sign(&mut header, data, changed);
        assert_eq!(header, broken);
        header[0x08..0x0c].copy_from_slice(&joaat(data, 0).to_le_bytes());
        let hash = header_hash(&header);
        header[0x0c..0x10].copy_from_slice(&hash.to_le_bytes());
        let original = header.clone();
        sign(&mut header, data, changed);
        assert_eq!(header[0x08..0x0c], joaat(changed, 0).to_le_bytes());
        assert_eq!(header[0x0c..0x10], header_hash(&header).to_le_bytes());
        sign(&mut header, changed, data);
        assert_eq!(header, original);
    }

    #[test]
    fn launcher_defaults_and_buffer_limits() {
        for tag in ["en-US", "fr-FR", "ru-RU", "it-IT", "es-ES", "de-DE"] {
            let value = locale(&tag[..2]).unwrap();
            let mut out = [42; 7];
            // SAFETY: the array has space for both declared capacities.
            unsafe {
                assert_eq!(write_locale(&value, out.as_mut_ptr(), 5), 0);
                assert_eq!(out, [42; 7]);
                assert_eq!(write_locale(&value, out.as_mut_ptr(), 6), 6);
            }
            assert_eq!(String::from_utf16(&out[..5]).unwrap(), tag);
            assert_eq!(&out[5..], &[0, 42]);
        }
        assert!(locale("").is_none());
        assert!(locale("unknown").is_none());
    }
}

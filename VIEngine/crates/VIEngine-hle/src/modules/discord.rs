//! "VI-Single Player" on the player's Discord profile while the solo game runs.
//!
//! The Discord app of this PC takes an activity from any program of the same user over a local pipe
//! (`\\.\pipe\discord-ipc-0` to `-9`): no account link, no web page, no permission asked, nothing sent over
//! the network by us. Discord removes the activity by itself when the pipe closes, so when the game ends.
//! Off with `VI_DISCORD=0` (the launcher's "Show on Discord"). Multiplayer has its own activity, the launcher's.

use std::io::{self, Read, Write};
use std::time::{Duration, SystemTime, UNIX_EPOCH};

/// VI's application on Discord (the one multiplayer uses, `vimp_social.inc`).
const APP: &str = "1580396550281240709";
const NAME: &str = "VI-Single Player";
/// Discord not open, or closed: looked for again this much later.
const RETRY: Duration = Duration::from_secs(20);

const HANDSHAKE: u32 = 0;
const FRAME: u32 = 1;
const CLOSE: u32 = 2;
const PING: u32 = 3;
const PONG: u32 = 4;

/// Starts the activity's thread (once, solo only). `lang`: the launcher's language.
pub fn start(lang: u8) {
    static ONCE: std::sync::Once = std::sync::Once::new();
    if std::env::var("VI_DISCORD").is_ok_and(|v| v.trim() == "0") {
        return;
    }
    ONCE.call_once(|| {
        let since = SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs());
        let spawned = std::thread::Builder::new().name("vi-discord".into()).spawn(move || {
            loop {
                if let Some(mut pipe) = open() {
                    // Ends when Discord closes the pipe.
                    if let Err(e) = session(&mut pipe, mode(lang), since) {
                        tracing::debug!("discord: {e}");
                    }
                }
                std::thread::sleep(RETRY);
            }
        });
        if let Err(e) = spawned {
            tracing::warn!("discord: no thread ({e})");
        }
    });
}

fn mode(lang: u8) -> &'static str {
    match lang {
        1 => "Mode histoire",
        2 => "Сюжетный режим",
        3 => "Modalità storia",
        4 => "Modo historia",
        5 => "Story-Modus",
        _ => "Story Mode",
    }
}

fn open() -> Option<std::fs::File> {
    (0..10).find_map(|n| std::fs::OpenOptions::new().read(true).write(true).open(format!(r"\\.\pipe\discord-ipc-{n}")).ok())
}

/// Says hello, sets the activity, then answers Discord until it goes.
fn session(pipe: &mut (impl Read + Write), mode: &str, since: u64) -> io::Result<()> {
    send(pipe, HANDSHAKE, &format!(r#"{{"v":1,"client_id":"{APP}"}}"#))?;
    let (op, hello) = receive(pipe)?;
    if op != FRAME {
        return Err(io::Error::other(hello));
    }
    send(pipe, FRAME, &activity(mode, since))?;
    let mut named = false;
    loop {
        let (op, text) = receive(pipe)?;
        match op {
            PING => send(pipe, PONG, &text)?,
            CLOSE => return Err(io::Error::other(text)),
            // Discord's answer holds the activity as it shows it. A Discord that keeps the application's own
            // name gets ours on the second line.
            FRAME if !named && text.contains("SET_ACTIVITY") => {
                named = true;
                if text.contains(r#""evt":"ERROR""#) || !text.contains(&format!(r#""name":"{NAME}""#)) {
                    tracing::info!("discord: the activity's name was not taken, shown on its second line");
                    send(pipe, FRAME, &activity(&format!("{NAME} - {mode}"), since))?;
                }
            }
            _ => {}
        }
    }
}

/// The texts are ours and hold nothing JSON would need escaped.
fn activity(details: &str, since: u64) -> String {
    let pid = std::process::id();
    format!(
        r#"{{"cmd":"SET_ACTIVITY","nonce":"vi-{since}","args":{{"pid":{pid},"activity":{{"type":0,"name":"{NAME}","details":"{details}","timestamps":{{"start":{since}}}}}}}}}"#
    )
}

/// A frame: the operation and the text's length, both u32 little-endian, then the text. In one write, as the
/// pipe's reader expects.
fn send(pipe: &mut impl Write, op: u32, text: &str) -> io::Result<()> {
    let mut frame = Vec::with_capacity(8 + text.len());
    frame.extend_from_slice(&op.to_le_bytes());
    frame.extend_from_slice(&(text.len() as u32).to_le_bytes());
    frame.extend_from_slice(text.as_bytes());
    pipe.write_all(&frame)
}

fn receive(pipe: &mut impl Read) -> io::Result<(u32, String)> {
    let mut word = [0u8; 4];
    pipe.read_exact(&mut word)?;
    let op = u32::from_le_bytes(word);
    pipe.read_exact(&mut word)?;
    let len = u32::from_le_bytes(word) as usize;
    if len > 1 << 20 {
        return Err(io::Error::other("a frame too long"));
    }
    let mut text = vec![0u8; len];
    pipe.read_exact(&mut text)?;
    Ok((op, String::from_utf8_lossy(&text).into_owned()))
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Discord's side: what it will say, and what it was told.
    struct Discord {
        says: io::Cursor<Vec<u8>>,
        told: Vec<u8>,
    }
    impl Read for Discord {
        fn read(&mut self, buf: &mut [u8]) -> io::Result<usize> {
            self.says.read(buf)
        }
    }
    impl Write for Discord {
        fn write(&mut self, buf: &[u8]) -> io::Result<usize> {
            self.told.write(buf)
        }
        fn flush(&mut self) -> io::Result<()> {
            Ok(())
        }
    }

    fn run(answers: &[(u32, &str)]) -> Vec<(u32, String)> {
        let mut says = Vec::new();
        for (op, text) in answers {
            send(&mut says, *op, text).unwrap();
        }
        let mut d = Discord { says: io::Cursor::new(says), told: Vec::new() };
        assert!(session(&mut d, mode(1), 7).is_err(), "the pipe's end ends the session");
        let mut told = io::Cursor::new(d.told);
        std::iter::from_fn(|| receive(&mut told).ok()).collect()
    }

    #[test]
    fn the_activity_is_set_once_and_pings_are_answered() {
        let told = run(&[(FRAME, r#"{"evt":"READY"}"#), (FRAME, r#"{"cmd":"SET_ACTIVITY","data":{"name":"VI-Single Player"}}"#), (PING, "x")]);
        assert_eq!(told.len(), 3);
        assert_eq!((told[0].0, told[1].0), (HANDSHAKE, FRAME));
        assert!(told[1].1.contains(r#""details":"Mode histoire""#));
        assert_eq!(told[2], (PONG, "x".to_owned()));
        assert_eq!(told[1].1.matches('{').count(), told[1].1.matches('}').count());
    }

    #[test]
    fn a_discord_that_keeps_the_applications_name_gets_ours_on_the_second_line() {
        let told = run(&[(FRAME, "{}"), (FRAME, r#"{"cmd":"SET_ACTIVITY","data":{"name":"VIMP"}}"#), (FRAME, r#"{"cmd":"SET_ACTIVITY","data":{"name":"VIMP"}}"#)]);
        assert_eq!(told.len(), 3);
        assert!(told[2].1.contains("VI-Single Player - Mode histoire"));
    }

    #[test]
    fn a_refused_hello_sets_nothing() {
        assert_eq!(run(&[(CLOSE, r#"{"code":4000}"#)]).len(), 1);
    }
}

//! One tracing setup for every binary.
//!
//! Filter with `VI_LOG` (falls back to `RUST_LOG`), e.g.
//! `VI_LOG=viengine_loader=trace,info`. A plain release build logs info
//! and above whatever the filter asks for; a build with the `diagnostics`
//! feature can log every level and by default logs the layer's own debug
//! lines too.
//!
//! # Levels
//!
//! - `error`: something failed and has consequences the layer cannot
//!   cover (the device is removed, a call with no fallback fails).
//! - `warn`: something went wrong or is not supported and the layer fell
//!   back in a way that may show (a feature refused, a file missing, a view
//!   left null). Once per kind, with a count if it repeats; never for an
//!   expected event.
//! - `info`, what a release build shows: what is running (build, console,
//!   title, device, the settings and switches in effect, the upscaler),
//!   milestones (the world is running, the title exited), and the periodic
//!   frame line with the presents' timing. A few dozen lines at the start,
//!   then a few lines each report.
//! - `debug`, what a diagnostics build shows: the periodic reports of
//!   counters, once-per-kind notes, the debugging switches' states, and
//!   events that come at most a few hundred times a run.
//! - `trace`: one line per object, call or frame beyond that; shown only
//!   when `VI_LOG` asks for it.
//!
//! # Form
//!
//! - A message starts with its subject and a colon (`copy queue: ...`,
//!   `pipelines: ...`): the thing it is about, in plain words, not the
//!   module, which the target already names.
//! - Then what happened, in plain words. A report says what it counts and
//!   over what (`per frame`, `since the last line`).
//! - Every number has a label and a unit (`sent 12.3 MB/frame`,
//!   `waited 0.4 ms`); identifiers are fields (`hash=...`).
//! - No history and no commentary: no "as before", run names, or why the
//!   code is as it is. That is for comments.
//! - A count that shows a wrong premise when it is not 0 says `expected 0`.
//! - A long report continues on lines indented two spaces; no line much
//!   past 200 characters.

use std::io::Write;

use tracing_subscriber::EnvFilter;
use tracing_subscriber::filter::LevelFilter;
use tracing_subscriber::layer::SubscriberExt;
use tracing_subscriber::util::SubscriberInitExt;

/// The most verbose level this build can log.
const CAP: LevelFilter = if cfg!(feature = "diagnostics") {
    LevelFilter::TRACE
} else {
    LevelFilter::INFO
};

/// The filter without `VI_LOG`: info, and in a diagnostics build the
/// debug lines of the layer's own crates (every target starting `vi_sp`).
const DEFAULT: &str = if cfg!(feature = "diagnostics") {
    "info,vi_sp=debug"
} else {
    "info"
};

/// The last log lines, kept for the debug panel (`VI_DEBUG_PANEL=1`): level (0 debug, 1 info,
/// 2 warn, 3 error), seconds since the start, text. Not kept when the panel is off.
static RING: std::sync::Mutex<std::collections::VecDeque<(u8, u64, String)>> = std::sync::Mutex::new(std::collections::VecDeque::new());
/// Lines added to [`RING`] so far.
static RING_TOTAL: std::sync::atomic::AtomicU64 = std::sync::atomic::AtomicU64::new(0);
const RING_KEEP: usize = 300;

/// The last `n` lines kept for the debug panel and how many were added so far.
pub fn recent(n: usize) -> (u64, Vec<(u8, u64, String)>) {
    let ring = RING.lock().unwrap_or_else(|e| e.into_inner());
    let skip = ring.len().saturating_sub(n);
    (RING_TOTAL.load(std::sync::atomic::Ordering::Relaxed), ring.iter().skip(skip).cloned().collect())
}

struct Ring;

struct RingLine(u8, Vec<u8>);

impl<'a> tracing_subscriber::fmt::MakeWriter<'a> for Ring {
    type Writer = RingLine;
    fn make_writer(&'a self) -> RingLine {
        RingLine(1, Vec::new())
    }
    fn make_writer_for(&'a self, meta: &tracing::Metadata<'_>) -> RingLine {
        let level = match *meta.level() {
            tracing::Level::ERROR => 3,
            tracing::Level::WARN => 2,
            tracing::Level::INFO => 1,
            _ => 0,
        };
        RingLine(level, Vec::new())
    }
}

impl Write for RingLine {
    fn write(&mut self, buf: &[u8]) -> std::io::Result<usize> {
        self.1.extend_from_slice(buf);
        Ok(buf.len())
    }
    fn flush(&mut self) -> std::io::Result<()> {
        Ok(())
    }
}

impl Drop for RingLine {
    fn drop(&mut self) {
        static START: std::sync::OnceLock<std::time::Instant> = std::sync::OnceLock::new();
        let seconds = START.get_or_init(std::time::Instant::now).elapsed().as_secs();
        let text = String::from_utf8_lossy(&self.1);
        let line: String = text.lines().next().unwrap_or("").trim().chars().take(400).collect();
        if line.is_empty() {
            return;
        }
        let mut ring = RING.lock().unwrap_or_else(|e| e.into_inner());
        ring.push_back((self.0, seconds, line));
        while ring.len() > RING_KEEP {
            ring.pop_front();
        }
        RING_TOTAL.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
    }
}

pub fn enabled() -> bool {
    !std::env::var("VI_LOG").is_ok_and(|v| v.trim().eq_ignore_ascii_case("off"))
}

pub fn init() {
    if !enabled() {
        return;
    }
    let filter = filter(
        std::env::var("VI_LOG").ok(),
        std::env::var("RUST_LOG").ok(),
    );
    // The launcher already points stderr at the session log. Opening the
    // same file in append mode would race the inherited handle's cursor.
    let redirected = std::env::var("VI_LOG_REDIRECTED").as_deref() == Ok("1");
    let file = if redirected { None } else { log_file() }.map(|f| {
        tracing_subscriber::fmt::layer()
            .with_target(true)
            .with_ansi(false)
            .with_writer(std::sync::Mutex::new(f))
    });
    let ring = std::env::var("VI_DEBUG_PANEL").is_ok_and(|v| v.trim() == "1").then(|| {
        tracing_subscriber::fmt::layer()
            .with_target(true)
            .with_ansi(false)
            .with_level(false)
            .without_time()
            .with_writer(Ring)
    });
    let _ = tracing_subscriber::registry()
        .with(CAP)
        .with(filter)
        .with(
            tracing_subscriber::fmt::layer()
                .with_target(true)
                .with_ansi(!redirected)
                .with_writer(std::io::stderr),
        )
        .with(file)
        .with(ring)
        .try_init();
    tracing::info!("log: started, pid {}", std::process::id());
}

/// `Content\logs\VIEngine.log` (`VIMP.log` in multiplayer), beside the launcher's logs, found from
/// the executable's own folder (`Content\App`). None when the executable is not in that layout.
/// A file over 8 MB starts again; otherwise a run appends under a line that marks its start.
fn log_file() -> Option<std::fs::File> {
    let exe = std::env::current_exe().ok()?;
    let content = exe.parent()?.parent()?;
    if !content.file_name()?.eq_ignore_ascii_case("Content") {
        return None;
    }
    let logs = content.join("logs");
    std::fs::create_dir_all(&logs).ok()?;
    let mp = std::env::var("VI_MODE").is_ok_and(|m| m.trim().eq_ignore_ascii_case("mp"));
    let path = logs.join(if mp { "VIMP.log" } else { "VIEngine.log" });
    let big = std::fs::metadata(&path).is_ok_and(|m| m.len() > 8 << 20);
    let mut options = std::fs::OpenOptions::new();
    options.create(true).write(true);
    if big {
        options.truncate(true);
    } else {
        options.append(true);
    }
    let mut file = options.open(path).ok()?;
    let args: Vec<String> = std::env::args().skip(1).take(8).collect();
    let _ = writeln!(
        file,
        "===== VIEngine start pid={} args={:?} VI_MODE={:?} VI_LOG={:?} RUST_LOG={:?} =====",
        std::process::id(),
        args,
        std::env::var("VI_MODE").ok(),
        std::env::var("VI_LOG").ok(),
        std::env::var("RUST_LOG").ok()
    );
    Some(file)
}

/// The filter `VI_LOG`'s value asks for, else `RUST_LOG`'s, else
/// [`DEFAULT`]. Whitespace goes, as cmd keeps it (`set VI_LOG=info && ...`
/// stores `"info "`, which the filter would read as a target named `info `)
/// and as a user writes it after commas or around `=`; an empty value, or
/// one with only commas and spaces, is as unset (the filter reads it as no
/// level at all, not even errors). A value that is set but does not parse
/// is reported on stderr (tracing is not installed yet) before [`DEFAULT`]
/// is used.
fn filter(vi_sp: Option<String>, rust: Option<String>) -> EnvFilter {
    filter_to(vi_sp, rust, &mut std::io::stderr())
}

/// [`filter`], with the warning for an unparseable value going to `warn`.
/// Write errors are ignored so a closed or detached stderr (a GUI launch
/// without a console) never turns a bad env value into a panic.
fn filter_to(vi_sp: Option<String>, rust: Option<String>, warn: &mut impl Write) -> EnvFilter {
    let Some((source, v)) = [("VI_LOG", vi_sp), ("RUST_LOG", rust)]
        .into_iter()
        .filter_map(|(source, value)| normalize_filter_value(&value?).map(|v| (source, v)))
        .next()
    else {
        return EnvFilter::new(DEFAULT);
    };
    let parsed = if v.split(',').any(is_invalid_bare_numeric_level) {
        Err("invalid bare numeric level".to_owned())
    } else {
        EnvFilter::try_new(&v).map_err(|error| error.to_string())
    };
    match parsed {
        Ok(filter) => filter,
        Err(error) => {
            let shown = truncated_filter_value(&v);
            let _ = writeln!(
                warn,
                "vi_sp: {source} value {shown:?} could not be parsed ({error}); \
                 using the default filter"
            );
            EnvFilter::new(DEFAULT)
        }
    }
}

/// Each comma-separated directive trimmed, empty ones dropped, rejoined with
/// `,`, or `None` when nothing remains. Trimming before `try_new` matters:
/// upstream splits on `,` and `Directive::parse` slices its input by offsets
/// from the trimmed string, so a leading space after a comma can slice
/// inside a multibyte character and panic. For a directive without `[`,
/// spaces around the first `=` go too; span/field directives upstream
/// already split naively on `,` and are not rescued here.
fn normalize_filter_value(value: &str) -> Option<String> {
    let chunks: Vec<String> = value
        .split(',')
        .map(|chunk| {
            let chunk = chunk.trim();
            if chunk.contains('[') {
                chunk.to_owned()
            } else if let Some(eq) = chunk.find('=') {
                let (target, level) = chunk.split_at(eq);
                format!("{}={}", target.trim_end(), level[1..].trim_start())
            } else {
                chunk.to_owned()
            }
        })
        .filter(|chunk| !chunk.is_empty())
        .collect();
    (!chunks.is_empty()).then(|| chunks.join(","))
}

/// A bare chunk of digits (optionally `-`-led) outside `0`..=`5`, the levels
/// `LevelFilter` parses. Upstream would read it as a dead target at `TRACE`
/// with no warning, unlike `vi_sp=6`, which fails to parse.
fn is_invalid_bare_numeric_level(chunk: &str) -> bool {
    let digits = chunk.strip_prefix('-').unwrap_or(chunk);
    if digits.is_empty() || !digits.bytes().all(|byte| byte.is_ascii_digit()) {
        return false;
    }
    if chunk.starts_with('-') {
        return true;
    }
    let digits = digits.trim_start_matches('0');
    match digits.as_bytes() {
        [] => false,
        [digit] => *digit > b'5',
        _ => true,
    }
}

fn truncated_filter_value(value: &str) -> String {
    const MAX_CHARS: usize = 200;
    if value.chars().count() <= MAX_CHARS {
        value.to_owned()
    } else {
        let truncated: String = value.chars().take(MAX_CHARS).collect();
        format!("{truncated}…")
    }
}

#[cfg(test)]
mod tests {
    use super::{DEFAULT, filter, filter_to};
    use std::io::Write;
    use tracing_subscriber::filter::LevelFilter;

    fn read(vi_sp: Option<&str>, rust: Option<&str>) -> String {
        filter(vi_sp.map(str::to_owned), rust.map(str::to_owned)).to_string()
    }

    #[test]
    fn an_empty_value_is_as_unset() {
        assert_eq!(read(Some(""), None), DEFAULT);
        assert_eq!(read(Some("  "), None), DEFAULT);
        assert_eq!(read(Some(""), Some("warn")), "warn");
        let off = filter(Some(String::new()), None).max_level_hint();
        assert_ne!(
            off,
            Some(LevelFilter::OFF),
            "an empty VI_LOG must not silence every line"
        );
    }

    #[test]
    fn the_spaces_cmd_keeps_are_not_part_of_the_filter() {
        assert_eq!(read(Some("info "), None), "info");
        assert_eq!(
            read(Some("viengine_loader=trace,info "), None),
            "viengine_loader=trace,info"
        );
        assert_eq!(read(None, Some(" debug\r")), "debug");
    }

    #[test]
    fn vi_sp_log_wins_over_rust_log() {
        assert_eq!(read(Some("warn"), Some("trace")), "warn");
        assert_eq!(read(None, Some("trace")), "trace");
        assert_eq!(read(None, None), DEFAULT);
    }

    fn read_warning(vi_sp: Option<&str>, rust: Option<&str>) -> (String, String) {
        let mut buf = Vec::new();
        let f = filter_to(vi_sp.map(str::to_owned), rust.map(str::to_owned), &mut buf);
        (f.to_string(), String::from_utf8(buf).expect("UTF-8 warning"))
    }

    #[test]
    fn an_unparseable_value_warns_and_falls_back_to_default() {
        let (filter, warning) = read_warning(Some("viengine_gpu=trac"), None);
        assert_eq!(filter, DEFAULT);
        assert!(warning.contains("\"viengine_gpu=trac\""));
        assert!(warning.contains("default filter"));
    }

    #[test]
    fn the_selected_value_is_the_one_reported() {
        // VI_LOG wins, so a good RUST_LOG does not rescue a bad VI_LOG.
        let (filter, warning) = read_warning(Some("viengine_gpu=trac"), Some("warn"));
        assert_eq!(filter, DEFAULT);
        assert!(warning.contains("viengine_gpu=trac"));
        // A bad RUST_LOG behind an unset VI_LOG is reported too.
        let (_, warning) = read_warning(Some(" "), Some("viengine_gpu=trac"));
        assert!(warning.contains("viengine_gpu=trac"));
    }

    #[test]
    fn unset_empty_and_valid_values_do_not_warn() {
        for (vi_sp, rust) in [
            (None, None),
            (Some(""), None),
            (Some("  "), Some("")),
            (Some("info "), None),
            (None, Some("warn")),
        ] {
            let (_, warning) = read_warning(vi_sp, rust);
            assert!(warning.is_empty(), "{vi_sp:?}/{rust:?} warned: {warning}");
        }
    }

    #[test]
    fn the_warning_survives_a_broken_stderr() {
        struct Broken;
        impl Write for Broken {
            fn write(&mut self, _: &[u8]) -> std::io::Result<usize> {
                Err(std::io::ErrorKind::BrokenPipe.into())
            }
            fn flush(&mut self) -> std::io::Result<()> {
                Ok(())
            }
        }
        // Must not panic when stderr is closed.
        let f = filter_to(Some("viengine_gpu=trac".into()), None, &mut Broken);
        assert_eq!(f.to_string(), DEFAULT);
    }

    #[test]
    fn spaces_after_commas_do_not_panic_or_discard_a_directive() {
        let (filter, warning) = read_warning(Some("info, vi_sp=debug"), None);
        assert!(warning.is_empty(), "valid value warned: {warning}");
        assert_eq!(filter, "vi_sp=debug,info");
        // A leading space before a multibyte character used to slice inside
        // it and panic in upstream parsing; it must simply parse now.
        let (filter, warning) = read_warning(Some("info, é=info"), None);
        assert!(warning.is_empty(), "valid value warned: {warning}");
        assert_eq!(filter, "é=info,info");
    }

    #[test]
    fn spaces_around_equals_are_not_part_of_the_filter() {
        for value in ["vi_sp =trace", "vi_sp= trace", "vi_sp = trace", "vi_sp=trace ,info"] {
            let (filter, warning) = read_warning(Some(value), None);
            assert!(warning.is_empty(), "{value:?} warned: {warning}");
            if value == "vi_sp=trace ,info" {
                assert_eq!(filter, "vi_sp=trace,info", "{value:?}");
            } else {
                assert_eq!(filter, "vi_sp=trace", "{value:?}");
            }
        }
        let (shown, warning) = read_warning(Some("info, debug"), None);
        assert!(warning.is_empty(), "valid value warned: {warning}");
        assert_eq!(shown, "debug");
        let level = filter(Some("info, debug".into()), None).max_level_hint();
        assert_eq!(level, Some(LevelFilter::DEBUG));
    }

    #[test]
    fn a_comma_only_value_is_as_unset() {
        for value in [",", ",,", " , "] {
            let (filter, warning) = read_warning(Some(value), None);
            assert_eq!(filter, DEFAULT, "{value:?}");
            assert!(warning.is_empty(), "{value:?} warned: {warning}");
        }
        assert_eq!(read(Some(","), Some("warn")), "warn");
        assert_eq!(read(Some("info,"), None), "info");
        let level = filter(Some(",".into()), None).max_level_hint();
        assert_ne!(
            level,
            Some(LevelFilter::OFF),
            "a comma-only VI_LOG must not silence every line"
        );
    }

    #[test]
    fn bare_numeric_levels_outside_0_to_5_warn_and_fall_back_to_default() {
        for value in ["6", "99", "-1", "info,6"] {
            let (filter, warning) = read_warning(Some(value), None);
            assert_eq!(filter, DEFAULT, "{value:?}");
            assert!(warning.contains("default filter"), "{value:?}: {warning}");
        }
        // Within 0..=5 the numbers are levels themselves: 5 is trace, 0 off.
        assert_eq!(read(Some("5"), None), "trace");
        assert_eq!(read(Some("0"), None), "off");
        let (_, warning) = read_warning(Some("5"), None);
        assert!(warning.is_empty(), "valid value warned: {warning}");
    }

    #[test]
    fn a_bare_typo_word_stays_a_dead_target_at_trace() {
        // Pinned: upstream reads a bare word it does not know as a target at
        // trace, silently. Only the level after `=` (or a bare number) warns.
        let (filter, warning) = read_warning(Some("trac"), None);
        assert!(warning.is_empty(), "pinned behaviour warned: {warning}");
        assert_eq!(filter, "trac=trace");
    }

    #[test]
    fn an_empty_level_stays_trace() {
        // Pinned: upstream reads `a=` as target `a` at trace.
        let (filter, warning) = read_warning(Some("a="), None);
        assert!(warning.is_empty(), "pinned behaviour warned: {warning}");
        assert_eq!(filter, "a=trace");
    }

    #[test]
    fn the_warning_names_the_variable_and_truncates_the_value() {
        let (_, warning) = read_warning(Some("viengine_gpu=trac"), None);
        assert!(warning.contains("VI_LOG"), "{warning}");
        assert!(warning.contains("error parsing"), "{warning}");
        let (_, warning) = read_warning(None, Some("viengine_gpu=trac"));
        assert!(warning.contains("RUST_LOG"), "{warning}");

        let long = format!("{}=trac", "x".repeat(300));
        let (_, warning) = read_warning(Some(&long), None);
        assert!(!warning.contains(&"x".repeat(201)), "value not truncated");
        assert!(warning.contains('…'), "{warning}");
    }
}

//! VI-SP: the benchmark (`VI_BENCHMARK=<seconds>`, started from the launcher's Settings).
//! It waits for real play: the loading screen gone, then the title drawing its world (many
//! draws a frame for a few seconds in a row), then records [`viengine_gpu::visp_bench`] for the
//! seconds asked, writes `<VI_BENCHMARK_NAME>.results` (the figures) and `.csv` (each frame's
//! time) into `VI_BENCHMARK_OUT`, and closes the game as its window's close button would.
//!
//! Part of VI-SP, a modified version of LarpCity (GPL-3.0-or-later).

use std::io::Write;
use std::path::PathBuf;
use std::time::{Duration, Instant};

use windows_sys::Win32::Foundation::{HWND, RECT};
use windows_sys::Win32::UI::WindowsAndMessaging as wm;

/// Draws a frame from which the title shows its world, not a menu or a loading screen.
const WORLD_DRAWS: u64 = 300;
/// For this long in a row.
const WORLD_FOR: Duration = Duration::from_secs(5);
/// Recorded anyway this long after the loading screen if the world was not seen.
const WORLD_WAIT_MAX: Duration = Duration::from_secs(180);

/// Starts the benchmark's thread if `VI_BENCHMARK` asks for one.
pub fn start(window: HWND) {
    let Some(seconds) = std::env::var("VI_BENCHMARK").ok().and_then(|v| v.trim().parse::<u64>().ok()).filter(|&s| s > 0) else {
        return;
    };
    let out = PathBuf::from(std::env::var("VI_BENCHMARK_OUT").unwrap_or_else(|_| "benchmark".into()));
    let name = std::env::var("VI_BENCHMARK_NAME").unwrap_or_else(|_| "benchmark".into());
    let window = window as usize;
    let _ = std::thread::Builder::new().name("vi-sp-benchmark".into()).spawn(move || run(seconds, out, name, window));
}

fn run(seconds: u64, out: PathBuf, name: String, window: usize) {
    tracing::info!(seconds, "VIEngine benchmark: waiting for the game's world");
    while !super::vi_loading::cover_gone() {
        std::thread::sleep(Duration::from_millis(500));
    }
    let gone = Instant::now();
    let mut world_since: Option<Instant> = None;
    loop {
        if viengine_gpu::visp_draws_per_frame() >= WORLD_DRAWS {
            let since = *world_since.get_or_insert_with(Instant::now);
            if since.elapsed() >= WORLD_FOR {
                break;
            }
        } else {
            world_since = None;
        }
        if gone.elapsed() >= WORLD_WAIT_MAX {
            tracing::info!("VIEngine benchmark: the world was not seen, recording anyway");
            break;
        }
        std::thread::sleep(Duration::from_millis(250));
    }
    tracing::info!("VIEngine benchmark: recording");
    viengine_gpu::visp_bench::start();
    let began = Instant::now();
    while began.elapsed() < Duration::from_secs(seconds) {
        std::thread::sleep(Duration::from_secs(1));
        viengine_gpu::visp_bench::sample();
    }
    let resolution = resolution(window);
    match viengine_gpu::visp_bench::finish() {
        Some(r) => {
            let _ = std::fs::create_dir_all(&out);
            let mut text = String::new();
            for (k, v) in r.lines.iter() {
                text.push_str(&format!("{k}={v}\n"));
            }
            if let Some((w, h)) = resolution {
                text.push_str(&format!("resolution={w}x{h}\n"));
            }
            if let Err(e) = std::fs::write(out.join(format!("{name}.results")), text) {
                tracing::warn!("VIEngine benchmark: results not written ({e})");
            }
            if let Ok(f) = std::fs::File::create(out.join(format!("{name}.csv"))) {
                let mut f = std::io::BufWriter::new(f);
                let _ = writeln!(f, "frame,ms");
                for (i, ms) in r.frame_ms.iter().enumerate() {
                    let _ = writeln!(f, "{},{ms:.3}", i + 1);
                }
            }
            tracing::info!("VIEngine benchmark: done");
        }
        None => tracing::warn!("VIEngine benchmark: too few frames to measure"),
    }
    // The game closes, as its window's close button would.
    // SAFETY: a message posted to the title's window; a destroyed one just fails.
    unsafe { wm::PostMessageW(window as HWND, wm::WM_SYSCOMMAND, wm::SC_CLOSE as usize, 0) };
}

/// The window's client size (the picture the game is shown at).
fn resolution(window: usize) -> Option<(i32, i32)> {
    let mut r = RECT { left: 0, top: 0, right: 0, bottom: 0 };
    // SAFETY: a structure of ours.
    (unsafe { wm::GetClientRect(window as HWND, &mut r) } != 0 && r.right > 0).then_some((r.right - r.left, r.bottom - r.top))
}

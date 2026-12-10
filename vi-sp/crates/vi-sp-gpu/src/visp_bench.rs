//! VI-SP: the benchmark's measurements. While [`start`]ed, every title frame that reaches the
//! host's present notes its time since the one before ([`frame`]); once a second [`sample`]
//! notes the card's busy share (the frame line's own meter), the card's memory in use (DXGI's
//! `QueryVideoMemoryInfo`), the PC's processor use (`GetSystemTimes`) and memory in use
//! (`GlobalMemoryStatusEx`). [`finish`] gives the figures, all measured, none made up.
//! Off (the default), a present reads one atomic here.
//!
//! Part of VI-SP, a modified version of LarpCity (GPL-3.0-or-later).

use std::sync::Mutex;
use std::sync::atomic::{AtomicBool, Ordering};
use std::time::Instant;

static ON: AtomicBool = AtomicBool::new(false);

#[derive(Default)]
struct Record {
    last: Option<Instant>,
    /// Each frame's time since the one before, in microseconds.
    frames: Vec<u32>,
    gpu: Vec<f32>,
    vram_mb: Vec<f32>,
    vram_total_mb: f32,
    cpu: Vec<f32>,
    ram_mb: Vec<f32>,
    ram_total_mb: f32,
    cpu_times: Option<(u64, u64)>,
}

static RECORD: Mutex<Option<Record>> = Mutex::new(None);

fn record() -> std::sync::MutexGuard<'static, Option<Record>> {
    RECORD.lock().unwrap_or_else(|e| e.into_inner())
}

/// One of the title's frames reached the host's present.
pub(crate) fn frame(now: Instant) {
    if !ON.load(Ordering::Relaxed) {
        return;
    }
    if let Some(r) = record().as_mut() {
        if let Some(before) = r.last.replace(now) {
            r.frames.push((now - before).as_micros().min(u128::from(u32::MAX)) as u32);
        }
    }
}

/// Starts a new record (frames and samples).
pub fn start() {
    *record() = Some(Record { cpu_times: cpu_times(), ..Record::default() });
    ON.store(true, Ordering::Relaxed);
}

/// Whether a record runs.
pub fn running() -> bool {
    ON.load(Ordering::Relaxed)
}

fn cpu_times() -> Option<(u64, u64)> {
    use windows_sys::Win32::Foundation::FILETIME;
    use windows_sys::Win32::System::Threading::GetSystemTimes;
    let (mut idle, mut kernel, mut user) = (FILETIME::default(), FILETIME::default(), FILETIME::default());
    // SAFETY: three structures of ours.
    if unsafe { GetSystemTimes(&mut idle, &mut kernel, &mut user) } == 0 {
        return None;
    }
    let v = |f: FILETIME| (u64::from(f.dwHighDateTime) << 32) | u64::from(f.dwLowDateTime);
    // Kernel time includes idle time.
    Some((v(idle), v(kernel) + v(user)))
}

/// One second's readings of the card and the PC (called about once a second).
pub fn sample() {
    use windows_sys::Win32::System::SystemInformation::{GlobalMemoryStatusEx, MEMORYSTATUSEX};
    let mut guard = record();
    let Some(r) = guard.as_mut() else { return };
    let busy = crate::overlay::perf::busy();
    if let Some(b) = busy.filter(|b| b.is_finite()) {
        r.gpu.push(b.clamp(0.0, 100.0));
    }
    if let Some(g) = crate::host::host().and_then(|h| h.video_memory_groups()) {
        r.vram_mb.push(g[0][1] as f32 / 1_048_576.0);
        r.vram_total_mb = r.vram_total_mb.max(g[0][0] as f32 / 1_048_576.0);
    }
    if let (Some((idle1, all1)), Some((idle0, all0))) = (cpu_times(), r.cpu_times) {
        let all = all1.saturating_sub(all0);
        if all > 0 {
            r.cpu.push(100.0 * (1.0 - idle1.saturating_sub(idle0) as f32 / all as f32));
        }
        r.cpu_times = Some((idle1, all1));
    }
    let mut m = MEMORYSTATUSEX { dwLength: size_of::<MEMORYSTATUSEX>() as u32, ..Default::default() };
    // SAFETY: a sized structure of ours.
    if unsafe { GlobalMemoryStatusEx(&mut m) } != 0 {
        r.ram_mb.push((m.ullTotalPhys - m.ullAvailPhys) as f32 / 1_048_576.0);
        r.ram_total_mb = m.ullTotalPhys as f32 / 1_048_576.0;
    }
}

/// The record's figures, as `key=value` lines, and its frame times (ms) for the CSV.
pub struct Results {
    pub lines: Vec<(String, String)>,
    pub frame_ms: Vec<f32>,
}

fn avg(v: &[f32]) -> Option<f32> {
    (!v.is_empty()).then(|| v.iter().sum::<f32>() / v.len() as f32)
}

fn peak(v: &[f32]) -> Option<f32> {
    v.iter().copied().reduce(f32::max)
}

/// Ends the record and gives its figures (none if fewer than 100 frames were seen).
pub fn finish() -> Option<Results> {
    ON.store(false, Ordering::Relaxed);
    let r = record().take()?;
    if r.frames.len() < 100 {
        return None;
    }
    let ms: Vec<f32> = r.frames.iter().map(|&us| us as f32 / 1000.0).collect();
    let total_s: f64 = ms.iter().map(|&m| f64::from(m)).sum::<f64>() / 1000.0;
    let mut sorted = ms.clone();
    sorted.sort_by(|a, b| b.total_cmp(a));
    // The mean of the slowest share of frames, as a rate (the F9 panel's way).
    let low = |share: usize| {
        let n = sorted.len().div_ceil(share).max(1);
        1000.0 / (sorted[..n].iter().sum::<f32>() / n as f32)
    };
    let p99 = sorted[(sorted.len() / 100).min(sorted.len() - 1)];
    let median = sorted[sorted.len() / 2];
    let stutters = ms.iter().filter(|&&m| m > (3.0 * median).max(50.0)).count();
    // Each whole second's rate, for the minimum and maximum.
    let mut per_second = Vec::new();
    let (mut acc, mut n) = (0.0f32, 0u32);
    for &m in &ms {
        acc += m;
        n += 1;
        if acc >= 1000.0 {
            per_second.push(n as f32 * 1000.0 / acc);
            acc = 0.0;
            n = 0;
        }
    }
    let f1 = |v: Option<f32>| v.map_or_else(|| "n/a".to_owned(), |v| format!("{v:.1}"));
    let f0 = |v: Option<f32>| v.map_or_else(|| "n/a".to_owned(), |v| format!("{v:.0}"));
    let avg_fps = ms.len() as f64 / total_s;
    let lines = vec![
        ("duration_s".into(), format!("{total_s:.0}")),
        ("frames".into(), ms.len().to_string()),
        ("avg_fps".into(), format!("{avg_fps:.1}")),
        ("min_fps".into(), f1(per_second.iter().copied().reduce(f32::min))),
        ("max_fps".into(), f1(peak(&per_second))),
        ("low1_fps".into(), format!("{:.1}", low(100))),
        ("low01_fps".into(), format!("{:.1}", low(1000))),
        ("avg_ms".into(), format!("{:.2}", 1000.0 * total_s / ms.len() as f64)),
        ("p99_ms".into(), format!("{p99:.2}")),
        ("max_ms".into(), format!("{:.2}", sorted[0])),
        ("stutters".into(), stutters.to_string()),
        ("gpu_avg".into(), f0(avg(&r.gpu))),
        ("gpu_peak".into(), f0(peak(&r.gpu))),
        ("vram_avg_mb".into(), f0(avg(&r.vram_mb))),
        ("vram_peak_mb".into(), f0(peak(&r.vram_mb))),
        ("vram_total_mb".into(), format!("{:.0}", r.vram_total_mb)),
        ("cpu_avg".into(), f0(avg(&r.cpu))),
        ("cpu_peak".into(), f0(peak(&r.cpu))),
        ("ram_avg_mb".into(), f0(avg(&r.ram_mb))),
        ("ram_peak_mb".into(), f0(peak(&r.ram_mb))),
        ("ram_total_mb".into(), format!("{:.0}", r.ram_total_mb)),
    ];
    Some(Results { lines, frame_ms: ms })
}

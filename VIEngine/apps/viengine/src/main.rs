//! `vi_sp`: the command-line front end.
//!
//! Every command reads the user's own files and writes only to stdout or to
//! the user's cache directory (outside the repository).

mod advisor;
mod agility;
mod census;
mod copyback;
mod fgtools;
mod header;
mod heap_events;
mod hooks;
mod host_name;
mod hud_virtual;
mod inspect;
mod mips;
mod mods;
#[cfg(multiplayer)]
pub mod multiplayer;
#[cfg(windows)]
mod nvprofile;
mod pieces;
mod recommend;
mod run;
mod shader;
mod startup_report;
mod subrender;
#[cfg(windows)]
mod tdr_cmd;
mod translate;
mod ziplogs;

use std::path::{Path, PathBuf};

use anyhow::Result;
use clap::{Parser, Subcommand, ValueEnum};

/// The process's allocator: mimalloc v3 (3.3.2, as the `mimalloc` crate
/// bundles it with its default features), whose per-thread heaps keep the
/// translation workers and the recording threads from queueing on the
/// system heap's locks. It replaces no `malloc`: only what goes through
/// Rust's global allocator comes from mimalloc (ours, and the blocks
/// `XMemAllocDefault` takes with `std::alloc::alloc`), while the title's
/// CRT `malloc`, `XMemVirtualAlloc`, the graphics runtime and the driver
/// keep the system's heaps and `VirtualAlloc`, and no block is freed by an
/// allocator other than its own. Its memory comes from `VirtualAlloc` with
/// no fixed address, only a hint from 2 TiB up that falls back to an
/// address the OS picks when that range is taken, so its blocks normally
/// lie above 2^40 as the system heap's do: the same exposure, not a
/// guarantee. Freed pages are scheduled for decommit once
/// `MIMALLOC_PURGE_DELAY` (1000 ms by default) has passed, and that expiry
/// is checked while the allocator runs or collects, so idle time alone
/// does not promise the memory back.
#[cfg(not(feature = "diagnostics"))]
#[global_allocator]
static HEAP: mimalloc::MiMalloc = mimalloc::MiMalloc;

/// In diagnostics builds every block of ours is counted on its way to
/// mimalloc (`viengine_gpu` `copystat`'s memory lines). Only this binary's own
/// `diagnostics` feature selects it: other binaries and the tests, and a
/// build that turns on just `VIEngine-gpu/diagnostics` (feature unification
/// included), leave their allocator uncounted and those counters at zero.
#[cfg(feature = "diagnostics")]
#[global_allocator]
static HEAP: viengine_gpu::Counting<mimalloc::MiMalloc> = viengine_gpu::Counting(mimalloc::MiMalloc);

#[derive(Parser)]
#[command(
    name = "VIEngine",
    version,
    about = "Run an Xbox Series title natively on Windows"
)]
struct Cli {
    /// Display language (e.g. en, de, fr, es, pl, pt-BR, ru, tr, zh-CN, zh-TW, auto).
    #[arg(long, global = true, value_name = "TAG")]
    lang: Option<String>,
    #[command(subcommand)]
    command: Command,
}

#[derive(Subcommand)]
enum Command {
    /// Summarise one PE image: headers, sections, imports, TLS, build id.
    Inspect {
        file: PathBuf,
        /// List every imported function.
        #[arg(long)]
        imports: bool,
        /// List every exported function.
        #[arg(long)]
        exports: bool,
    },
    /// Aggregate the imports of every PE image under the given paths and
    /// show which ones our runtime covers. Defaults to the game directory
    /// (`VI_GAME_DIR`).
    Census {
        paths: Vec<PathBuf>,
        /// Do not count host pass-through as covered.
        #[arg(long)]
        strict: bool,
        /// List every missing `dll!function`, most used first.
        #[arg(long)]
        missing: bool,
    },
    /// List the `dll!export` pairs an import library describes.
    LibExports {
        lib: PathBuf,
        /// List every export, not just per-DLL counts.
        #[arg(long)]
        list: bool,
    },
    /// Find shader containers in files or directories (also inside engine
    /// archives, if uncompressed) and report their layout.
    ShaderInfo {
        paths: Vec<PathBuf>,
        /// Print one line per container found.
        #[arg(long)]
        verbose: bool,
        /// Also list the decoded native instructions (implies --verbose).
        #[arg(long)]
        disasm: bool,
    },
    /// Run every shader found (containers, SGD5 files) through the
    /// translator and report what it cannot handle yet.
    Translate {
        paths: Vec<PathBuf>,
        /// Check emitted DXIL with dxil.dll's validator (`VI_DXIL`,
        /// else the newest Windows SDK's).
        #[arg(long)]
        validate: bool,
        /// Also create a host D3D12 pipeline for each emitted shader.
        #[arg(long)]
        pipelines: bool,
        /// Print one line per program and outcome.
        #[arg(long)]
        list: bool,
        /// Worker threads (default: every logical core).
        #[arg(long)]
        jobs: Option<std::num::NonZeroUsize>,
    },
    /// Prepare, map and bind a title executable; with --execute, run it.
    Run {
        exe: PathBuf,
        /// What unimplemented imports do when called.
        #[arg(long, value_enum, default_value_t = Unimplemented::Trap)]
        unimplemented: Unimplemented,
        /// Disable host pass-through (everything must be implemented by us).
        #[arg(long)]
        strict: bool,
        /// Actually start the title. Without it, stop after binding.
        #[arg(long)]
        execute: bool,
        /// The console model the title sees (device type, memory). Without
        /// it, the one chosen in the settings menu, else Series X.
        #[arg(long, value_enum)]
        console: Option<Console>,
        /// The title's budget for streamed memory (texture levels and
        /// geometry) in MB, in place of the one it sets for the console it
        /// sees: for a card with less memory than that console. Lower
        /// only; the title drops levels to fit.
        #[arg(long, value_name = "MB", value_parser = parse_budget_mb)]
        stream_budget: Option<u64>,
        /// The budget of the card's memory the layer goes by, in MB, in
        /// place of the system's where it is lower: for a card other
        /// programs share, or to run as a smaller card.
        #[arg(long, value_name = "MB", value_parser = parse_budget_mb)]
        card_budget: Option<u64>,
        /// Arguments for the title, after `--` (it reads the whole command
        /// line; a title that relaunches itself passes some).
        #[arg(last = true)]
        title_args: Vec<String>,
    },
    /// Show the paths the environment gives (`VI_GAME_DIR`,
    /// `VI_CACHE_DIR`, `VI_DATA_DIR`) and check them.
    Config,
    /// Show the settings that work best on this PC (card, memory, processor,
    /// display) beside what is set now, each with its reason. Changes nothing
    /// unless `--apply` is given.
    Recommend {
        /// The title's executable or folder (default: `VI_GAME_DIR`).
        exe: Option<PathBuf>,
        /// Write the recommended lines to `settings.ini` and the menu's file.
        #[arg(long)]
        apply: bool,
    },
    /// Bundle the latest logs and settings into a ZIP. Review it for personal information before sharing.
    ZipLogs,
    /// Report startup timings from the latest play.log without starting the game.
    StartupReport {
        /// Use a specific log instead of looking in the usual logs folders.
        #[arg(long, value_name = "FILE")]
        log: Option<PathBuf>,
    },
    /// Show or set Windows' GPU timeout (`TdrDelay`, `TdrDdiDelay`) so slow
    /// frames are not reset as a hung GPU. Setting needs Administrator and a
    /// restart of Windows.
    #[cfg(windows)]
    Tdr {
        /// Seconds the GPU may take before Windows resets it (5 to 60). Only
        /// raises: a value already at or above it is kept.
        #[arg(long, value_name = "SECONDS")]
        delay: Option<u32>,
        /// Delete both values, back to Windows' defaults.
        #[arg(long, conflicts_with = "delay")]
        reset: bool,
    },
    /// Inspect or configure NVIDIA's driver profile for vi_sp: shader heap
    /// (`0x001ABC0F`), isolated DXCache directory (`0x00199FFF`), and shader
    /// disk-cache size cap (`0x00AC8497`).
    #[cfg(windows)]
    NvProfile {
        /// Set the shader heap to 1024 or 2048 MiB (requires Administrator).
        #[arg(long, value_name = "MB")]
        mb: Option<u32>,
        /// Isolate NVIDIA's DXCache (`0x00199FFF`) into `<cache_dir>/nv-dxcache` (requires Administrator).
        #[arg(long, conflicts_with = "dxcache_dir")]
        isolate_dxcache: bool,
        /// Isolate NVIDIA's DXCache (`0x00199FFF`) into a specific local directory (requires Administrator).
        #[arg(long, value_name = "DIR", conflicts_with = "isolate_dxcache")]
        dxcache_dir: Option<PathBuf>,
        /// Set per-profile NVIDIA shader disk-cache cap (`0x00AC8497`): 4096..=1048576 MiB or `unlimited` (requires Administrator).
        #[arg(long, value_name = "MB|unlimited", value_parser = nvprofile::parse_dxcache_mb)]
        dxcache_mb: Option<u32>,
        /// Also apply settings to an existing non-LARP NVIDIA profile if an executable already belongs to one.
        #[arg(long)]
        allow_existing_profile: bool,
        /// Remove the "ViSp (shader heap)" profile (requires Administrator).
        #[arg(long, conflicts_with_all = ["mb", "isolate_dxcache", "dxcache_dir", "dxcache_mb", "allow_existing_profile", "exes"])]
        remove: bool,
        /// Extra executables to check by name or full path; write options install by basename.
        #[arg(long = "exe", value_name = "EXE")]
        exes: Vec<String>,
    },
}

#[derive(Clone, Copy, ValueEnum)]
enum Unimplemented {
    Trap,
    Zero,
}

#[derive(Clone, Copy, PartialEq, Eq, ValueEnum)]
enum Console {
    SeriesX,
    SeriesS,
}

const MAX_BUDGET_MB: u64 = 1_048_576;

fn parse_budget_mb(value: &str) -> Result<u64, String> {
    let mb = value
        .parse::<u64>()
        .map_err(|_| format!("budget must be a positive integer in MB (1..={MAX_BUDGET_MB})"))?;
    if (1..=MAX_BUDGET_MB).contains(&mb) {
        Ok(mb)
    } else {
        Err(format!(
            "budget must be a positive integer in MB (1..={MAX_BUDGET_MB})"
        ))
    }
}

/// VIEngine: the runner's switches are `VI_<NAME>`. Done first, before any thread.
///
/// - An old upstream spelling `LARP_<NAME>` (scripts, saved launch options) still works:
///   it is copied to `VI_<NAME>` when that is unset.
/// - Every `VI_<NAME>` is then copied to `LARP_<NAME>` (the `VI_` value wins). That
///   spelling is only internal: the shader translator (`crates/VIEngine-shader/src`, kept
///   byte for byte as upstream because it is the shader cache key) and the warm pipeline
///   manifest's fingerprint read it, so existing shader and pipeline caches stay valid.
fn vi_environment() {
    const OLD: &str = "LARP_";
    let vars: Vec<_> = std::env::vars_os().collect();
    for (key, value) in &vars {
        if let Some(name) = key.to_str().and_then(|k| k.strip_prefix(OLD)) {
            let vi = format!("VI_{name}");
            if std::env::var_os(&vi).is_none() {
                // SAFETY: at the start of `main`, before any other thread exists.
                unsafe { std::env::set_var(vi, value) };
            }
        }
    }
    let vars: Vec<_> = std::env::vars_os().collect();
    for (key, value) in &vars {
        if let Some(name) = key.to_str().and_then(|k| k.strip_prefix("VI_")) {
            // SAFETY: as above.
            unsafe { std::env::set_var(format!("{OLD}{name}"), value) };
        }
    }
}

/// VIEngine.exe opened on its own (from Explorer, no arguments): it is started by VI Launcher, which
/// gives it the game, the settings and the session. Says so instead of a console that closes at once.
#[cfg(windows)]
fn not_from_launcher() {
    use windows_sys::Win32::UI::WindowsAndMessaging::{MB_ICONERROR, MB_OK, MessageBoxW};
    let wide = |s: &str| {
        s.encode_utf16()
            .chain(std::iter::once(0))
            .collect::<Vec<u16>>()
    };
    let text =
        wide("VIEngine.exe cannot be started on its own.\n\nOpen VI Launcher and press Play.");
    let title = wide("VI-Engine");
    // SAFETY: both strings end with a NUL and outlive the call; no owner window.
    unsafe {
        MessageBoxW(
            std::ptr::null_mut(),
            text.as_ptr(),
            title.as_ptr(),
            MB_OK | MB_ICONERROR,
        )
    };
}
#[cfg(not(windows))]
fn not_from_launcher() {
    eprintln!("VIEngine cannot be started on its own: open VI Launcher and press Play.");
}

// Read back the effective startup policy, including when started outside the launcher.
#[cfg(all(multiplayer, windows))]
fn require_mp_policy() -> Result<()> {
    use windows_sys::Win32::System::Threading::{
        GetCurrentProcess, GetProcessMitigationPolicy, ProcessExtensionPointDisablePolicy, ProcessImageLoadPolicy,
    };
    // Windows SDK: DisableExtensionPoints, then NoRemoteImages | NoLowMandatoryLabelImages | PreferSystem32Images.
    for (policy, required) in [(ProcessExtensionPointDisablePolicy, 1u32), (ProcessImageLoadPolicy, 7u32)] {
        let mut flags = 0u32;
        // SAFETY: both policies return one DWORD. The current process pseudo-handle is always valid.
        let ok = unsafe {
            GetProcessMitigationPolicy(GetCurrentProcess(), policy, (&raw mut flags).cast(), size_of::<u32>())
        };
        if ok == 0 || flags & required != required {
            anyhow::bail!("VIMP requires Windows process protection. Start the game with the updated VI Launcher.");
        }
    }
    Ok(())
}

fn main() -> Result<()> {
    if std::env::args_os().len() <= 1 {
        not_from_launcher();
        return Ok(());
    }
    vi_environment();
    #[cfg(all(multiplayer, windows))]
    if mods::is_multiplayer() || std::env::var("VI_VIMP_PREPARE").is_ok_and(|v| v.trim() == "1") {
        require_mp_policy()?;
    }
    agility::choose();
    viengine_core::logging::init();
    viengine_tracy::thread_name("vi-sp-main");
    viengine_tracy::wait_for_profiler();
    let cli = Cli::parse();
    // VIMP: the launcher's language (VI_LANG) when none is given, so the menus of the game follow it.
    let launcher_lang = std::env::var("VI_MODE").is_ok_and(|m| m.trim().eq_ignore_ascii_case("mp")).then(|| std::env::var("VI_LANG").ok()).flatten();
    viengine_core::i18n::initialize(cli.lang.as_deref().or(launcher_lang.as_deref()));
    match cli.command {
        Command::Inspect {
            file,
            imports,
            exports,
        } => inspect::run(&file, imports, exports),
        Command::Census {
            paths,
            strict,
            missing,
        } => census::run(paths, strict, missing),
        Command::LibExports { lib, list } => inspect::lib_exports(&lib, list),
        Command::ShaderInfo {
            paths,
            verbose,
            disasm,
        } => shader::run(paths, verbose || disasm, disasm),
        Command::Translate {
            paths,
            validate,
            pipelines,
            list,
            jobs,
        } => {
            // `VI_VIEW_LIMIT=<null slot>`: translate as on a host whose view heap is capped
            // there, with the end of the title's slots that follows from it.
            if let Some(n) = view_limit_from_env(std::env::var("VI_VIEW_LIMIT").ok().as_deref()) {
                viengine_hle::translate_as_host(n);
            }
            translate::run(
                paths,
                validate,
                pipelines,
                list,
                jobs.map(std::num::NonZeroUsize::get),
            )
        }
        Command::Run {
            exe,
            unimplemented,
            strict,
            execute,
            console,
            stream_budget,
            card_budget,
            title_args,
        } => {
            // The log's first lines: which vi_sp this is and what it runs on.
            header::print(&run_options(
                unimplemented,
                strict,
                execute,
                console,
                stream_budget,
                card_budget,
                title_args.len(),
            ));
            // Save the real executable path, then apply the mod alias before
            // querying the driver. Loading `nvapi64.dll` can pull in a
            // `winmm.dll` proxy beside VIEngine.exe as its own dependency.
            // A proxy or mod reads the process' name once, in its
            // `DllMain`, so `VI_HOST_NAME` (see `host_name::apply`) has to
            // be in place by then, or a patch gated on that name stays off.
            #[cfg(windows)]
            let own = nvprofile::own_path();
            #[cfg(windows)]
            let own_exe = own
                .as_ref()
                .ok()
                .map(std::path::PathBuf::from)
                .or_else(|| std::env::current_exe().ok());
            #[cfg(not(windows))]
            let own_exe: Option<std::path::PathBuf> = None;
            let host = execute.then(host_name::apply);
            #[cfg(windows)]
            let read = nvprofile::startup_heap(own);
            #[cfg(not(windows))]
            let read: Option<(Option<u32>, bool)> = None;
            viengine_hle::settings::shader_heap_is(read.map(|(mb, _)| mb));
            // The start options chosen in the settings menu, where the
            // environment and the command line leave them.
            let (stream_budget, card_budget) = run::menu_choices(&exe, stream_budget, card_budget);
            if let Some(host) = host {
                advisor::check(
                    read.and_then(|(mb, same_profile)| same_profile.then_some(mb)),
                    own_exe.as_deref(),
                );
                mods::load_all(host);
            }
            run::run(
                &exe,
                unimplemented,
                strict,
                execute,
                console,
                stream_budget,
                card_budget,
                &title_args,
            )
        }
        Command::Recommend { exe, apply } => {
            #[cfg(windows)]
            // The effective profile of this VIEngine.exe by its full path, as at start (#4313).
            let heap = nvprofile::startup_heap(nvprofile::own_path()).map(|(mb, _)| mb);
            #[cfg(not(windows))]
            let heap = None;
            recommend::run(exe.as_deref(), apply, heap)
        }
        Command::Config => show_config(),
        Command::ZipLogs => ziplogs::run(),
        Command::StartupReport { log } => startup_report::run(log),
        #[cfg(windows)]
        Command::Tdr { delay, reset } => tdr_cmd::command(delay, reset),
        #[cfg(windows)]
        Command::NvProfile {
            mb,
            isolate_dxcache,
            dxcache_dir,
            dxcache_mb,
            allow_existing_profile,
            remove,
            exes,
        } => {
            if remove {
                nvprofile::remove()
            } else if mb.is_some()
                || isolate_dxcache
                || dxcache_dir.is_some()
                || dxcache_mb.is_some()
                || allow_existing_profile
            {
                let dxcache_dir = if isolate_dxcache {
                    Some(nvprofile::prepare_dxcache_dir(
                        &nvprofile::default_dxcache_dir()?,
                    )?)
                } else if let Some(dir) = dxcache_dir {
                    Some(nvprofile::prepare_dxcache_dir(&dir)?)
                } else {
                    None
                };
                let opts = nvprofile::InstallOptions {
                    heap_mb: mb,
                    dxcache_dir,
                    dxcache_mb,
                    allow_existing_profile,
                };
                let names = nvprofile::exe_names(Some(&nvprofile::own_name()), &exes);
                nvprofile::install(&opts, &names)
            } else {
                nvprofile::status(&exes)
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::{Cli, describe_game_dir, parse_budget_mb, title_profile_paths};
    use clap::Parser;

    #[test]
    fn budget_parser_accepts_positive_values_without_shift_overflow() {
        assert_eq!(parse_budget_mb("1").unwrap(), 1);
        assert_eq!(parse_budget_mb("1048576").unwrap(), 1_048_576);
        assert!(parse_budget_mb("0").is_err());
        assert!(parse_budget_mb("1048577").is_err());
        assert!(parse_budget_mb("18446744073709551615").is_err());
    }

    #[test]
    fn run_budgets_reject_zero_and_values_above_one_tib() {
        for option in ["--stream-budget", "--card-budget"] {
            for value in ["0", "1048577"] {
                let parsed = Cli::try_parse_from(["VIEngine", "run", "game.exe", option, value]);
                assert!(parsed.is_err(), "{option} {value} should be rejected");
            }
        }
        assert!(
            Cli::try_parse_from([
                "VIEngine",
                "run",
                "game.exe",
                "--stream-budget",
                "1048576",
                "--card-budget",
                "1"
            ])
            .is_ok()
        );
    }

    #[cfg(windows)]
    #[test]
    fn nv_profile_remove_rejects_install_and_executable_arguments() {
        for extra in [
            vec!["--mb", "1024"],
            vec!["--isolate-dxcache"],
            vec!["--dxcache-dir", r"C:\cache\nv"],
            vec!["--dxcache-mb", "unlimited"],
            vec!["--allow-existing-profile"],
            vec!["--exe", "other.exe"],
        ] {
            let mut argv = vec!["larp", "nv-profile", "--remove"];
            argv.extend(extra);
            let parsed = Cli::try_parse_from(argv);
            assert_eq!(
                parsed.err().unwrap().kind(),
                clap::error::ErrorKind::ArgumentConflict
            );
        }
        assert!(Cli::try_parse_from(["VIEngine", "nv-profile", "--remove"]).is_ok());
        assert!(
            Cli::try_parse_from(["VIEngine", "nv-profile", "--mb", "1024", "--exe", "other.exe"])
                .is_ok()
        );
    }

    #[cfg(windows)]
    #[test]
    fn nv_profile_dxcache_flags_validate_combinations_and_caps() {
        let conflict = Cli::try_parse_from([
            "larp",
            "nv-profile",
            "--isolate-dxcache",
            "--dxcache-dir",
            r"C:\cache\nv",
        ]);
        assert_eq!(
            conflict.err().unwrap().kind(),
            clap::error::ErrorKind::ArgumentConflict
        );

        for bad_cap in ["0", "1024", "4095", "1048577"] {
            let parsed = Cli::try_parse_from(["larp", "nv-profile", "--dxcache-mb", bad_cap]);
            assert_eq!(
                parsed.err().unwrap().kind(),
                clap::error::ErrorKind::ValueValidation,
                "cap {bad_cap} should be rejected"
            );
        }

        for ok_argv in [
            vec!["larp", "nv-profile", "--isolate-dxcache"],
            vec!["larp", "nv-profile", "--dxcache-dir", r"C:\cache\nv"],
            vec!["larp", "nv-profile", "--dxcache-mb", "unlimited"],
            vec!["larp", "nv-profile", "--dxcache-mb", "16384"],
            vec![
                "larp",
                "nv-profile",
                "--mb",
                "2048",
                "--isolate-dxcache",
                "--dxcache-mb",
                "unlimited",
            ],
            vec![
                "larp",
                "nv-profile",
                "--isolate-dxcache",
                "--allow-existing-profile",
            ],
            vec![
                "larp",
                "nv-profile",
                "--mb",
                "2048",
                "--allow-existing-profile",
            ],
        ] {
            assert!(Cli::try_parse_from(ok_argv.clone()).is_ok(), "{ok_argv:?}");
        }
    }

    #[cfg(windows)]
    #[test]
    fn nv_profile_allow_existing_profile_flag_defaults_false_and_parses_opt_in() {
        let default_cli = Cli::try_parse_from(["larp", "nv-profile", "--isolate-dxcache"]).unwrap();
        match default_cli.command {
            super::Command::NvProfile {
                isolate_dxcache,
                allow_existing_profile,
                ..
            } => {
                assert!(isolate_dxcache);
                assert!(!allow_existing_profile);
            }
            _ => panic!("expected NvProfile command"),
        }

        let opted_in = Cli::try_parse_from([
            "larp",
            "nv-profile",
            "--mb",
            "2048",
            "--isolate-dxcache",
            "--allow-existing-profile",
        ])
        .unwrap();
        match opted_in.command {
            super::Command::NvProfile {
                mb,
                isolate_dxcache,
                allow_existing_profile,
                ..
            } => {
                assert_eq!(mb, Some(2048));
                assert!(isolate_dxcache);
                assert!(allow_existing_profile);
            }
            _ => panic!("expected NvProfile command"),
        }

        let conflict =
            Cli::try_parse_from(["larp", "nv-profile", "--remove", "--allow-existing-profile"]);
        assert_eq!(
            conflict.err().unwrap().kind(),
            clap::error::ErrorKind::ArgumentConflict
        );
    }

    #[test]
    fn config_distinguishes_a_game_file_from_its_directory() {
        let dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR"));
        assert_eq!(describe_game_dir(Some(dir)), dir.display().to_string());
        assert!(describe_game_dir(Some(&dir.join("Cargo.toml"))).contains("expected a directory"));
    }

    #[test]
    fn config_resolves_title_specific_save_and_storage_paths() {
        let data_dir = std::path::PathBuf::from("data");
        let manifest = "<Game><TitleId>7952987A</TitleId></Game>";
        let (title_id, profile, saves, storage) =
            title_profile_paths(&data_dir, manifest).expect("manifest has a title id");
        assert_eq!(title_id, 0x7952_987A);
        assert_eq!(profile, data_dir.join("7952987A"));
        assert_eq!(saves, profile.join("saves"));
        assert_eq!(storage, profile.join("storage"));
    }

    #[test]
    fn config_does_not_guess_save_paths_without_a_title_id() {
        assert!(title_profile_paths(std::path::Path::new("data"), "<Game/>").is_none());
    }
}

/// `vi_sp run`'s options in words, for the log's `launch` line: the ones
/// given, without the title's path or its arguments' text.
fn run_options(
    unimplemented: Unimplemented,
    strict: bool,
    execute: bool,
    console: Option<Console>,
    stream_budget: Option<u64>,
    card_budget: Option<u64>,
    title_args: usize,
) -> String {
    let mut options = Vec::new();
    match console {
        Some(Console::SeriesX) => options.push("--console series-x".to_owned()),
        Some(Console::SeriesS) => options.push("--console series-s".to_owned()),
        None => options.push("no --console (the settings menu's choice, else Series X)".to_owned()),
    }
    if execute {
        options.push("--execute".to_owned());
    }
    if strict {
        options.push("--strict".to_owned());
    }
    if matches!(unimplemented, Unimplemented::Zero) {
        options.push("--unimplemented zero".to_owned());
    }
    if let Some(mb) = stream_budget {
        options.push(format!("--stream-budget {mb}"));
    }
    if let Some(mb) = card_budget {
        options.push(format!("--card-budget {mb}"));
    }
    if title_args > 0 {
        options.push(format!("{title_args} arguments for the title"));
    }
    options.join(" ")
}

#[cfg(test)]
#[test]
fn run_options_are_said_without_the_titles_path() {
    assert_eq!(
        run_options(
            Unimplemented::Trap,
            false,
            true,
            Some(Console::SeriesS),
            None,
            Some(6144),
            0
        ),
        "--console series-s --execute --card-budget 6144"
    );
    assert_eq!(
        run_options(Unimplemented::Zero, true, false, None, Some(2500), None, 2),
        "no --console (the settings menu's choice, else Series X) --strict --unimplemented zero --stream-budget 2500 2 arguments for the title"
    );
}

fn describe_game_dir(path: Option<&std::path::Path>) -> String {
    match path {
        Some(p) if p.is_dir() => p.display().to_string(),
        Some(p) if p.is_file() => format!("{}  (expected a directory, got a file)", p.display()),
        Some(p) => format!("{}  (does not exist)", p.display()),
        None => "(not set)".to_owned(),
    }
}

fn title_profile_paths(
    data_dir: &Path,
    manifest: &str,
) -> Option<(u32, PathBuf, PathBuf, PathBuf)> {
    let title_id = viengine_hle::runtime::Title::from_manifest(manifest).id;
    (title_id != 0).then(|| {
        let profile = data_dir.join(format!("{title_id:08X}"));
        (
            title_id,
            profile.clone(),
            profile.join("saves"),
            profile.join("storage"),
        )
    })
}

fn show_config() -> Result<()> {
    let cfg = viengine_core::Config::load()?;
    let game = describe_game_dir(cfg.game_dir.as_deref());
    let tag = viengine_core::i18n::language();
    let lang_name = viengine_core::i18n::language_name(tag).unwrap_or(tag);
    println!("language    : {tag} ({lang_name})");
    println!("game_dir    : {game}");
    println!("cache_dir   : {}", cfg.cache_dir.display());
    println!("data_dir    : {}", cfg.data_dir.display());
    let title_paths = cfg
        .game_dir
        .as_deref()
        .and_then(|dir| std::fs::read_to_string(dir.join("MicrosoftGame.config")).ok())
        .and_then(|manifest| title_profile_paths(&cfg.data_dir, &manifest));
    if let Some((title_id, profile, saves, storage)) = title_paths {
        println!("title_id    : {title_id:08X}");
        println!("profile_dir : {}", profile.display());
        println!("saves_dir   : {}", saves.display());
        println!("storage_dir : {}", storage.display());
    } else {
        println!(
            "save_paths  : (unresolved; VI_GAME_DIR must contain MicrosoftGame.config with Game/TitleId)"
        );
    }
    // The pipeline folder as `vi_sp run` picks it (`run::pipelines_dir`),
    // shown without making it. Its settings file is the title's, named by
    // the game folder's manifest.
    let settings = cfg.game_dir.as_deref().and_then(|game| {
        let manifest = std::fs::read_to_string(game.join("MicrosoftGame.config")).ok()?;
        let title = viengine_hle::runtime::Title::from_manifest(&manifest);
        Some(
            cfg.data_dir
                .join(format!("{:08X}", title.id))
                .join("settings.ini"),
        )
    });
    let setting = settings
        .as_deref()
        .and_then(|s| viengine_hle::settings::layer_value(s, "pipeline_cache_dir"));
    let env = std::env::var_os("VI_PIPELINE_CACHE_DIR");
    let (pipelines, from) = pipelines_shown(
        &cfg.cache_dir,
        env.as_deref(),
        setting.as_deref(),
        settings.as_deref(),
    );
    println!("pipelines   : {}  ({from})", pipelines.display());
    for p in cfg
        .game_dir
        .iter()
        .chain([&cfg.cache_dir, &cfg.data_dir, &pipelines])
    {
        if let Err(e) = viengine_core::ensure_outside_repo(p) {
            println!("POLICY VIOLATION: {e}");
        }
    }
    Ok(())
}

/// The pipeline folder `vi_sp run` uses and what chose it
/// (`viengine_core::config::pipelines_override`: the environment's, then the
/// title's settings file `settings`, else the cache's `pipelines`). A
/// folder `vi_sp run` cannot make or finds inside the source tree is said
/// there, and the cache's is used.
fn pipelines_shown(
    cache_dir: &std::path::Path,
    env: Option<&std::ffi::OsStr>,
    setting: Option<&str>,
    settings: Option<&std::path::Path>,
) -> (std::path::PathBuf, String) {
    use viengine_core::config::{PipelinesFrom, pipelines_override};
    match pipelines_override(env, setting) {
        Some((dir, PipelinesFrom::Env)) => (dir, "from VI_PIPELINE_CACHE_DIR".to_owned()),
        Some((dir, PipelinesFrom::Settings)) => (
            dir,
            format!(
                "from pipeline_cache_dir in {}",
                settings.map_or("settings.ini".into(), |s| s.display().to_string())
            ),
        ),
        None => (
            cache_dir.join("pipelines"),
            "the cache's pipelines folder, the default".to_owned(),
        ),
    }
}

#[cfg(test)]
#[test]
fn config_shows_the_pipeline_folder_run_uses() {
    use std::ffi::OsStr;
    use std::path::Path;
    let cache = Path::new(r"D:\cache");
    let ini = Path::new(r"D:\data\7952987A\settings.ini");
    let (dir, from) = pipelines_shown(cache, Some(OsStr::new(r"E:\pc")), Some(r"F:\pc"), Some(ini));
    assert_eq!(
        (dir.as_path(), from.as_str()),
        (Path::new(r"E:\pc"), "from VI_PIPELINE_CACHE_DIR")
    );
    let (dir, from) = pipelines_shown(cache, Some(OsStr::new("")), Some(r"F:\pc"), Some(ini));
    assert_eq!(dir, Path::new(r"F:\pc"));
    assert_eq!(
        from,
        r"from pipeline_cache_dir in D:\data\7952987A\settings.ini"
    );
    let (dir, from) = pipelines_shown(cache, None, None, Some(ini));
    assert_eq!(
        (dir, from.as_str()),
        (
            cache.join("pipelines"),
            "the cache's pipelines folder, the default"
        )
    );
}

#[cfg(test)]
#[test]
fn translate_requires_a_positive_worker_count() {
    let zero = Cli::try_parse_from(["VIEngine", "translate", "--jobs", "0"]);
    assert_eq!(
        zero.err().unwrap().kind(),
        clap::error::ErrorKind::ValueValidation
    );
    assert!(Cli::try_parse_from(["VIEngine", "translate", "--jobs", "1"]).is_ok());
    assert!(Cli::try_parse_from(["VIEngine", "translate"]).is_ok());
}

/// Paths given on the command line, or the game directory (`VI_GAME_DIR`).
pub(crate) fn default_paths(paths: Vec<PathBuf>) -> Result<Vec<PathBuf>> {
    use anyhow::Context;

    let paths = if paths.is_empty() {
        vec![
            viengine_core::Config::load()?
                .game_dir
                .context("no paths given and VI_GAME_DIR is not set")?,
        ]
    } else {
        paths
    };
    for root in &paths {
        std::fs::metadata(root).with_context(|| format!("opening scan root {}", root.display()))?;
    }
    Ok(paths)
}

#[cfg(test)]
#[test]
fn scans_report_a_missing_root_even_when_another_exists() {
    let file = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("Cargo.toml");
    let missing = file.join("missing");
    assert!(default_paths(vec![file.clone()]).is_ok());
    let err = default_paths(vec![file, missing.clone()]).unwrap_err();
    assert!(err.to_string().contains(&*missing.to_string_lossy()));
}

/// Parses the diagnostic null-slot override. Trim shell-added whitespace, as other VISP switches do.
fn view_limit_from_env(value: Option<&str>) -> Option<u32> {
    value.and_then(|value| value.trim().parse().ok())
}

#[cfg(test)]
mod view_limit_tests {
    use super::view_limit_from_env;

    #[test]
    fn view_limit_accepts_shell_whitespace() {
        assert_eq!(view_limit_from_env(Some(" 1024 ")), Some(1024));
        assert_eq!(view_limit_from_env(Some("1024 ")), Some(1024));
        assert_eq!(view_limit_from_env(Some("\t1024\n")), Some(1024));
    }

    #[test]
    fn view_limit_ignores_missing_or_invalid_values() {
        for value in [None, Some(""), Some("   "), Some("abc"), Some("4294967296")] {
            assert_eq!(view_limit_from_env(value), None, "{value:?}");
        }
    }
}

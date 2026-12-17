//! Warm extra archive shaders separately from the fixed-function PSO catalogue.
use std::collections::HashSet;
use std::path::Path;
use viengine_shader::HwStage;

// Progress and persistence are separate: successful translation does not imply a saved cache.
static PERSISTED: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);

pub(crate) fn persisted() -> bool {
    PERSISTED.load(std::sync::atomic::Ordering::Acquire)
}

static EXTRA: std::sync::Mutex<Option<(u64, u64)>> = std::sync::Mutex::new(None);

pub(crate) fn combined(pipelines: (u64, u64), listing: bool) -> (u64, u64) {
    match *EXTRA.lock().unwrap_or_else(|e| e.into_inner()) {
        Some(jobs) => add_jobs(pipelines, jobs),
        // Do not display a partial denominator and then move the percentage backwards.
        None if listing => (0, 0),
        None => pipelines,
    }
}

fn add_jobs((made, total): (u64, u64), (ready, extra): (u64, u64)) -> (u64, u64) {
    if total == 0 {
        return (made, total);
    }
    (made.saturating_add(ready), total.saturating_add(extra))
}

fn publish(ready: usize, total: usize) {
    *EXTRA.lock().unwrap_or_else(|e| e.into_inner()) = Some((ready as u64, total as u64));
}

fn stamp(path: &Path) -> Option<String> {
    let meta = path.metadata().ok()?;
    let time = meta
        .modified()
        .ok()?
        .duration_since(std::time::UNIX_EPOCH)
        .ok()?;
    let mut key = blake3::Hasher::new();
    key.update(super::build());
    key.update(include_bytes!("../pipeline/world.offsets"));
    key.update(include_bytes!("archive.rs"));
    for src in viengine_shader::scoped_sources() {
        key.update(src.as_bytes());
    }
    key.update(path.as_os_str().as_encoded_bytes());
    key.update(&meta.len().to_le_bytes());
    key.update(&time.as_nanos().to_le_bytes());
    Some(key.finalize().to_hex().to_string())
}

#[derive(Default)]
struct Report {
    ready: usize,
    geometry: usize,
    failed: usize,
    files: Vec<String>,
}

fn prepare(bytes: &[u8], files: &mut Vec<String>) -> Result<HwStage, String> {
    super::translation(
        bytes,
        "shader.dxil",
        |path, size| {
            if let Some(dir) = path.parent().and_then(Path::file_name)
                && let Some(file) = path.file_name()
            {
                files.push(format!(
                    "{}{} {size}\n",
                    dir.to_string_lossy(),
                    file.to_string_lossy()
                ));
            }
        },
        |c| viengine_shader::emit::translate(c).map_err(|e| e.to_string()),
    )
    .map(|shader| shader.stage)
}

// A completed pass is reusable only while its decoded cache entries still exist.
// Hash the list to reject torn writes. Only cache keys can form paths here.
fn verified_count(root: &Path, key: &str, saved: &str) -> Option<usize> {
    let (header, list) = saved.split_once('\n')?;
    let (stamp, digest) = header.split_once(' ')?;
    if stamp != key || digest != blake3::hash(list.as_bytes()).to_hex().as_str() {
        return None;
    }
    let mut seen = HashSet::new();
    for line in list.lines() {
        let (id, len) = line.split_once(' ')?;
        if id.len() != 64 || !id.bytes().all(|b| b.is_ascii_hexdigit()) || !seen.insert(id) {
            return None;
        }
        let size = len.parse::<u64>().ok()?;
        let meta = root.join(&id[..2]).join(&id[2..]).metadata().ok()?;
        if !meta.is_file() || size == 0 || meta.len() != size {
            return None;
        }
    }
    (!seen.is_empty()).then_some(seen.len())
}

pub(crate) struct Input {
    pub(crate) data: Vec<u8>,
    pub(crate) indexed_hashes: std::collections::HashMap<usize, blake3::Hash>,
}

fn scan(data: &[u8], hashes: &std::collections::HashMap<usize, blake3::Hash>) -> Report {
    let indexed: HashSet<_> = include_bytes!("../pipeline/world.offsets")
        .chunks_exact(4)
        .map(|b| u32::from_le_bytes(b.try_into().unwrap()) as usize)
        .collect();
    let mut seen = HashSet::new();
    let mut report = Report::default();
    // A container can occur at both indexed and unindexed offsets.
    for record in viengine_game::sgd5::records(data).filter(|r| indexed.contains(&r.offset)) {
        if let Some(&digest) = hashes.get(&record.offset) {
            seen.insert(digest);
        } else if let Some(bytes) = record.unpack() {
            seen.insert(blake3::hash(&bytes));
        }
    }
    // Identify unique jobs before publishing the denominator. Bound scratch
    // memory on smaller PCs and unpack overflow records again on demand.
    let mut pending = Vec::new();
    let mut budget = 32 * 1024 * 1024usize;
    for record in viengine_game::sgd5::records(data) {
        if indexed.contains(&record.offset) {
            continue;
        }
        let Some(bytes) = record.unpack() else {
            report.failed += 1;
            continue;
        };
        if !seen.insert(blake3::hash(&bytes)) {
            continue;
        }
        let cached = budget.checked_sub(bytes.capacity()).map(|left| {
            budget = left;
            bytes
        });
        pending.push((record, cached));
    }
    let total = pending.len() + report.failed;
    publish(0, total);
    for (record, cached) in pending {
        let Some(bytes) = cached.or_else(|| record.unpack()) else {
            report.failed += 1;
            continue;
        };
        match prepare(&bytes, &mut report.files) {
            Ok(HwStage::Gs) => report.geometry += 1,
            Ok(_) => report.ready += 1,
            Err(error) => {
                report.failed += 1;
                if report.failed <= 8 {
                    tracing::warn!(offset = record.offset, %error, "extra archive shader");
                }
            }
        }
        publish(report.ready + report.geometry, total);
    }
    report
}

pub(crate) struct Plan {
    path: std::path::PathBuf,
    marker: std::path::PathBuf,
    key: String,
}

pub(crate) fn plan() -> Option<Plan> {
    let root = super::CACHE_DIR.get()?;
    let marker = root.join("extra-shaders-v2.txt");
    let path = std::path::PathBuf::from(std::env::var_os("VI_SHADER_ARCHIVE")?);
    crate::descriptor::host::probe_view_limit();
    let key = stamp(&path)?;
    if let Ok(meta) = marker.metadata()
        && meta.len() <= 8 * 1024 * 1024
        && let Ok(saved) = std::fs::read_to_string(&marker)
        && let Some(count) = verified_count(root, &key, &saved)
    {
        publish(count, count);
        PERSISTED.store(true, std::sync::atomic::Ordering::Release);
        return None;
    }
    Some(Plan { path, marker, key })
}

pub(crate) fn warm(plan: Plan, archive: Option<Input>) {
    let Plan { path, marker, key } = plan;
    let Some(input) = archive.or_else(|| {
        Some(Input {
            data: std::fs::read(path).ok()?,
            indexed_hashes: Default::default(),
        })
    }) else {
        return;
    };
    let report = scan(&input.data, &input.indexed_hashes);
    tracing::info!(
        ready = report.ready,
        geometry_dxil = report.geometry,
        failed = report.failed,
        "extra archive shaders (not pipeline states)"
    );
    let ready = report.ready + report.geometry;
    if report.failed == 0 && ready > 0 && report.files.len() == ready {
        let list = report.files.concat();
        let digest = blake3::hash(list.as_bytes());
        if let Err(error) = std::fs::write(marker, format!("{key} {digest}\n{list}")) {
            tracing::warn!(%error, "extra shader index not saved");
        } else {
            PERSISTED.store(true, std::sync::atomic::Ordering::Release);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn one_counter_for_pipeline_and_shader_jobs() {
        assert_eq!(add_jobs((0, 0), (5, 5)), (0, 0));
        assert_eq!(add_jobs((1, 94_999), (5, 6_791)), (6, 101_790));
        assert_eq!(
            add_jobs((94_999, 94_999), (6_791, 6_791)),
            (101_790, 101_790)
        );
    }

    #[test]
    fn incomplete_cache_cannot_claim_finished_shaders() {
        let root = std::env::temp_dir().join(format!(
            "vi-extra-{}-{:?}",
            std::process::id(),
            std::thread::current().id()
        ));
        let dir = root.join("aa");
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join("a".repeat(62));
        let list = format!("{} 4\n", "a".repeat(64));
        let saved = format!("key {}\n{list}", blake3::hash(list.as_bytes()));
        std::fs::write(&path, b"VSH1").unwrap();
        assert_eq!(verified_count(&root, "key", &saved), Some(1));
        assert_eq!(verified_count(&root, "old", &saved), None);
        assert_eq!(verified_count(&root, "key", saved.trim_end()), None);
        std::fs::write(&path, b"V").unwrap();
        assert_eq!(verified_count(&root, "key", &saved), None);
        std::fs::remove_file(path).unwrap();
        assert_eq!(verified_count(&root, "key", &saved), None);
        std::fs::remove_dir(dir).unwrap();
        std::fs::remove_dir(root).unwrap();
    }

    #[test]
    fn invalid_containers_are_not_warm() {
        assert!(prepare(b"DXBC", &mut Vec::new()).is_err());
        assert_eq!(scan(&[], &Default::default()).ready, 0);
    }
    #[test]
    #[ignore = "requires the local VI_SHADER_ARCHIVE"]
    fn extra_shader_coverage() {
        let data = std::fs::read(std::env::var_os("VI_SHADER_ARCHIVE").unwrap()).unwrap();
        let report = scan(&data, &Default::default());
        assert_eq!(
            (report.ready, report.geometry, report.failed),
            (6596, 195, 0)
        );
    }
}

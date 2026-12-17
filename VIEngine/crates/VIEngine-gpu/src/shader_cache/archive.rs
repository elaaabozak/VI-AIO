//! Warm extra archive shaders separately from the fixed-function PSO catalogue.
use std::collections::HashSet;
use std::path::Path;
use viengine_shader::HwStage;

// Display only. The pipeline hold and the preparation receipt use PSOs alone.
static EXTRA: std::sync::Mutex<(u64, u64)> = std::sync::Mutex::new((0, 0));

pub(crate) fn combined((made, total): (u64, u64)) -> (u64, u64) {
    if total == 0 { return (made, total); }
    let (ready, extra) = *EXTRA.lock().unwrap_or_else(|e| e.into_inner());
    (made.saturating_add(ready), total.saturating_add(extra))
}

fn publish(ready: usize, total: usize) {
    *EXTRA.lock().unwrap_or_else(|e| e.into_inner()) = (ready as u64, total as u64);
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
}

fn prepare(bytes: &[u8]) -> Result<HwStage, String> {
    super::host_shader(bytes).map(|shader| shader.stage)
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
        match prepare(&bytes) {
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
    let marker = super::CACHE_DIR.get()?.join("extra-shaders-v1.txt");
    let path = std::path::PathBuf::from(std::env::var_os("VI_SHADER_ARCHIVE")?);
    crate::descriptor::host::probe_view_limit();
    let key = stamp(&path)?;
    if let Ok(saved) = std::fs::read_to_string(&marker)
        && let Some((stamp, count)) = saved.split_once(' ')
        && stamp == key
        && let Ok(count) = count.parse::<u32>()
        && count > 0
    {
        publish(count as usize, count as usize);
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
    if report.failed == 0 && report.ready > 0 {
        if let Err(error) = std::fs::write(marker, format!("{key} {}", report.ready + report.geometry)) {
            tracing::warn!(%error, "extra shader index not saved");
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn invalid_containers_are_not_warm() {
        assert!(prepare(b"DXBC").is_err());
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

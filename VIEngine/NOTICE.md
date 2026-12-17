# VI-SP: notice

VI-SP is a **modified version of LarpCity** (https://github.com/larpcity/larp), forked on
**10 December 2026** from upstream commit `df13626`. It is distributed under the same
license, the **GNU General Public License v3.0 or later** (see `LICENSE`). All upstream
copyright notices are kept. On **12 December 2026** it was brought up to upstream
commit `12419e16` (937 upstream commits merged, VI-SP changes kept). VI-SP is not affiliated with or endorsed by the LarpCity project.

## What was changed (all files below `vi-sp/` may have been modified)

- Renamed for VI: the program is `VI-SP.exe`, the crates and folders are `vi-sp-*`
  (`crates/VIEngine-core`, `crates/VIEngine-gpu`, ..., `apps/vi-sp`), with VI-SP's icon and
  version information; the game window is titled "VI-SP" (or "VI-MP").
- A loading screen drawn by the runner over every frame while shaders compile (picture,
  progress bar, time left, music), the intro video kept after it, and the title's first
  screens confirmed for the player (`crates/VIEngine-hle/src/modules/vi_loading.rs`, `bink.rs`).
- Environment switches renamed `VI_*` (upstream `LARP_*`) in code, docs and messages. The old
  `LARP_*` spellings are still accepted (`apps/vi-sp/src/main.rs`).
- F9 performance panel and F10 menu turned off.
- Texture streaming stall fixes (upload arenas, heap creation, asynchronous texture
  residency, placed textures off the flip thread, `clzero` loops called natively, upload
  heap retention) adapted from iPixzl's larp branch `pr/texture-residency-hitch`
  (https://github.com/iPixzl/larp, commits `f312685`..`ba78cbc`, GPL-3.0), as used in
  VODKA 0.6.1 (https://github.com/skuza-oss/vodka, GPL-3.0). A CPU fence wait no longer
  starts GPU device initialization (adapted from VODKA `88d765f`).
- Four vehicle functions of the multiplayer replication (leave, engine, handbrake, steering;
  `apps/viengine/src/multiplayer/replica.rs`): ids and arguments from the GTA VI NativeDB of
  ScriptHook VI (https://github.com/modpapi/scripthook-vi, CC BY 4.0).

## What deliberately still says "larp"

- **The internal `LARP_*` copy of each `VI_*` switch**: at start `VI-SP.exe` copies every
  `VI_<NAME>` to `LARP_<NAME>`, because the shader translator (below) and the warm pipeline
  manifest's fingerprint (`crates/VIEngine-gpu/src/pipeline/manifest.rs`) read that spelling.
  Reading `VI_*` there would make every player recompile all shaders and pipelines.
- **`crates/VIEngine-shader/src/`** keeps its upstream text (`larp_tracy`, comments): those
  source files are hashed into the shader cache key (`sources()`), so any edit there forces
  a full shader recompile for every player. For the same reason
  `crates/VIEngine-gpu/src/shader_cache.key.rs` is the upstream `shader_cache.rs`, kept
  byte for byte as part of that key.
- **On-disk and in-game tags** (`b"larp dstorage"`, `"larp-settings"`, `larp_look`,
  default folder `%LOCALAPPDATA%\larp`, mods folders): existing files and tools use them.
- **Credits and links** to LarpCity, and the upstream copyright lines (required by the GPL).

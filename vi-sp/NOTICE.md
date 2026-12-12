# VI-SP: notice

VI-SP is a **modified version of LarpCity** (https://github.com/larpcity/larp), forked on
**10 December 2026** from upstream commit `df13626`. It is distributed under the same
license, the **GNU General Public License v3.0 or later** (see `LICENSE`). All upstream
copyright notices are kept. On **12 December 2026** it was brought up to upstream
commit `12419e16` (937 upstream commits merged, VI-SP changes kept). VI-SP is not affiliated with or endorsed by the LarpCity project.

## What was changed (all files below `vi-sp/` may have been modified)

- Renamed for VI: the program is `VI-SP.exe`, the crates and folders are `vi-sp-*`
  (`crates/vi-sp-core`, `crates/vi-sp-gpu`, ..., `apps/vi-sp`), with VI-SP's icon and
  version information; the game window is titled "VI-SP" (or "VI-MP").
- A loading screen drawn by the runner over every frame while shaders compile (picture,
  progress bar, time left, music), the intro video kept after it, and the title's first
  screens confirmed for the player (`crates/vi-sp-hle/src/modules/vi_loading.rs`, `bink.rs`).
- `VI_*` environment variables accepted for the `LARP_*` ones (`apps/vi-sp/src/main.rs`).
- F9 performance panel and F10 menu turned off.

## What deliberately still says "larp"

- **`LARP_*` switches** (environment variables and option names): they are read from
  players' settings and some are part of the shader cache key. Renaming them would make
  every player recompile all shaders and lose their settings. VI's launcher sets them
  through `VI_*` names.
- **`crates/vi-sp-shader/src/`** keeps its upstream text (`larp_tracy`, comments): those
  source files are hashed into the shader cache key (`sources()`), so any edit there forces
  a full shader recompile for every player. For the same reason
  `crates/vi-sp-gpu/src/shader_cache.key.rs` is the upstream `shader_cache.rs`, kept
  byte for byte as part of that key.
- **On-disk and in-game tags** (`b"larp dstorage"`, `"larp-settings"`, `larp_look`,
  default folder `%LOCALAPPDATA%\larp`, mods folders): existing files and tools use them.
- **Credits and links** to LarpCity, and the upstream copyright lines (required by the GPL).

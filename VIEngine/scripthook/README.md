# ScriptHookVI (vendored)

This is the script hook core from **[nanoeray/ScriptHookVI](https://github.com/nanoeray/ScriptHookVI)**
(commit 21fdb32, v0.8.1), MIT License: see [LICENSE](LICENSE). Copyright (c) 2026 nanoeray and
ScriptHookVI contributors.

Only `src/core.cpp`, `src/scan.h` and `sdk/main.h` are taken. The trainer, the proxies and the
tools are left out.

Changes made for VIEngine:

- The title module is also found under VIEngine's names (`vi-sp-image-*.dll`, `viengine-image-*.dll`).
- The dll is installed in the mods folder itself (`Content\mods\ScriptHookVI.dll`) and takes that folder as `mods`.
- Without a script mod to run it stays idle: the game's code is not touched.
- The trace of the natives is off by default, and the survey ends 20 seconds after the script tick is found.

Solo only: VIEngine loads `Content\mods` in solo, when Mods is on in VI Launcher (Settings, Advanced).
Multiplayer (`VI_MODE=mp`) never loads it.

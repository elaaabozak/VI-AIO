# VI-Engine

<p align="center"><img src="docs/images/banner.png" alt="VI-Engine" width="900"></p>

**The engine that runs Story Mode on your Windows PC.**

[![Discord](https://img.shields.io/badge/Discord-Join-5865F2?logo=discord&logoColor=white)](https://discord.gg/YNVrER9hCG)
[![Release](https://img.shields.io/badge/version-1.4-e91e8c)](../../releases)
![Status](https://img.shields.io/badge/status-performance%20test-22d3ee)
![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-8e44ad)
[![License](https://img.shields.io/badge/license-GPL--3.0-555)](LICENSE)
![AMD](https://img.shields.io/badge/AMD-Supported-ED1C24?logo=amd&logoColor=white)
![Intel](https://img.shields.io/badge/Intel-Supported-0071C5?logo=intel&logoColor=white)
![NVIDIA](https://img.shields.io/badge/NVIDIA-Supported-76B900?logo=nvidia&logoColor=white)

> **Unofficial fan project. Not affiliated with, endorsed by or connected to Rockstar Games or Take-Two Interactive.**
> No game files are included or linked here: you need your own, legally obtained copy of the game.

<p align="center"><img src="docs/images/menu.png" alt="VI Launcher: main menu" width="900"></p>

## What is VI-Engine?

The game was made for consoles. **VI-Engine lets your own copy of the console version run on a Windows PC.** It loads the game's program, stands in for the console's system, and translates its graphics to DirectX 12 for your graphics card.

On top of that, it adds what a PC player expects: upscaling, frame generation, HDR, keyboard and controller support, full graphics settings, a benchmark and mods. VI Launcher gives you all of it in simple menus.

*VI-Engine was called VI-AIO (and VI-SP) up to version 1.3.1.*

## Version 1.4: Performance Test

This version is a public test of the new engine in Story Mode. We want to know how it runs on **your** PC.

1. Download it from [Releases](../../releases) and install it.
2. Run **Settings > Benchmark**.
3. Share the result with your graphics card, RAM and resolution on [Discord](https://discord.gg/YNVrER9hCG) or in an [issue](../../issues).

What's new: [release notes](docs/releases/1.4.0-performance-test.md).

## Features

### Engine
- **Shaders decoded from your own game files.** 94,999 pipelines are rebuilt with no cache to download, and the menu and the world are prepared before you press Play.
- **Less stutter.** Textures are prepared and loaded in the background, and graphics memory grows ahead of time.
- **Automatic profile for smaller PCs.** The heaviest options you left at default are lowered to suit your graphics memory:

| Graphics memory | What happens |
|---|---|
| 8 GB or less | Light profile: ray-traced shadows, tessellation, hair, water and soft shadows lowered |
| 10 to 12 GB | Medium profile: a few heavy options one step down |
| 16 GB or more | Nothing changes |

With 16 GB of RAM or less, textures are also limited to high. Your own settings always win.

### Graphics
- **Upscaling:** DLSS (NVIDIA RTX) or FSR, with the usual quality modes or a fixed render height from 540p to 1800p. The launcher shows the real sizes, for example `1440p (2560x1440 -> 3840x2160)`. It is off by default.
- **Frame generation:** DLSS (GeForce RTX 40 and RTX 50 only), FSR, or the launcher's own.
- **Low latency:** NVIDIA Reflex, and AMD Anti-Lag 2.
- **HDR**, field of view, shadows, lighting, textures and every other option of the game.

### VI Launcher
- **Story Mode** in one click: continue your game or start a new one.
- **Real values:** every option shows what the game really uses, with a plain explanation beside it.
- **Two modes:** Quality, or Performance for most PCs.
- **Controllers:** Xbox, DualShock 4 and DualSense work over USB and Bluetooth, without Steam or DS4Windows.
- **Keyboard:** change any key or mouse button.
- **Discord:** shows "VI-Single Player" with your play time. No account to link, and you can turn it off.
- **6 languages:** English, French, Russian, Italian, Spanish and German.

### Benchmark
Start it from the settings and play normally. The game closes by itself, then you get your average, minimum and maximum FPS, 1 % and 0.1 % lows, stutters, and GPU, VRAM, CPU and RAM use. **Copy for Discord** puts the report in your clipboard.

### Mods
The `Content\mods` folder comes with [ScriptHookVI](https://github.com/nanoeray/ScriptHookVI), a readme and an example mod that is switched off.

| Kind of mod | Where it goes |
|---|---|
| Script mod | `Content\mods\<ModName>\<ModName>.asi` |
| Native mod | `Content\mods\<file>.dll` or `.asi` |

Turn mods on or off in **Settings > Advanced**. To write your own, start from [`mods-example/`](mods-example/).

## Requirements

- Windows 10 or 11, 64-bit
- An AMD, Intel or NVIDIA graphics card with DirectX 12 and up-to-date drivers
- Your own, legally obtained copy of the game

## Install

1. Download the setup from [Releases](../../releases) and run it. If SmartScreen appears, choose **More info**, then **Run anyway**: the setup is not code-signed.
2. Choose where to install VI-Engine. It has its own folder, away from your game.
3. Select your game.
4. Start **VI Launcher**. The first start prepares the shaders and takes longer.

**Coming from VI-AIO?** The setup finds the old version in your game's folder, removes it, and moves your saves if you say yes. Your game files are not touched.

**Check your download:** run `Get-FileHash` on the setup in PowerShell and compare it with the SHA-256 file of the release.

### Folders

```
VIEngine\
  VI Launcher.exe
  Content\App\       the engine (VIEngine.exe) and its runtimes
  Content\Config\    launcher settings
  Content\Data\      saves, game settings, benchmark results
  Content\cache\     shaders and pipelines
  Content\mods\      your mods
  Content\logs\      logs
```

### Uninstall

Go to **Windows Settings > Apps > VI Launcher > Uninstall**. It removes the whole VIEngine folder and asks what to do with your saves: leave them there, or move them where you want. Your game is never deleted.

## Troubleshooting

| Problem | What to do |
|---|---|
| The game does not start | Turn on **Settings > Advanced > Logs**, try again, then send the `Content\logs` folder |
| Low FPS | Choose **Performance** mode, turn on DLSS or FSR, or turn on **Extra performance** |
| Textures missing or popping | Turn on **Video memory saving** |
| A mod does not work | Send `Content\mods\ScriptHookVI\ScriptHookVI.log` |

Ask for help on [Discord](https://discord.gg/YNVrER9hCG) or open an [issue](../../issues).

## Multiplayer

Multiplayer is a separate project, **VIMP**. It is still in development and is not part of this version. Follow it on [vimp.fr](https://vimp.fr) and in its [repository](https://github.com/elaaabozak/VIMP).

## Build from source

This repository holds the **engine**, as used by the solo setup. You need Visual Studio 2022 with "Desktop development with C++", and Rust (the version in `VIEngine/rust-toolchain.toml`).

```
git clone https://github.com/elaaabozak/VI-Engine.git
cd VI-Engine\VIEngine
cargo build --release -p viengine
```

The result is `VIEngine\target\release\VIEngine.exe`. To use it, replace the one in `Content\App`.

| Folder | What it holds |
|---|---|
| `VIEngine/apps` | the program: loading, game fixes, mods |
| `VIEngine/crates` | the engine: graphics, shader translation, audio, input, settings |
| `VIEngine/shaders` | replacement shaders |
| `VIEngine/scripthook` | ScriptHookVI, adapted for VI-Engine |
| `mods-example` | the example mod |
| `docs` | release notes |

## Credits and license

- VI-Engine is a modified version of [LarpCity](https://github.com/larpcity/larp) (GPL-3.0-or-later). The changes are listed in [`VIEngine/NOTICE.md`](VIEngine/NOTICE.md). Credit and copyright of the original engine belong to its authors.
- Script mods run with [ScriptHookVI](https://github.com/nanoeray/ScriptHookVI) by nanoeray and contributors (MIT).
- The setup also holds runtimes from NVIDIA, AMD, Microsoft and Discord, listed in `THIRD-PARTY.txt`.
- This repository is distributed under the [GNU GPL v3](LICENSE).

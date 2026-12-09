# VI Launcher

An unofficial launcher for a fan project. **Not affiliated with, endorsed by or connected to Rockstar Games or Take-Two Interactive.**
No game files are included in this repository: you need your own, legally obtained copy of the game.

## What is here

| Path | What it is |
|---|---|
| `src/launcher/launcher.cpp` | **VI Launcher** (`VI Launcher.exe`) and **VI-MP** (`VI-MP.exe`, the same source built with `VI_MP`). |
| `src/launcher/settings_text.inc` | Our English and French labels and descriptions of the runner's options. |
| `src/launcher/settings_fr.inc` | French texts generated from LarpCity's `locales/fr.json` (GPL-3.0). |
| `CMakeLists.txt`, `BUILD.bat` | Build (Visual Studio 2022, "Desktop development with C++"). |
| `vendor/ivgame.patch`, `vendor/LICENSE-GPL-3.0.txt` | **IVGame**: our changes to the LarpCity runner (see below). |

### VI Launcher
- Menu of square tiles: Continue / New game (New game when the save folder is empty), Updates, VI-MP, Settings.
- Settings: Mode (Quality = Xbox Series X settings, Performance = Xbox Series S), frame rate 30/40/60, player name, language (English / French), and every option of the runner's `settings.ini` (`Content\data\7952987A\settings.ini`), written back in place with its comments kept.
- `Content\options.ini` is kept as exactly two lines: `frame_rate=` and `stream_budget=` (6236 Quality / 3977 Performance).
- PLAY starts `Content\bin\IVGame.exe` directly, without a console window, output in `Content\logs\play.log`.
- A full-screen cover hides the pipeline loading, then shows "Play" with the key of the connected input (Enter, Xbox A, PlayStation Cross). It never takes the focus: the key reaches the game and the cover fades.
- Keyboard, mouse (Back button, right click, mouse back button) and Xbox pad navigation. One instance at a time.

### VI-MP (in development)
Server browser (`servers.json` next to the exe), Join / Host / Refresh. Join and Host start the game like PLAY. The multiplayer layer is a placeholder for now: it logs to `Content\logs\vi-mp.log`, and Host listens on TCP 7777.

### IVGame
IVGame is the [LarpCity runner](https://github.com/larpcity/larp) (GPL-3.0), tag `v1.3.0`, with `vendor/ivgame.patch` applied:
- the window title is just "VI" (no build, frame rate or draw counts);
- F10 no longer opens the runner's menu, F9 no longer shows the performance panel.

Build it yourself:
```
git clone --branch v1.3.0 https://github.com/larpcity/larp.git
cd larp
git apply ../vendor/ivgame.patch
cargo build --release -p larp
```
then copy `target\release\larp.exe` to `Content\bin\IVGame.exe`, with `vendor/LICENSE-GPL-3.0.txt` beside it. Credit and copyright of the runner belong to the LarpCity authors.

## Build the launcher

1. Optional: put your own pictures in `assets/` (they are not in this repository): `bozak.ico`, `Launcher.jpg` (menu background), `loading.png` (loading cover), `SplashAudio.mp3` (loading music), and tiles `tile_continue.jpg`, `tile_updates.jpg`, `tile_vimp.jpg`, `tile_settings.jpg`. Without them the launcher uses plain colours.
2. Double-click `BUILD.bat`. `VI Launcher.exe` and `VI-MP.exe` are written to `..\VI\`, next to the `Content` folder of your own game copy.

## License

The launcher includes text derived from LarpCity (GPL-3.0), so this repository is distributed under the GNU GPL v3 as well (`vendor/LICENSE-GPL-3.0.txt`).

## Public build

`cmake -S . -B build-public -DVI_PUBLIC=ON` then `cmake --build build-public --config Release`: the exes go to `build-public/out`, with no picture or music built in (plain colours). This is what the release zip contains.

# VI-AIO

<img width="1408" height="704" alt="Gemini_Generated_Image_l69xudl69xudl69x (2)" src="https://github.com/user-attachments/assets/59d80a2f-25ec-410b-a9eb-3c57a2052481" />


**Unofficial fan project. Not affiliated with, endorsed by or connected to Rockstar Games or Take-Two Interactive.**
No game files are included or linked here: you need your own, legally obtained copy of the game.

[![Discord](https://img.shields.io/badge/Discord-Join-5865F2?logo=discord&logoColor=white)](https://discord.gg/RwxdJ8BHn7)
![Version](https://img.shields.io/badge/version-1.3.1-e91e8c)
![VI-MP](https://img.shields.io/badge/VI--MP-0.1.4-8e44ad)
![Status](https://img.shields.io/badge/multiplayer-testing-8e44ad)

<img width="1202" height="708" alt="Screenshot 2026-12-13 032817" src="https://github.com/user-attachments/assets/9cb9d7b1-7ffa-4be8-8ba0-df2dacae1dc1" />
<img width="1206" height="709" alt="Screenshot 2026-12-13 032822" src="https://github.com/user-attachments/assets/e3807ac1-dd3a-4f72-8ca5-7e76223b56e8" />
<img width="1210" height="713" alt="Screenshot 2026-12-13 124955" src="https://github.com/user-attachments/assets/a80782cd-41cb-4ea9-9f44-e78b697040a6" />
<img width="1206" height="709" alt="Screenshot 2026-12-13 124949" src="https://github.com/user-attachments/assets/4fe30c2e-cac6-427d-a3d1-c4a16b506b82" />
<img width="1201" height="711" alt="Screenshot 2026-12-13 124939" src="https://github.com/user-attachments/assets/aa7a80b7-58bc-4ee6-a20c-fbff2acd651b" />

<img width="1205" height="709" alt="image" src="https://github.com/user-attachments/assets/cd12a010-8499-4f70-af22-0571d4b85ede" />
<img width="1919" height="1079" alt="Screenshot 2026-12-13 124913" src="https://github.com/user-attachments/assets/104b5136-1dff-472c-bd11-091398cc1b51" />

<img width="1919" height="1079" alt="Screenshot 2026-12-13 124658" src="https://github.com/user-attachments/assets/022edc34-660c-4e9d-b604-d7dc34adc0e7" />

<img width="2557" height="1439" alt="Screenshot 2026-12-13 032807" src="https://github.com/user-attachments/assets/c9c7b0b6-a8b7-43da-9c93-b13bee3fd5ee" />
<img width="2556" height="1439" alt="Screenshot 2026-12-13 033043" src="https://github.com/user-attachments/assets/5d2e5213-9721-4d49-aac2-65747f12c1e5" />
<img width="2559" height="1439" alt="Screenshot 2026-12-13 102008" src="https://github.com/user-attachments/assets/5a38bcde-289d-480f-a240-3a7679f2de60" />
<img width="2559" height="1439" alt="Screenshot 2026-12-13 101443" src="https://github.com/user-attachments/assets/1e5419e5-ee7c-4e56-8928-408c726658a7" />


## Video 1.3.1 
[![Watch the video](https://img.youtube.com/vi/5Fr6UyjvBZU/maxresdefault.jpg)](https://www.youtube.com/watch?v=5Fr6UyjvBZU)


## What it is

**VI-AIO** is the all-in-one package: one setup for solo **and** multiplayer, with its full source code in this repository.

| Program | Where | What it does |
|---|---|---|
| **VI Launcher** | `VI Launcher.exe` | The main menu: Continue / New game, Settings, Benchmark, Mods, updates, and the door to VI-MP. 6 languages: English, French, Russian, Italian, Spanish, German. |
| **VI-SP** (solo) | `Content\App\VI-SP.exe` | The game runner, a modified [LarpCity](https://github.com/larpcity/larp) (`vi-sp/`): its own loading screen while shaders compile (progress, time left, music), the intro, then straight into the game. Less stutter than the original (see *Engine*). |
| **VI-Browser** (multiplayer menus) | `Content\App\VI-Browser.exe` | VI-MP's menus: Discord sign-in, server browser, friends, profile, settings. Joining a server starts the game. (Called `VI-MP-App.exe` before 1.3.0.) |
| **VI-MP** (multiplayer in game, *testing*) | `Content\App\VI-MP.exe` + `Content\App\mp\` | The same game program as VI-SP with the multiplayer module: player, vehicle and combat sync, chat, menus, Lua client scripts. Source: [elaaabozak/VI-MP](https://github.com/elaaabozak/VI-MP) (`vi-mp/`). |
| **Launch Server** | `Server\Launch Server.exe` | The VI-MP server: on your PC, or on any Windows machine without the game (dedicated server zip). Runs the server's Lua resources. |
| **VI-MP-Resources** | separate repository | The ready-made server resources (chat, spawn, free roam, health, weapons, maps, vehicle menu...), to copy into a server's `resources` folder. |

Each program has its own icon: the neon palm **VI-SP** for solo, the neon palm **VI-MP** for VI-Browser, the multiplayer game and the server.

## VI Launcher (solo)

- **Continue / New game**, the game's own intro, then the world. The loading screen shows the shader compilation's progress and time left, with music.
- **Updates**: "Update available" appears when a new **Release** is out (it only reads the latest release tag on GitHub, nothing is sent).
- **Controller and mouse everywhere**: Xbox and PlayStation controllers (LB/RB or L1/R1 change tabs), keyboard (PgUp / PgDn), mouse. The hints at the bottom show the keys of what you use.
- **Look**: the game's own settings style, pink and purple with palm trees: tabs with their key caps, see-through cards with a title and a pink line, the chosen row in white, a description on the right.

### Settings

Tabs: **Launcher**, **Keyboard**, **Display**, **Frame generation**, **Gameplay**, **Graphics**, **Advanced**, **Expert**. Every row shows its value, where it is in the list (for example `3 / 5`) and ‹ › arrows; the right side explains what it does in simple words.

- **Plain values**: options read *Normal (default)*, *Low*, *Medium*, *High*, *Very high*, *Ultra*, *Off* / *On* instead of the file's numbers (`-1`, `0.5`, `2/3`...). The render scale is shown in **percent** (50 %, 67 %, 100 %...). The game still gets exactly the same values.
- **Mode**: **Quality** (the sharpest picture, more detail in the distance, richer effects; it costs a lot of frames per second, for powerful graphics cards) or **Performance** (lighter, smooth and stable, recommended for most PCs).
- **Frame rate** cap (30, 40, 60), **Display** (full screen, window, borderless), **Show FPS**, **Language** (the launcher and the game), **Music volume**.
- **Frame generation**: DLSS (NVIDIA GeForce **RTX 40 and RTX 50 only**), FSR (AMD, any recent card) or the launcher's own (any card, up to 4x).
- **NVIDIA memory access**: for NVIDIA cards on Windows 10 or older drivers with Resizable BAR on; Windows 11 24H2 and newer do it by themselves.
- **Advanced** keeps what most players need: **Video memory saving** (for cards short on VRAM), **Extra performance** (more FPS on slower PCs), **Mods**, **Debug** and **Logs**. Each group sets several game options at once.
- **Expert**: every game option one by one. Nothing has to be edited by hand.
- **Keyboard**: change any game key, mouse buttons included (click the row, press the key, Esc cancels); **Reset all keys** goes back to the default layout. Same `controls.ini` as the **F10** menu in game.

### Benchmark

**Settings > Launcher > Benchmark**: the game starts, you play normally, it closes by itself and shows the results: average, minimum and maximum FPS, 1 % and 0.1 % lows, frame times, stutters, GPU / VRAM / CPU / RAM use, your settings and your PC. **Benchmark length** chooses how long it measures: 1, 2, 4 or 8 minutes. **Copy for Discord** puts the report in the clipboard; everything is also saved in `Content\data\benchmark` (text and frame times in CSV).

### Engine (VI-SP)

Much less stutter when you aim, in gunfights and when many textures arrive at once (phone, fast driving, new area). These fixes are **always on**:
- textures are prepared on a side thread before the game needs them, and loaded on the graphics card in the background;
- texture upload memory is shared and grown ahead of time, graphics memory pools grow one at a time;
- the game's memory-clearing loops run as native code (faster loading, fewer stalls);
- smaller fixes: pooled read buffers, faster allocator, memory sizes asked once.

### Mods (solo)

Put `.asi` / `.dll` mods in `Content\mods\` and turn **Mods** on in Settings. An example mod with its source is in [`mods-example/`](mods-example/). Mods are never loaded in multiplayer.

## VI-MP (multiplayer, testing)

### VI-Browser (the menus)

Home, Profile, Servers, Friends, Settings, in the same style as the launcher.
- **Server browser**: public list, recent servers, favourites; name, description, country flag, players, ping, mode, the server's resources; filters and sorting; direct connect by address.
- **Discord**: sign-in when VI-Browser starts (no bot, no secret: each server asks Discord itself who is playing), friends and where they play, **join a friend** from the list or from Discord, Rich Presence.
- **Profile**: in-game name and picture, your Discord account (read-only), **achievements** (servers joined, hours played, hosting, friends).
- **Streamer mode**: hides your Discord name, ID and picture.
- **Settings**: the launcher's tabs, without the options that do not apply online (the game's interface position and size: VI-MP turns that interface off).
- **Server loading screen**: each server can show its own picture, music and text while its files download.
- **Version check**: the game and the server must run the same version and sync revision, else the connection is refused with a clear message.

### In the game (VI 1.3.1 / VI-MP 0.1.4)

Like FiveM: the base game is switched off online (story, missions, its own health and HUD), the C++ core only syncs, and the server's Lua resources decide the rules.

✅ works · 🟡 works, being polished · 🧪 new, not confirmed in game yet · ❌ not working yet · 🔜 planned

| Feature | Status |
|---|---|
| **World** | |
| Players: positions, smooth walking, arrival point | ✅ |
| Encrypted connections (the server's identity is checked, like HTTPS) | ✅ |
| Server files downloaded before playing and kept on the PC (like FiveM): map tiles, pictures | 🧪 |
| Multiplayer save: its own generic save, the story save never touched | ✅ |
| Empty world: no passers-by, traffic, parked cars, police | ✅ |
| No missions: the game can no longer start missions, activities or random events online | ✅ |
| Same time of day for everyone (set by the server) | ✅ |
| Game HUD and money counter hidden | ✅ |
| VI-MP's own minimap: turns with the player in real time, only the server's icons (the game's minimap off) | 🧪 |
| No slow motion online (special ability, crashes, jumps) | 🟡 |
| No phone, no NPC speech, no voices from players' characters | 🟡 |
| No interactions (vending machines, shop counters, objects to pick up) | 🧪 |
| Fall and crash damage sent to the server (passengers too) | ✅ |
| The game's own icons on the **pause map** hidden | ✅ |
| VI-MP's full screen pause menu (**Esc** / Start): Resume, Map, Free roam, Admin, Disconnect, Quit, key rebinding | 🟡 |
| Every menu works with the mouse and Xbox / PlayStation controllers, and stays on the game (Windows key, Alt+Tab, second screen) | 🟡 |
| Notifications at the top right, chat command suggestions (`/ki` → `/kill`) | ✅ |
| 2D map of the server (`VI-MPMaps`, **M**): players, icons, sharp zoom (3 tile levels) | 🟡 |
| No quick-select / landmarks mode (hold D-pad down) and no D-pad left mode; the weapon wheel still works | 🟡 |
| **Players** | |
| Character choice (woman / man) seen by everyone | ✅ |
| Same clothes for everyone | ✅ |
| Jumps, climbs and falls (ragdoll) | 🧪 |
| **Vehicles** | |
| Others' vehicles, parked vehicles, passengers, vehicles kept after a reconnect | ✅ |
| Smoother cars of others (no teleport every second), getting into a car animated | 🧪 |
| Same car looks (colours, parts) and damage | 🟡 |
| **Combat** | |
| Health 0-100 run by the server (the game's own health off); falls, crashes and drowning count | ✅ |
| Health and stamina with the minimap, no sprint when out of stamina, `/heal`, `/kill` | ✅ |
| Weapon in hand, aim, shots, crouch and cover seen by others | 🧪 |
| Damage per weapon (`VI-MPWeapons`), deaths, respawn, kill feed | 🧪 |
| **Resources and tools** | |
| Lua resources (server and client scripts), like FiveM | ✅ |
| Chat (**T**), free roam menu (**F3**), spawn points, health bar, map icons, minimap on / off | ✅ |
| Vehicle menu (`VI-MPVehicle`, **F5**): repair, clean, paint and parts | ✅ |
| Admin menu (**F1**): god mode, invisible, fly, players (teleport, bring, heal, kill, notify, kick, ban), vehicles, weapons, aimed object hash | ✅ |
| Admin console (**F2**): `/players`, `/tp`, `/car`, `/cars`, `/pos`, `/fly`, `/clear`, `/kick`, `/ban`, `/bans`, `/unban` | ✅ |
| Connection lost or kicked: a 15 s countdown, then back to the server browser | ✅ |
| Shared NPCs spawned by the server | 🔜 |
| Database for servers (inventories, weapons...) | 🔜 |

Every command and key: [`docs/wiki/commands.md`](docs/wiki/commands.md). Everything new in this version: [`docs/releases/1.3.1.md`](docs/releases/1.3.1.md) (before: [`1.3.0.md`](docs/releases/1.3.0.md)).

> Native code is never sent by servers: `.asi` / `.dll` mods work in **solo only**. Servers use Lua resources.

### Server resources

The resources are in their own pack, **VI-MP-Resources** (all named `VI-MP...`): copy them into the server's `resources` folder and add one `ensure` line each (see `server.cfg.example`).

| Resource | What it does |
|---|---|
| `VI-MPServer` | The base resource (sprint stamina, server settings). |
| `VI-MPChat` | Chat on **T**, messages fade after 15 s, command suggestions with their help. |
| `VI-MPSpawn` | Arrival and respawn points (one or several), editable in its config. |
| `VI-MPFreeroam` | Spawn menu (character, vehicle, weapon), **F3** opens it again. |
| `VI-MPHealth` | Health 0-100, health and stamina bars, kill feed, `/heal`, `/kill`, `/stats`. |
| `VI-MPWeapons` | Damage of each weapon and of the world (falls, crashes, fire, water). |
| `VI-MPMaps` | The server's own 2D map on **M** and the minimap (tiles at 3 levels of detail, downloaded with the server's files; players, icons). |
| `VI-MPBlips` | The server owner's icons on the map and minimap, minimap on or off. |
| `VI-MPVehicle` | Vehicle menu on **F5**: repair, clean, dirt, paint, parts. |
| `VI-MPIcon` | A small logo at the top right. |

## Requirements

- Windows 10 or 11, 64-bit; an NVIDIA or AMD DirectX 12 graphics card with up-to-date drivers.
- Your own, legally obtained copy of the game (its files, with `game_scarlett_master.exe`).
- VI-MP: a Discord account.

## Install and update

1. Download **`VI-AIO-<version>-Release.exe`** (or `-Testing`) from [Releases](../../releases).
2. Run it. If SmartScreen shows "Windows protected your PC": **More info → Run anyway** (not code-signed).
3. Choose your game folder. The game files are only **moved** into a `Content` folder (nothing is copied, changed or deleted).
4. Choose shortcuts, **Install**, **Finish**.

**Updating** uses the same setup: run the new `VI-AIO-<version>` setup, it finds your install and updates it (settings kept). Updating from 1.2 renames `VI-MP-App.exe` to `VI-Browser.exe` by itself.

```
<your game folder>\
  VI Launcher.exe
  Content\              your game files
  Content\App\          VI-SP.exe (solo), VI-MP.exe (multiplayer game), VI-Browser.exe (VI-MP's menus),
                        mp\ (VI-MP in game), runtimes
  Content\config\       launcher and VI-MP settings, favourites
  Content\data\         settings.ini (the game's options), controls.ini (keys), benchmark\
  Content\mods\         solo mods (.asi / .dll)
  Content\cache\vi-mp\  files downloaded from servers, one folder per server
  Content\logs\         logs (when Logs or Debug is on)
  Server\               Launch Server.exe, server.cfg, resources\, loading\
```

> **First launch after an update:** shaders may be compiled again once (the loading screen shows the progress). The next launches are fast.

### Versions

- **`-Release`**: stable versions, offered as updates by the launcher.
- **`-Testing`**: test versions, published as **pre-releases** (never offered by the launcher's update check).
- Test builds in between are shared on our [Discord](https://discord.gg/RwxdJ8BHn7).

## Host a VI-MP server

- **On your PC**: **Host** in VI-Browser, or run `Server\Launch Server.exe` and answer its questions (name, players, password, port, public or hidden).
- **On a dedicated machine** (no game needed): unzip `VI-MP-Dedicated-Server-<version>.zip` on any 64-bit Windows PC or Windows Server, then run `Start Server.bat`. Linux works through Wine.
- Open the server's TCP port (30120 by default) in the firewall (and the router at home). Public servers appear in the server list by themselves.
- `server.cfg`: name, description, country, password, max players, arrival point (`spawn`), character (`player_model`), time of day (`time_start`, `time_minute_ms`), `ambient_peds`, `story`, staff (`admins`, `moderators`), loading picture / music / text, Discord link, and one `ensure <resource>` line per resource.
- Console: `help`, `status`, `say`, `kick`, `ban`, `unban`, `bans`, `start` / `stop` / `restart` / `ensure <resource>`, `resources`, `bot` (test players), `quit`. Bans by Discord account, IP and PC. Full list: [`docs/wiki/commands.md`](docs/wiki/commands.md).

## Uninstall

**Windows Settings → Apps → VI Launcher → Uninstall**. It removes only what the setup installed and can move your game files back out of `Content`. Game files and saves are never deleted.

## Troubleshooting

- **"Game not found"**: `VI Launcher.exe` must sit next to `Content`, with `Content\game_scarlett_master.exe` inside.
- **The game does not start**: turn **Logs** (or **Debug**) on in Settings, launch again, then send `Content\logs\` on Discord.
- **VI-MP**: send `Content\logs\` and `Content\App\mp\mods\ScriptHookVI\ScriptHookVI.log`.
- **"Version mismatch"**: update VI-AIO (or the server) to the same version.
- **Low FPS**: try **Mode > Performance**, a lower **Render scale**, or **Advanced > Extra performance**; run the **Benchmark** before and after to compare.

## Build from source

- Clone with the VI-MP sources (a submodule): `git clone --recursive https://github.com/elaaabozak/VI-AIO.git`.
- **VI Launcher, VI-Browser, server, setup**: Visual Studio 2022 ("Desktop development with C++"), run `BUILD.bat` (results in `build\out`). Public build (no pictures): `cmake -S . -B build-public -DVI_PUBLIC=ON` then `cmake --build build-public --config Release`. `make-update.bat [Testing|Release]` builds the setup and the dedicated server zip into `release\`.
- **VI-SP**: Rust 1.98.1 MSVC (`vi-sp/rust-toolchain.toml`):
  ```
  cd vi-sp
  set VI_BUILD=vi-sp-<version>
  cargo build --release -p vi-sp
  ```
  then copy `target\release\VI-SP.exe` to `Content\App\` (and, with VI-MP's icon, as `Content\App\VI-MP.exe`: `build\tools\mp_icon.exe`).
- `DEV-INSTALL.bat` does all of it and installs into your game folder (`VI_GAME_DIR`), then takes a picture of every menu screen into `build\snap`.
- Icons: `branding\vi-sp.ico` and `branding\vi-mp.ico` (VI-Browser, Launch Server), `branding\vi-launcher.ico` (VI Launcher); VI-SP.exe takes its own from `vi-sp\apps\vi-sp\resources\`.

## Credits and license

- **VI-SP** is a modified version of the [LarpCity runner](https://github.com/larpcity/larp) (GPL-3.0-or-later), forked from commit `df13626`; what changed is listed in [`vi-sp/NOTICE.md`](vi-sp/NOTICE.md). Credit and copyright of the runner belong to the LarpCity authors.
- VI-MP uses [ScriptHookVI](https://github.com/nanoeray/ScriptHookVI) (nanoeray, MIT) and [Lua 5.4](https://www.lua.org) (MIT). Native ids from nanoeray's ScriptHookVI, [VINet](https://github.com/Kassiter/VINet) and [VISE](https://github.com/letilav0/VISE) (MIT).
- Third-party runtimes in the release (`THIRD-PARTY.txt`): DirectX 12 Agility SDK, NVIDIA DLSS and Streamline, AMD FidelityFX, Discord Social SDK, Visual C++ runtime, LarpCity replacement shaders.
- This repository is distributed under the GNU GPL v3 (`LICENSE`).

## Branding

<img width="1024" height="1024" alt="Gemini_Generated_Image_ve56ryve56ryve56" src="https://github.com/user-attachments/assets/568064e5-7689-4aa6-a1bd-297b98ffa22b" />
<img width="1024" height="1024" alt="Gemini_Generated_Image_1o5znf1o5znf1o5z" src="https://github.com/user-attachments/assets/34102e0d-6e09-482b-a96c-fa4d5ec2e25f" />
<img width="1024" height="1024" alt="Gemini_Generated_Image_6wgro26wgro26wgr" src="https://github.com/user-attachments/assets/1abb9854-e638-4198-8421-d91bf1825786" />
<img width="1024" height="1024" alt="Gemini_Generated_Image_42rs3q42rs3q42rs" src="https://github.com/user-attachments/assets/dcfcf71c-23a1-4097-96c2-0dc35ab12294" />


## Community

Discord: https://discord.gg/YNVrER9hCG

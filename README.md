# VI-AIO

<img width="1408" height="704" alt="Aio" src="https://github.com/user-attachments/assets/9819fca5-61db-4605-ae31-c9264bf1431e" />


**Unofficial fan project. Not affiliated with, endorsed by or connected to Rockstar Games or Take-Two Interactive.**
No game files are included or linked here: you need your own, legally obtained copy of the game.

[![Discord](https://img.shields.io/badge/Discord-Join-5865F2?logo=discord&logoColor=white)](https://discord.gg/RwxdJ8BHn7)
![Version](https://img.shields.io/badge/version-1.2.2-e91e8c)
![Status](https://img.shields.io/badge/multiplayer-testing-8e44ad)

[English](#english) · [Français](#français) · [Русский](#русский)

<img width="1209" height="714" alt="Screenshot 2026-12-11 110021" src="https://github.com/user-attachments/assets/3808cec0-d747-41c2-a149-303e514351f7" />
<img width="1209" height="714" alt="Screenshot 2026-12-11 110013" src="https://github.com/user-attachments/assets/52fdee05-0119-4866-8a9d-94928f099fba" />

<img width="1906" height="1075" alt="Screenshot 2026-12-11 125353" src="https://github.com/user-attachments/assets/6ccead0b-bba0-4b08-8255-06e55e5e8d9e" />
<img width="1906" height="1075" alt="Screenshot 2026-12-11 123917" src="https://github.com/user-attachments/assets/6e0588a9-b459-4aea-b3ca-ec4f2dd950e0" />
<img width="1898" height="1071" alt="Screenshot 2026-12-11 123822" src="https://github.com/user-attachments/assets/a9b1c882-13dd-437b-b032-38c8de01ff50" />
<img width="1844" height="1039" alt="Screenshot 2026-12-11 123802" src="https://github.com/user-attachments/assets/d04a2cca-2e01-433a-b7c4-277a239d51da" />
<img width="1203" height="710" alt="Screenshot 2026-12-11 122331" src="https://github.com/user-attachments/assets/49537f71-93b7-479f-985a-32e9c26087af" />
<img width="1944" height="1346" alt="Screenshot 2026-12-11 121231" src="https://github.com/user-attachments/assets/76b177dd-5d43-4806-9113-7cc2a1db31fc" />
<img width="2559" height="1439" alt="Screenshot 2026-12-11 110043" src="https://github.com/user-attachments/assets/279f60e4-300c-4c71-8d08-b1893ea36bc8" />
<img width="2559" height="1439" alt="Screenshot 2026-12-11 110039" src="https://github.com/user-attachments/assets/f291ea95-a929-4202-909b-a7a640720b9a" />
<img width="1902" height="1068" alt="Screenshot 2026-12-11 064902" src="https://github.com/user-attachments/assets/34984bd9-0fcb-408c-b150-a6f334b2cb96" />



## English

### What it is
**VI-AIO** is the all-in-one package: one setup for solo **and** multiplayer, with its full source code in this repository.

| Part | What it does |
|---|---|
| **VI Launcher** | The menu: Continue / New game, Settings, Mods, updates, VI-MP. 6 languages: English, French, Russian, Italian, Spanish, German. |
| **VI-SP** (solo) | The game runner, a modified [LarpCity](https://github.com/larpcity/larp) (`vi-sp/`). Its own loading screen while shaders compile (progress, time left, music), the intro, then straight into the game. |
| **VI-MP** (multiplayer, *testing*) | Menus, Discord sign-in, public server list, friends, in-game sync, dedicated server. Source: [elaaabozak/VI-MP](https://github.com/elaaabozak/VI-MP) (`vi-mp/`). |

### VI-MP — multiplayer
**Menus** — Home, Profile, Servers, Friends, Settings.
- **Server browser**: public list, recent servers, favourites; name, description, country flag (a white flag with "?" when not set), players, ping, mode, the server's resources; filters and sorting; direct connect by address.
- **Discord**: sign-in when VI-MP starts (no bot, no secret: each server asks Discord itself who is playing), friends and where they play, **join a friend** from the friends list or from Discord, Rich Presence.
- **Profile**: in-game name and picture; your Discord account shown apart (read-only); **achievements** (servers joined, hours played, hosting, friends).
- **Streamer mode**: hides your Discord name, ID and picture.
- **Settings** in tabs: VI-MP, Display, Frame generation, Gameplay, Graphics, Advanced. One display setting and one language for VI-MP and the game.
- **Server loading screen**: each server can show its own picture, music and text while its files download.
- **Version check**: client and server must run the same version and sync revision, else the connection is refused with a clear message.

**In the game**
| | Status |
|---|---|
| Players: positions, smooth movement, arrival point, same character for everyone | ✅ works, being polished |
| Multiplayer save: its own generic save, the story save never touched | ✅ |
| Empty world: no passers-by, scenario peds, traffic, parked cars, police, missions, money | ✅ works, being polished |
| Vehicles: the others' vehicles, parked vehicles, passengers | 🧪 testing |
| Fights: damage through the server, deaths, respawn at the arrival point | 🧪 testing |
| Map and minimap icons hidden | 🧪 experimental |
| Admin tools: **F1** players, **F2** console (`/cars`, `/car`, `/tp`, `/kick`, `/ban`, `/bans`, `/unban`, `/clear`) | ✅ |
| Connection lost: a box with a 15 s countdown, the game closes if the server does not come back | ✅ |
| Shared NPCs spawned by the server, weapons, vehicle damage, admin menu inside the game | 🔜 next |

> Native code is never sent by servers: `.asi` / `.dll` mods work in **solo only**. Servers use Lua resources.

### Versions
- **`-Release`**: stable versions, offered as updates by the launcher.
- **`-Testing`**: test versions, published as **pre-releases** (never offered by the launcher's update check).
- Test builds in between are shared on our [Discord](https://discord.gg/RwxdJ8BHn7).

### Requirements
- Windows 10 or 11, 64-bit; an NVIDIA or AMD DirectX 12 graphics card with up-to-date drivers.
- Your own, legally obtained copy of the game (its files, with `game_scarlett_master.exe`).
- VI-MP: a Discord account.

### Install and update
1. Download **`VI-AIO-<version>-Release.exe`** (or `-Testing`) from [Releases](../../releases).
2. Run it. If SmartScreen shows "Windows protected your PC": **More info → Run anyway** (not code-signed).
3. Choose your game folder. The game files are only **moved** into a `Content` folder (nothing is copied, changed or deleted).
4. Choose shortcuts, **Install**, **Finish**.

**Updating** uses the same setup: run the new `VI-AIO-<version>` setup, it finds your install and updates it (settings kept). The launcher shows "Update available" when a new **Release** is out (it only reads the latest release tag on GitHub, nothing is sent).

```
<your game folder>\
  VI Launcher.exe
  Content\            your game files
  Content\App\        VI-SP.exe, VI-MP.exe (VI-MP's game), VI-MP-App.exe (VI-MP's menus), mp\ (VI-MP in game), runtimes
  Content\config\     launcher and VI-MP settings, favourites
  Content\mods\       solo mods (.asi)
  Content\cache\vi-mp\  files downloaded from servers, one folder per server
  Content\logs\       logs (when Logs or Debug is on)
  Server\             Launch Server.exe (VI-MP), server.cfg, resources\, loading\
```

> **First launch after an update:** shaders may be compiled again once (the loading screen shows the progress). The next launches are fast.

### Settings
In tabs (Display, Frame generation, Gameplay, Graphics, Advanced). Mode (Quality = Xbox Series X, Performance = Xbox Series S), frame rate, language (the launcher and the game), every graphics option of the game with a description, menu music volume, **Mods** (solo), **Debug** (a live log window and the performance panel in the game; **F9** changes the panel's size) and **Logs** (for troubleshooting).

### Mods (solo)
Put `.asi` mods in `Content\mods\` and turn **Mods** on in Settings. An example mod with its source is in [`mods-example/`](mods-example/). Mods are never loaded in multiplayer.

### Host a VI-MP server
- **On your PC**: **Host** in VI-MP, or run `Server\Launch Server.exe` and answer its questions (name, players, password, port, public or hidden).
- **On a dedicated machine** (no game needed): unzip `VI-MP-Dedicated-Server-<version>.zip` on any 64-bit Windows PC or Windows Server, then run `Start Server.bat`.
- Open the server's TCP port (30120 by default) in the firewall (and the router at home). Public servers appear in the server list by themselves.
- `server.cfg`: name, description, country, password, max players, arrival point (`spawn`), character (`player_model`, working models listed in the file), `ambient_peds`, `story`, loading picture / music / text, Discord link.
- Console: `help`, `status`, `kick`, `ban`, `unban`, `bans`, `start` / `stop` / `restart <resource>`. Bans by Discord account, IP and PC.

### Uninstall
**Windows Settings → Apps → VI Launcher → Uninstall**. It removes only what the setup installed and can move your game files back out of `Content`. Game files and saves are never deleted.

### Troubleshooting
- **"Game not found"**: `VI Launcher.exe` must sit next to `Content`, with `Content\game_scarlett_master.exe` inside.
- **The game does not start**: turn **Logs** (or **Debug**) on in Settings, launch again, then send `Content\logs\` on Discord.
- **VI-MP**: send `Content\logs\` and `Content\App\mp\mods\ScriptHookVI\ScriptHookVI.log`.
- **"Version mismatch"**: update VI-AIO (or the server) to the same version.

### Build from source
- Clone with the VI-MP sources (a submodule): `git clone --recursive https://github.com/elaaabozak/VI-AIO.git`.
- **Launcher, VI-MP, server, setup**: Visual Studio 2022 ("Desktop development with C++"), run `BUILD.bat`. Public build (no pictures): `cmake -S . -B build-public -DVI_PUBLIC=ON` then `cmake --build build-public --config Release`. `make-update.bat [Testing|Release]` builds the setup and the dedicated server zip into `release\`.
- **VI-SP**: Rust 1.98.1 MSVC (`vi-sp/rust-toolchain.toml`):
  ```
  cd vi-sp
  set LARP_BUILD=vi-sp-<version>
  cargo build --release -p vi-sp
  ```
  then copy `target\release\VI-SP.exe` to `Content\App\` (and as `Content\App\VI-MP.exe`).

### Credits and license
- **VI-SP** is a modified version of the [LarpCity runner](https://github.com/larpcity/larp) (GPL-3.0-or-later), forked from commit `df13626`; what changed is listed in [`vi-sp/NOTICE.md`](vi-sp/NOTICE.md). Credit and copyright of the runner belong to the LarpCity authors.
- VI-MP uses [ScriptHookVI](https://github.com/nanoeray/ScriptHookVI) (nanoeray, MIT) and [Lua 5.4](https://www.lua.org) (MIT). Native ids from nanoeray's ScriptHookVI, [VINet](https://github.com/Kassiter/VINet) and [VISE](https://github.com/letilav0/VISE) (MIT).
- Third-party runtimes in the release (`THIRD-PARTY.txt`): DirectX 12 Agility SDK, NVIDIA DLSS and Streamline, AMD FidelityFX, Discord Social SDK, Visual C++ runtime, LarpCity replacement shaders.
- This repository is distributed under the GNU GPL v3 (`LICENSE`).

---

### Community / Communauté / Сообщество
https://discord.gg/RwxdJ8BHn7

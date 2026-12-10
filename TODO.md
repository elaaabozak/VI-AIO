# TODO: multiplayer

## Next steps (paused 2026-12-10 while Theveny sleeps)

1. **Update Theveny's install:** once he has closed VI Launcher, run
   `release\Update\Private\VI-Update-1.1.1-private.exe --silent --dir "D:\Games\BozakVI"`.
   - Check that nothing from `D:\Games\BozakVI` is running first.
   - This also replaces his old 1.1.0 `VI-Uninstall.exe`.
   - 1.1.1 is ready to publish. Paths and SHA-256 are in `release\SHA256SUMS-1.1.1.txt`. Publishing is his job.
2. **Position-log test (branch `mp-sync`, in both repos):**
   1. Build the branch (`BUILD.bat`, then `cargo build --release -p vi-sp`).
   2. Copy `build\out\mp\` to `D:\Games\BozakVI\Content\bin\mp\`.
   3. Copy `vi-sp\target\release\VI-SP.exe` over both `Content\bin\VI-SP.exe` and
      `Content\bin\VI-MP Game.exe`, so the two stay identical and share their caches.
   4. Theveny: VI-MP → Héberger → Jouer, walk for 1–2 minutes, quit.
   5. Read `Content\bin\mp\mods\ScriptHookVI\ScriptHookVI.log`. Expect `title module vi-sp-image-...`,
      `VI-MP: hook ready`, then `VI-MP: player at x ... y ... z ...` every 5 s.
   6. If the game fails, send `Content\bin\mp\` to the Recycle Bin: solo and VI-MP go back to normal.
3. **Walking sync (step 3, branch `mp-sync`):**
   - Server, started: game connections (`Client::session/id/game`, `BroadcastGames`).
   - Still to do in the server: send `SESSION <token> <id>` after `WELCOME`; accept `GAME <token>` as
     the game's own connection; relay `POS` to the others as `POS <id> <name> ...`; send `GONE <id>`
     when a game connection closes.
   - VI-MP: pass `VI_MP_SERVER` and `VI_MP_SESSION` to the game.
   - VI-MP.asi: send its state at 20 Hz; draw the others: create a ped, place it with interpolation,
     give it a walk task. This needs native hashes we do not know yet (`CREATE_PED`,
     `REQUEST_MODEL`, task natives). Possible sources: the vimp design (GPL), nanoeray's trace mode,
     and vi-city/vi-scripthook's native prototypes (MIT, build 1.0.2.1). Do not copy Kerosene
     (CC BY-NC-SA) or 4PlayersCoop (no license).

## State

| Item | State | Where |
| --- | --- | --- |
| Dedicated server `Server\Launch Server.exe` | Done: TCP 30120, player list, chat, password, hidden/listed, `server.cfg` questions, `resources\` (listed only) | `vi-mp/server/server.cpp` |
| Join / Host / lobby / chat | Done, tested locally with two clients | `vi-mp/client/vimp_client.inc` |
| Discord login (FiveM style) | Done and tested end to end. Central auth service = a Launch Server with `discord.secret` (on Theveny's PC for now). Without a reachable service, players join without Discord (NOAUTH, local/LAN) | `vi-mp/docs/auth-service.md` |
| Server list | `servers.json` + pings, no example row; no master list yet | `LoadServers` |
| VI-MP display + Settings | Done: full screen / borderless / window, menus at the screen's DPI scale, all launcher settings (shared `launcher.ini`) | `ApplyMpDisplay`, `BuildRows` |
| Separate game program | Done: `Content\bin\VI-MP Game.exe` (same binary as VI-SP.exe, shared caches) | `RunnerPath`, `make-update.bat` |
| In-game layer | Branch `mp-sync`: ScriptHookVI (nanoeray, MIT) vendored in `vi-mp/shvi`, loaded only by VI-MP Game.exe; `VI-MP.asi` logs the position | `vi-mp/plugin/vimp_sync.cpp`, `mods.rs::load_multiplayer` |
| Players seeing each other in game | Not started (step 3 above) | `vi-mp/docs/player-sync-study.md` |
| Public auth service 24/7 | Not started (VPS) | `vi-mp/docs/auth-service.md` |

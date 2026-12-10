# TODO: multiplayer

## Next steps (paused 2026-12-10)

1. **Update the VI install:** once VI Launcher is closed, run
   `release\Update\Private\VI-Update-1.1.1-private.exe --silent --dir "D:\Games\BozakVI"`.
   - Check that nothing from `D:\Games\BozakVI` is running first.
   - This also replaces the old 1.1.0 `VI-Uninstall.exe`.
   - 1.1.1 is ready to publish. Paths and SHA-256 are in `release\SHA256SUMS-1.1.1.txt`. Publishing is done by VI.
2. **Position-log test (branch `mp-sync`, in both repos):**
   1. Build the branch (`BUILD.bat`, then `cargo build --release -p vi-sp`).
   2. Copy `build\out\mp\` to `D:\Games\BozakVI\Content\bin\mp\`.
   3. Copy `vi-sp\target\release\VI-SP.exe` over both `Content\bin\VI-SP.exe` and
      `Content\bin\VI-MP Game.exe`, so the two stay identical and share their caches.
   4. VI-MP → Héberger → Jouer, walk for 1–2 minutes, quit.
   5. Read `Content\bin\mp\mods\ScriptHookVI\ScriptHookVI.log`. Expect `title module vi-sp-image-...`,
      `VI-MP: hook ready`, then `VI-MP: player at x ... y ... z ...` every 5 s.
   6. If the game fails, send `Content\bin\mp\` to the Recycle Bin: solo and VI-MP go back to normal.
3. **Walking sync (step 3, branch `mp-sync`):**
   - Done (2026-12-10, not tested in game yet):
     - Server: `SESSION <token> <id>` after `WELCOME`; `GAME <token>` as the game's own connection
       (`GAMEOK <id>`, then the others' last `POS`); `POS` checked and relayed as `POS <id> <name> ...`;
       `GONE <id>` when a game connection closes; leaving the lobby closes that player's game.
     - VI-MP: passes `VI_MP_SERVER`, `VI_MP_SESSION` and `VI_MP_NAME` to the game.
     - VI-MP.asi: network thread, `POS x y z heading speed` at 20 Hz, reconnects; others kept in a
       buffer and interpolated 100 ms in the past; logged every 5 s (name, position, distance).
   - Test with two PCs (or two VI-MP on one PC with `--local`): both join, both press Play, walk, and read
     `ScriptHookVI.log`. Expect `VI-MP: connected to ... as player N`, `VI-MP: <name> is in the game`,
     then `VI-MP: <name> (id N) at x ... m from you` every 5 s.
   - Drawing the others (2026-12-10, not tested in game yet): each other player is a ped made with
     `VI_CREATE_PED_ASYNC` (`0x84FAC91ED5FE7B56`, the way VIMenu spawns a ped on this build: model,
     position, heading; the ped's handle shows at task + 0x28 once made), with your own character's
     model (or `ped_model=` in `mods\VI-MP\VI-MP.ini`), made a mission entity, invincible, no reactions,
     then moved with the game's walk/run/sprint animations (`TASK_GO_STRAIGHT_TO_COORD`, vimp's foot logic:
     a point 0.6 s ahead, gait by speed, catch-up, teleport past 3 m). `motion=glide` places them every frame
     instead; `draw_peds=0` turns drawing off.
     Hashes are built in (any can be overridden in `mods\ScriptHookVI\natives.ini`).
     Not in `CREATE_PED`: this build has no working `CREATE_PED` for scripts (ReVIved-MP's study);
     vimp uses larp's private `script_call` instead, which VI-SP does not have.
   - Next: jumps, cars (the owner sends position, rotation, speed; copies follow), then clock and weather
     from the host.

## State

| Item | State | Where |
| --- | --- | --- |
| Server resources (FiveM style) | Done 2026-12-10: Lua 5.4 per resource, fxmanifest.lua, FiveM's server API (events, commands, players, threads, json, convars), chat /commands, console (status, start/stop/restart, kick, say); example `basic` | `vi-mp/server/scripting.cpp`, `vi-mp/server/resources/README.md` |
| Loading screen | Done 2026-12-10: "12 345 / 19 200 pipelines" under the bar | `vi_loading.rs` |
| Dev build | `DEV-INSTALL.bat`: BUILD.bat + cargo + copy into D:\Games\BozakVI, log in dev-install.log | `DEV-INSTALL.bat` |
| Dedicated server `Server\Launch Server.exe` | Done: TCP 30120, player list, chat, password, hidden/listed, `server.cfg` questions, `resources\` (listed only) | `vi-mp/server/server.cpp` |
| Join / Host / lobby / chat | Done, tested locally with two clients | `vi-mp/client/vimp_client.inc` |
| Discord sign-in | 2026-12-10: no secret, no central service. VI-MP signs in at start (implicit grant, Initialisation screen, refuses without Discord, Discord picture); servers check the token with Discord; `bans.txt` + console `ban` | `vi-mp/docs/discord-and-server-list.md` |
| Server list | 2026-12-10: master list (`master = 1`, heartbeats checked with INFO) + recent servers (`servers.json`), live INFO | `vi-mp/docs/discord-and-server-list.md` |
| Launcher look | Square tiles kept; soft shadows, pink/purple glow and outline on the selected tile, accent bar, vignette, ping dots (2026-12-10) | `BoxShape`, `BoxLayer`, `DrawTile` |
| VI-MP display + Settings | Done: full screen / borderless / window, menus at the screen's DPI scale, all launcher settings (shared `launcher.ini`) | `ApplyMpDisplay`, `BuildRows` |
| Separate game program | Done: `Content\bin\VI-MP Game.exe` (same binary as VI-SP.exe, shared caches) | `RunnerPath`, `make-update.bat` |
| In-game layer | Branch `mp-sync`: ScriptHookVI (nanoeray, MIT) vendored in `vi-mp/shvi`, loaded only by VI-MP Game.exe; `VI-MP.asi` logs the position | `vi-mp/plugin/vimp_sync.cpp`, `mods.rs::load_multiplayer` |
| Players seeing each other in game | Positions synced (server relay + VI-MP.asi at 20 Hz); others drawn as peds that walk/run (`VI_CREATE_PED_ASYNC`, `TASK_GO_STRAIGHT_TO_COORD`), not tested yet (step 3 above) | `vi-mp/docs/player-sync-study.md` |
| Master list address | The VI team's PC for tests; a fixed public address later | `vi-mp/docs/discord-and-server-list.md` |

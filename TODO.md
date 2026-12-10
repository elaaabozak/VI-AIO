# TODO: multiplayer (paused after 1.1.0)

Solo (VI-SP) comes first; the multiplayer work stands as follows.

| Item | State | Where |
| --- | --- | --- |
| Dedicated server `Server\Launch Server.exe` | Done: TCP 30120, player list, chat, password, hidden/listed, first-run `server.cfg` questions, `resources\` + `ensure` lines (listed only, not loaded yet), VI-MP icon | `vi-mp/server/server.cpp`, `vi-mp/server/server.cfg.example` |
| Join a friend by IP (`password@ip:port`) | Done in VI-MP: lobby with players and chat, Play starts the game | `vi-mp/client/vimp_client.inc` (`NetConnect`, `OnNetLine`, `PaintLobby`) |
| Host from VI-MP | Done: starts `Server\Launch Server.exe --no-setup` hidden, joins 127.0.0.1:30120 (reads no port from `server.cfg` yet) | `MpButton` case 1 |
| Discord login (FiveM style) | Written, not tested with the real secret: the server exchanges the OAuth2 code (needs `Server\discord.secret`, git-ignored, one line) | `DiscordLogin` (client), `DiscordUser` (server) |
| Server list | Reads `servers.json` and pings; no master list yet (a public server only answers `INFO`) | `ServersJson`, `PingServer` |
| VI-MP full screen + its own Settings section | Done: full screen by default (drawn scaled, sharp), Settings > VI-MP: window, name, controls, music volume, language; then the game | `ApplyMpDisplay`, `BuildRows` |
| Prettier menus | Not started | |
| Players seeing each other in game | Not started (needs the game-side sync) | |
| VI-MP repository (MP client + server only, no releases) | Done: submodule `vi-mp/` (`server/`, `client/vimp_client.inc`) | github.com/elaaabozak/VI-MP |

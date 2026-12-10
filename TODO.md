# TODO: multiplayer (paused after 1.1.0)

Solo (VI-SP) comes first; the multiplayer work stands as follows.

| Item | State | Where |
| --- | --- | --- |
| Dedicated server `Server\Launch Server.exe` | Done: TCP 30120, player list, chat, password, hidden/listed, first-run `server.cfg` questions, `resources\` + `ensure` lines (listed only, not loaded yet), VI-MP icon | `src/server/server.cpp`, `src/server/server.cfg.example` |
| Join a friend by IP (`password@ip:port`) | Done in VI-MP: lobby with players and chat, Play starts the game | `src/launcher/launcher.cpp` (`NetConnect`, `OnNetLine`, `PaintLobby`) |
| Host from VI-MP | Done: starts `Server\Launch Server.exe --no-setup` hidden, joins 127.0.0.1:30120 (reads no port from `server.cfg` yet) | `MpButton` case 1 |
| Discord login (FiveM style) | Written, not tested with the real secret: the server exchanges the OAuth2 code (needs `Server\discord.secret`, git-ignored, one line) | `DiscordLogin` (client), `DiscordUser` (server) |
| Server list | Reads `servers.json` and pings; no master list yet (a public server only answers `INFO`) | `ServersJson`, `PingServer` |
| VI-MP full screen + its own Settings section | Not started | |
| Prettier menus | Not started | |
| Players seeing each other in game | Not started (needs the game-side sync) | |
| VI-MP repository (MP client + server only, no releases) | Not started: copy `src/server`, the VI-MP part of the launcher, README FR/EN | github.com/elaaabozak/VI-MP |

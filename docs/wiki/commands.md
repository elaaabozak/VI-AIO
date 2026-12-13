# VI-MP commands

Every command of the VI-MP server and of the resources that come with it.
In the game, type commands in the chat (**T**) with a `/` in front: `/stats`. In the server console, type them without `/`.

## Server

### Server console (`Launch Server.exe`)

Type these in the server's window, without `/`. `help` lists them all, plus the console commands of the running resources.

| Command | What it does |
|---|---|
| `help` | lists the console commands |
| `status` | players connected (`id`, name, address, in the game or in the lobby) |
| `say <text>` | a chat line for everyone, from "Console" |
| `kick <id or name> [reason]` | drops a player |
| `ban <id or Discord id> [reason]` | bans a player by Discord id, IP and PC (written to `bans.txt`); a connected player is dropped |
| `unban <Discord id or IP>` | removes every ban line with that Discord id or IP |
| `bans` | the ban list |
| `start <resource>` | starts a resource |
| `stop <resource>` | stops a resource |
| `restart <resource>` / `ensure <resource>` | restarts a resource (loads its files again) |
| `resources` / `refresh` | resources running and resources in the folder |
| `bot [walk\|run\|drive] [name]` | adds a test player beside a real one (walks, runs or drives in a circle) |
| `bot lag` | the next test players send in bursts (on / off) |
| `bot clear` | removes the test players |
| `quit` / `exit` | stops the server |

### Staff in the game

Staff are set by Discord id in `server.cfg`: `admins = id1, id2` (the whole admin menu) and `moderators = ...` (teleport, kick, ban).

| Key or command | What it does |
|---|---|
| **F1** | admin menu with sub-menus: Self (god mode, invisible, heal, kill yourself, fly, position), Players (teleport to, bring, heal, kill, notify, kick, ban), Vehicles, Weapons (admins), Server (clear vehicles, notify everyone, bans), Developer (aimed entity hash, coordinates) |
| **F2** | the admin console (command line) |
| **F1** / **Esc** / B / Circle | back, then closes the admin menu (**F9** / **Esc** close the console) |
| `/help` | the list below |
| `/players` | players with their id and distance |
| `/tp <id or name>` | teleports you to a player |
| `/car [model or number]` | spawns a vehicle (`/cars` lists them) |
| `/pos` | your position |
| `/fly` | fly mode on / off |
| `/clear` | removes the parked cars around you, for everyone |
| `/kick <id> [reason]`, `/ban <id> [reason]`, `/bans`, `/unban <Discord id or IP>` | same as the console commands |

### `server.cfg` keys

Read at each start of the server. Delete the file to answer the setup questions again.

| Key | What it sets |
|---|---|
| `name`, `description`, `motd`, `mode`, `country` | what the server list and joining players see |
| `port` (30120), `max_players`, `password`, `public` | connection; `public = 0` hides the server from the list |
| `spawn = x y z heading` | default arrival point (heading in radians); VI-MPSpawn replaces it when started |
| `player_model` | model for every player (empty: one per player) |
| `time_start = HH:MM`, `time_minute_ms = 2000` | time of day, the same for everyone; 2000 ms per game minute is the game's pace, 0 stops the clock |
| `ambient_peds = on/off` | the game's passers-by and traffic |
| `story = on/off` | missions, their map icons, random events, police |
| `block_scripts = name, name` | more game scripts to stop on every player |
| `discord_required = 1` | every player signs in with Discord (needed for bans and staff) |
| `admins`, `moderators` | staff Discord ids, comma separated |
| `loading_image`, `loading_music`, `loading_text`, `discord_link` | loading screen (picture, music, a line of text, Discord invite) |
| `master_list`, `master`, `master_port` | the server list this server reports to, or acts as |
| `ensure <resource>` | one line per resource to start |

### `VI-MP.ini` (each player's game, `Content\App\mp\mods\VI-MP\VI-MP.ini`)

`1` = on, `0` = off.

| Key | What it does |
|---|---|
| `draw_peds` | draws the other players |
| `interp_delay_ms` (200) | how far back other players are shown, for smooth movement |
| `motion`, `vehicle_rotation`, `ped_model` | how other players are moved and drawn |
| `hide_blips`, `blip_types_off`, `block_blip_natives` | the game's own map icons off |
| `hide_money` | the money display off |
| `hide_hud_parts` (`hud`) | parts of the game's HUD to hide (the minimap stays) |
| `block_phone` | the phone and its camera off |
| `no_slow_motion` | the game's slow motion (concentration) off |
| `no_speech` | passers-by and story speech off |
| `clear_radius` (1000) | how far parked cars are cleared at arrival |
| `sync_time` | follows the server's time of day |
| `server_health` | health 0-100 run by the server (the game's own health off) |
| `world_damage` | with `server_health`: falls, crashes, fire and water hurt too (sent to the server as a hit from the world) |
| `block_script_starts` | the game cannot start missions or other new scripts |
| `no_interactions` | vending machines, shops and the game's other interactions off |
| `no_quick_select` | holding D-pad down no longer opens the game's quick-select / landmarks mode (and its slow-down) |

## Resources

Start them with `ensure <name>` lines in `server.cfg` (all are in `server.cfg.example`).
A resource's keys can be changed in its `config.lua`.

### Keys in the game

| Key | What it does | Where to change it |
|---|---|---|
| **T** | open the chat line (Enter sends, Esc cancels, Up / Down: the lines you sent before, Ctrl+V pastes) | `VI-MPChat\config.lua`, `Config.OpenKey` |
| **Esc** / **Start** (Options) | VI-MP's full screen pause menu (when `VI-MPMaps` turns the game's off); the game's controls are off while it is open. Tabs **SESSION** (Resume, Friends, Disconnect, Return to desktop: Enter twice for these two; the server's map in the middle, drag it with the mouse, wheel zooms; the current server and the friends online on the right), **FRIENDS** (your friends list, those on this server first), **DISPLAY**, **FRAME GENERATION**, **GAMEPLAY**, **GRAPHICS**, **ADVANCED** (the launcher's game settings, saved in `settings-mp.ini`, Left / Right change a value), **KEYBOARD** (the game's key bindings like the launcher's Keyboard tab, saved in `controls.ini`: Enter then the new key) and **CONTROLS** (controller or keyboard: automatic, always controller, always keyboard and mouse; the controller button style). Q / E or L1 / R1 switch tabs, Esc goes back to SESSION then resumes | VI-MP itself |
| **M** | opens (or closes) the pause menu on SESSION, with the map in the middle (drag to move, wheel / + / - zoom, Home: you) | `VI-MPMaps\config.lua`, `Config.Key` |
| **F3** | open the free roam menu again (character, spawn point, vehicle, weapon, PLAY) | `VI-MPFreeroam\config.lua`, `Config.MenuKey` |
| **F5** | the vehicle menu, in a vehicle (repair, clean, dirt, paint and look, parts) | `VI-MPVehicle\config.lua`, `Config.MenuKey` |
| **F1** | the admin menu, staff only: Self (god mode, invisible, heal, kill yourself, fly mode, copy position), Players (teleport to, bring, heal, kill, notify, kick, ban), Vehicles, Weapons, Server (clear vehicles, notify everyone, bans), Developer (aimed entity hash, coordinates) | VI-MP itself |
| **F2** | the admin console (`/tp <id or name>`, `/car [model]`, `/players`, `/kick`, `/ban`, `/help`), staff only | VI-MP itself |

Every menu works with the keyboard, the mouse (click a row; moving over it chooses it) and an Xbox or PlayStation controller: D-pad to move, Left / Right to change a value, A / Cross to choose, B / Circle to go back, LB RB / L1 R1 for pages and tabs. In the chat line, typing `/` shows the matching commands: Tab completes, Up / Down choose.

### Chat commands (players)

| Command | Resource | What it does |
|---|---|---|
| `/players` | VI-MPServer | who is on the server, and who is in the game |
| `/me <action>` | VI-MPServer | an action line for everyone: `* Name waves` |
| `/roll [sides]` | VI-MPServer | a die for everyone to see (6 sides by default, 2 to 1000) |
| `/pos` | VI-MPServer | your position in the game (x, y, z) |
| `/stats [id]` | VI-MPHealth | kills and deaths (yours, or a player's) |
| `/heal [id] [hp]` | VI-MPHealth | full health for yourself (every 60 s, `Config.HealCommand` / `HealCooldown`); staff: any player |
| `/kill [id]` | VI-MPHealth | kill yourself (`Config.KillCommand`); staff: any player |
| `/vehicle` | VI-MPVehicle | opens the vehicle menu (same as F5) |
| `/repair` | VI-MPVehicle | repairs the vehicle you are in (cooldown `Config.RepairCooldown`) |
| `/dirt <0-15>` | VI-MPVehicle | how dirty your vehicle is (0 = clean) |
| `/clearchat` | VI-MPChat | empties your own chat |
| `/freeroam` | VI-MPFreeroam | opens the free roam menu (same as F3) |
| `/map` | VI-MPMaps | opens the pause menu with the server's map (same as M) |
| `/openchat` | VI-MPChat | opens the chat line (same as T) |

### Server console commands (from resources)

| Command | Resource | What it does |
|---|---|---|
| `announce <text>` | VI-MPServer | an announcement in everyone's chat |
| `clearchat` | VI-MPChat | empties everyone's chat |
| `heal <id> [hp]` | VI-MPHealth | sets a player's health (0 to 100, 100 by default; needs `server_health=1`) |
| `kill <id>` | VI-MPHealth | kills a player |

### What each resource's config sets

| Resource | `config.lua` |
|---|---|
| VI-MPServer | the welcome message, blocked words, the announce; stamina (`Config.Stamina`, `StaminaSeconds`, `StaminaRegenSeconds`, `StaminaResume`) |
| VI-MPChat | open key, lines shown, fade time, position, size, the commands' help (`Config.CommandHelp`) |
| VI-MPSpawn | `Config.Spawns`: one or several spawn points (name, x, y, z, heading in radians); `Config.OnRespawn` |
| VI-MPFreeroam | menu key, show at each spawn, vehicles and weapons lists, ammo, vehicle cooldown, characters, player icons |
| VI-MPHealth | health and stamina bars' position and size, full health at spawn, kill feed, kill window, `/heal` (`HealCommand`, `HealCooldown`), `/kill` (`KillCommand`), stamina defaults |
| VI-MPVehicle | menu key, who may use it (`Allowed`), repair cooldown, paints / looks (`Config.Presets`) and parts (`Config.Items`) by name or hash, position |
| VI-MPWeapons | damage by weapon kind (`Config.Kinds`), by weapon (`Config.Weapons`), unknown weapons, multiplier, debug |
| VI-MPBlips | `Config.Minimap` (true / false) and `Config.Blips` (name, x, y, z, sprite `BLIP_...`, scale, `mapIcon` for VI-MPMaps) |
| VI-MPMaps | the key, the game's pause menu off, the map picture and its calibration, players, names and icons on it, `.png` icons (`Config.Icons`, files in `icons\`), the spawn points' icon (`Config.SpawnIcon`), the zoom |
| VI-MPIcon | `logo.png` and its size, place and transparency |
| VI-MPGuard | the action (`kick`, `ban`, `log`), staff exempt and told, forbidden weapons (by spec, by kind) and vehicles (by model hash), strikes, hit distance and damage limits, top speed, chat spam limit, heartbeat |

For scripting your own resources: `vi-mp\server\resources\README.md`.

# VI-AIO

<img width="1408" height="704" alt="Aio" src="https://github.com/user-attachments/assets/9819fca5-61db-4605-ae31-c9264bf1431e" />


**Unofficial fan project. Not affiliated with, endorsed by or connected to Rockstar Games or Take-Two Interactive.**
No game files are included or linked here: you need your own, legally obtained copy of the game.

[![Discord](https://img.shields.io/badge/Discord-Join-5865F2?logo=discord&logoColor=white)](https://discord.gg/RwxdJ8BHn7)
![Version](https://img.shields.io/badge/version-1.2.1-e91e8c)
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
| Empty world: no passers-by, scenario peds, traffic, parked cars, police, missions, money | 🧪 testing |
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

## Français

### C'est quoi
**VI-AIO** est le pack tout-en-un : un seul setup pour le solo **et** le multijoueur, avec tout son code source dans ce dépôt.

| Partie | Rôle |
|---|---|
| **VI Launcher** | Le menu : Continuer / Nouvelle partie, Paramètres, Mods, mises à jour, VI-MP. 6 langues : français, anglais, russe, italien, espagnol, allemand. |
| **VI-SP** (solo) | Le lanceur du jeu, un [LarpCity](https://github.com/larpcity/larp) modifié (`vi-sp/`). Son propre écran de chargement pendant la compilation des shaders (progression, temps restant, musique), l'intro, puis directement le jeu. |
| **VI-MP** (multijoueur, *en test*) | Menus, connexion Discord, liste publique des serveurs, amis, synchro en jeu, serveur dédié. Code : [elaaabozak/VI-MP](https://github.com/elaaabozak/VI-MP) (`vi-mp/`). |

### VI-MP — multijoueur
**Menus** — Accueil, Profil, Serveurs, Amis, Paramètres.
- **Navigateur de serveurs** : liste publique, serveurs récents, favoris ; nom, description, drapeau du pays (drapeau blanc avec « ? » s'il n'est pas réglé), joueurs, ping, mode, ressources du serveur ; filtres et tri ; connexion directe par adresse.
- **Discord** : connexion au lancement de VI-MP (pas de bot ni de secret : chaque serveur demande lui-même à Discord qui joue), amis et où ils jouent, **rejoindre un ami** depuis la liste d'amis ou depuis Discord, Rich Presence.
- **Profil** : pseudo en jeu et image ; votre compte Discord affiché à part (non modifiable) ; **succès** (serveurs rejoints, heures de jeu, hébergement, amis).
- **Mode streamer** : masque votre nom, ID et photo Discord.
- **Paramètres** en onglets : VI-MP, Affichage, Génération d'images, Jeu, Graphismes, Avancé. Un seul réglage d'affichage et une seule langue pour VI-MP et le jeu.
- **Écran de chargement du serveur** : chaque serveur peut afficher sa propre image, sa musique et son texte pendant le téléchargement de ses fichiers.
- **Vérification de version** : client et serveur doivent avoir la même version et la même révision de synchro, sinon la connexion est refusée avec un message clair.

**En jeu**
| | État |
|---|---|
| Joueurs : positions, mouvements fluides, point d'arrivée, même personnage pour tous | ✅ marche, en amélioration |
| Sauvegarde du multi : sa propre sauvegarde générique, celle de l'histoire jamais touchée | ✅ |
| Monde vide : sans passants, PNJ de scénario, trafic, voitures garées, police, missions, argent | 🧪 en test |
| Véhicules : ceux des autres joueurs, véhicules garés, passagers | 🧪 en test |
| Combats : dégâts par le serveur, morts, respawn au point d'arrivée | 🧪 en test |
| Icônes de la carte et de la minimap masquées | 🧪 expérimental |
| Outils admin : **F1** joueurs, **F2** console (`/cars`, `/car`, `/tp`, `/kick`, `/ban`, `/bans`, `/unban`, `/clear`) | ✅ |
| Connexion perdue : un message avec un compte à rebours de 15 s, le jeu se ferme si le serveur ne revient pas | ✅ |
| PNJ partagés créés par le serveur, armes, dégâts des véhicules, menu admin dans le jeu | 🔜 ensuite |

> Les serveurs n'envoient jamais de code natif : les mods `.asi` / `.dll` marchent **en solo uniquement**. Les serveurs utilisent des ressources Lua.

### Versions
- **`-Release`** : versions stables, proposées en mise à jour par le launcher.
- **`-Testing`** : versions de test, publiées en **pré-release** (jamais proposées par le launcher).
- Les builds de test intermédiaires sont partagées sur notre [Discord](https://discord.gg/RwxdJ8BHn7).

### Configuration requise
- Windows 10 ou 11, 64 bits ; une carte graphique NVIDIA ou AMD DirectX 12 avec des pilotes à jour.
- Votre propre copie du jeu, obtenue légalement (avec `game_scarlett_master.exe`).
- VI-MP : un compte Discord.

### Installation et mise à jour
1. Téléchargez **`VI-AIO-<version>-Release.exe`** (ou `-Testing`) dans [Releases](../../releases).
2. Lancez-le. Si SmartScreen affiche « Windows a protégé votre ordinateur » : **Informations complémentaires → Exécuter quand même** (non signé).
3. Choisissez le dossier du jeu. Les fichiers du jeu sont seulement **déplacés** dans un dossier `Content` (rien n'est copié, modifié ni supprimé).
4. Choisissez les raccourcis, **Installer**, **Terminer**.

La **mise à jour** utilise le même setup : lancez le nouveau setup `VI-AIO-<version>`, il trouve votre installation et la met à jour (réglages conservés). Le launcher affiche « Mise à jour disponible » quand une nouvelle **Release** sort (il lit seulement le numéro de la dernière release sur GitHub, rien n'est envoyé).

> **Premier lancement après une mise à jour :** les shaders peuvent être recompilés une fois (l'écran de chargement affiche la progression). Les lancements suivants sont rapides.

### Paramètres
En onglets (Affichage, Génération d'images, Jeu, Graphismes, Avancé). Mode (Qualité = Xbox Series X, Performance = Xbox Series S), images par seconde, langue (le launcher et le jeu), toutes les options graphiques du jeu avec leur description, volume de la musique du menu, **Mods** (solo), **Debug** (une fenêtre de journal en direct et le panneau de performances en jeu ; **F9** change la taille du panneau) et **Logs** (pour le dépannage).

### Mods (solo)
Placez les mods `.asi` dans `Content\mods\` et activez **Mods** dans les Paramètres. Un exemple de mod avec son code est dans [`mods-example/`](mods-example/). Les mods ne sont jamais chargés en multijoueur.

### Héberger un serveur VI-MP
- **Sur votre PC** : **Héberger** dans VI-MP, ou lancez `Server\Launch Server.exe` et répondez aux questions (nom, joueurs, mot de passe, port, public ou caché).
- **Sur une machine dédiée** (sans le jeu) : décompressez `VI-MP-Dedicated-Server-<version>.zip` sur n'importe quel PC Windows 64 bits ou Windows Server, puis lancez `Start Server.bat`.
- Ouvrez le port TCP du serveur (30120 par défaut) dans le pare-feu (et la box à la maison). Les serveurs publics apparaissent seuls dans la liste.
- `server.cfg` : nom, description, pays, mot de passe, joueurs max, point d'arrivée (`spawn`), personnage (`player_model`, modèles qui marchent listés dans le fichier), `ambient_peds`, `story`, image / musique / texte de chargement, lien Discord.
- Console : `help`, `status`, `kick`, `ban`, `unban`, `bans`, `start` / `stop` / `restart <ressource>`. Bans par compte Discord, IP et PC.

### Désinstallation
**Paramètres Windows → Applications → VI Launcher → Désinstaller**. Seul ce que le setup a installé est retiré, et il peut ressortir vos fichiers du jeu de `Content`. Les fichiers du jeu et les sauvegardes ne sont jamais supprimés.

### Problèmes fréquents
- **« Jeu introuvable »** : `VI Launcher.exe` doit être à côté de `Content`, avec `Content\game_scarlett_master.exe` dedans.
- **Le jeu ne démarre pas** : activez **Logs** (ou **Debug**) dans les Paramètres, relancez, puis envoyez `Content\logs\` sur le Discord.
- **VI-MP** : envoyez `Content\logs\` et `Content\App\mp\mods\ScriptHookVI\ScriptHookVI.log`.
- **« Versions différentes »** : mettez VI-AIO (ou le serveur) à la même version.

### Compiler
Voir [Build from source](#build-from-source) (Visual Studio 2022 + Rust 1.98.1).

### Crédits et licence
- **VI-SP** est une version modifiée du [lanceur LarpCity](https://github.com/larpcity/larp) (GPL-3.0 ou ultérieure), à partir du commit `df13626` ; les changements sont listés dans [`vi-sp/NOTICE.md`](vi-sp/NOTICE.md). Le crédit et les droits du lanceur appartiennent aux auteurs de LarpCity.
- VI-MP utilise ScriptHookVI (nanoeray, MIT) et Lua 5.4 (MIT). Identifiants de fonctions du jeu issus de ScriptHookVI, VINet et VISE (MIT).
- Ce dépôt est distribué sous licence GNU GPL v3 (`LICENSE`).

---

## Русский

### Что это
**VI-AIO** — пакет «всё в одном»: один установщик для одиночной игры **и** мультиплеера, весь исходный код в этом репозитории.
- **VI Launcher**: меню (Продолжить / Новая игра, Настройки, моды, обновления, VI-MP), 6 языков.
- **VI-SP** (одиночная игра): раннер игры, модифицированный [LarpCity](https://github.com/larpcity/larp) (`vi-sp/`), со своим экраном загрузки во время компиляции шейдеров.
- **VI-MP** (мультиплеер, *тестируется*): вход через Discord, список публичных серверов, друзья и присоединение к другу, синхронизация игроков и транспорта, бои между игроками, выделенный сервер (в том числе без игры) с ресурсами на Lua.

### Версии
- **`-Release`** — стабильные версии, лаунчер предлагает их как обновления.
- **`-Testing`** — тестовые версии (pre-release), лаунчер их не предлагает.

### Установка и обновление
1. Скачайте **`VI-AIO-<версия>-Release.exe`** (или `-Testing`) в [Releases](../../releases).
2. Запустите. Если SmartScreen пишет «Windows защитила ваш компьютер»: **Подробнее → Выполнить в любом случае**.
3. Выберите папку с игрой: файлы игры только **перемещаются** в папку `Content`.
4. Выберите ярлыки, **Установить**, **Готово**.

Для обновления запустите новый установщик: он найдёт установку и обновит её. Нужна ваша собственная, легально полученная копия игры. Помощь: Discord ниже.

---

### Community / Communauté / Сообщество
https://discord.gg/RwxdJ8BHn7

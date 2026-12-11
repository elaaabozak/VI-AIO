# VI-AIO

<img width="1408" height="704" alt="Aio" src="https://github.com/user-attachments/assets/d03e5970-24df-4477-8da6-d5ef2d30d0af" />


<img width="1211" height="723" alt="Screenshot 2026-12-10 122858" src="https://github.com/user-attachments/assets/269bfc15-23f8-4075-aae2-6cd2899bd7b1" />

**Unofficial fan project. Not affiliated with, endorsed by or connected to Rockstar Games or Take-Two Interactive.**
No game files are included or linked here: you need your own, legally obtained copy of the game.

[![Discord](https://img.shields.io/badge/Discord-Join-5865F2?logo=discord&logoColor=white)](https://discord.gg/RwxdJ8BHn7)

[English](#english) · [Français](#français) · [Русский](#русский)

<img width="1280" height="640" alt="social-vi-sp" src="https://github.com/user-attachments/assets/09b0a18b-9042-431b-9d99-9a5ee4e6238d" />
<img width="1280" height="640" alt="social-vi-mp" src="https://github.com/user-attachments/assets/e1ca2db7-fc40-407c-8d83-721f40c7ff96" />

<img width="1914" height="1077" alt="Screenshot 2026-12-11 002648" src="https://github.com/user-attachments/assets/638bd034-ad6b-4493-a773-58477f05d8d8" />
<img width="2104" height="1053" alt="Screenshot 2026-12-10 235103" src="https://github.com/user-attachments/assets/23ac77b3-9c63-400e-a7d6-9b50cd64607c" />
<img width="1214" height="714" alt="Screenshot 2026-12-10 212719" src="https://github.com/user-attachments/assets/0057721a-22ec-4364-ba2d-34817e12f86e" />
<img width="2559" height="1439" alt="Screenshot 2026-12-10 211811" src="https://github.com/user-attachments/assets/0da66db8-2924-4cab-b06f-ea5561ea0888" />
<img width="1906" height="1075" alt="Screenshot 2026-12-11 013950" src="https://github.com/user-attachments/assets/df8ca7b5-940a-4969-b234-db16326a4998" />


---

## English

### What it is
**VI-AIO** is the all-in-one package: one installer for solo **and** multiplayer, with its full source code in this repository.
- **VI Launcher**: the menu (Continue / New game, Settings, updates, VI-MP), in English, French and Russian.
- **VI-SP** (solo): the game runner, a modified [LarpCity](https://github.com/larpcity/larp) (`vi-sp/`). It shows its own loading screen while shaders compile (pipelines done / total, time left, music), plays the intro, then passes the PLAYER / profile screens for you.
- **VI-MP** (multiplayer, *in testing*, source in [elaaabozak/VI-MP](https://github.com/elaaabozak/VI-MP), `vi-mp/`):
  - Menu: Profile, Servers, Friends, Lobby, Settings.
  - Discord sign-in when VI-MP starts (no bot, no secret: each server asks Discord itself who is playing). VI-MP starts only from VI Launcher.
  - Public server list (servers announce themselves to the master list) and recent servers, with live players, ping and mode.
  - Friends: add players from a lobby, see where they play, join them.
  - Dedicated server `Server\Launch Server.exe`: anyone can host, Lua resources, bans by Discord account + IP + PC.
  - In game (being tested): player positions are synced, other players appear and walk.

### Versions
- **`-Release`**: stable versions. The launcher offers them as updates.
- **`-Testing`**: test versions, published as **pre-releases** (never offered by the launcher's update check). We stay in testing until multiplayer is stable.

### Requirements
- Windows 10 or 11, 64-bit, an NVIDIA or AMD DirectX 12 graphics card with up-to-date drivers.
- Your own, legally obtained copy of the game (its files, with `game_scarlett_master.exe`).
- VI-MP: a Discord account.

### Install
1. Download **`VI-AIO-<version>-Release.exe`** (or `-Testing`) from [Releases](../../releases).
2. Run it. If SmartScreen shows "Windows protected your PC": **More info → Run anyway** (not code-signed).
3. Choose your game folder. The game files are only **moved** into a `Content` folder (nothing is copied, changed or deleted).
4. Choose shortcuts, **Install**, **Finish**.

```
<your game folder>\
  VI Launcher.exe   VI-MP.exe   README.txt   VI-Uninstall.exe
  Content\          <- your game files
  Content\bin\      <- VI-SP.exe, VI-MP.exe (VI-MP's game), mp\ (VI-MP in game), DLLs, D3D12, dlss, fsr, Streamline, shader-replace
  Server\           <- Launch Server.exe (VI-MP), server.cfg.example, resources\
```

### Update
Already installed? Download **`VI-AIO-Update-<version>-Release.exe`** (or `-Testing`) and run it: it finds your install and updates it. The launcher shows "Update available" when a new **Release** is out (it only reads the latest release tag on GitHub, nothing is sent).

> **First launch after an update:** the shaders may be compiled again once (the loading screen shows the progress and time left). The next launches are fast.

### Settings
Mode (Quality = Xbox Series X, Performance = Xbox Series S), frame rate, player name, language (English / French / Russian), every graphics option of the game's `settings.ini` with a description, benchmark, and **Logs** (off by default, turn on only for troubleshooting).

### Host a VI-MP server
Run `Server\Launch Server.exe` and answer its questions (name, players, password, port, public or hidden). Open its TCP port (30120 by default) in your router and firewall for players on the Internet. Console: `help`, `status`, `kick`, `ban`, `unban`, `bans`, `start` / `stop` / `restart <resource>`. Details: [`vi-mp/docs/discord-and-server-list.md`](https://github.com/elaaabozak/VI-MP/blob/main/docs/discord-and-server-list.md).

### Uninstall
**Windows Settings → Apps → VI Launcher → Uninstall** (or `VI-Uninstall.exe`). It removes only what the setup installed and can move your game files back out of `Content`. Game files and saves are never deleted.

### Troubleshooting
- **"Game not found"**: `VI Launcher.exe` must sit next to `Content`, with `Content\game_scarlett_master.exe` inside.
- **The game does not start**: turn **Logs** on in Settings, launch again, then send `Content\logs\` on Discord.
- **VI-MP stays on "Initialisation"**: allow VI-MP in the Discord page your browser opened, then come back.

### Build from source
- Clone with the VI-MP sources (a submodule, [elaaabozak/VI-MP](https://github.com/elaaabozak/VI-MP)): `git clone --recursive https://github.com/elaaabozak/VI-SP.git`.
- **Launcher, VI-MP, server, setup**: Visual Studio 2022 ("Desktop development with C++"), run `BUILD.bat`. Public build (no pictures): `cmake -S . -B build-public -DVI_PUBLIC=ON` then `cmake --build build-public --config Release`. `make-update.bat [Testing|Release]` builds the VI-AIO installers into `release\Setup` and `release\Update`.
- **VI-SP**: Rust 1.98.1 MSVC (`vi-sp/rust-toolchain.toml`):
  ```
  cd vi-sp
  set LARP_BUILD=vi-sp-<version>
  cargo build --release -p vi-sp
  ```
  then copy `target\release\VI-SP.exe` to `Content\bin\` (and as `Content\bin\VI-MP.exe`).

### Credits and license
- **VI-SP** is a modified version of the [LarpCity runner](https://github.com/larpcity/larp) (GPL-3.0-or-later), forked from commit `df13626`; what changed is listed in [`vi-sp/NOTICE.md`](vi-sp/NOTICE.md). Credit and copyright of the runner belong to the LarpCity authors.
- VI-MP uses [ScriptHookVI](https://github.com/nanoeray) (nanoeray, MIT) and [Lua 5.4](https://www.lua.org) (MIT).
- Third-party runtimes in the release (`Content\bin\THIRD-PARTY.txt`): DirectX 12 Agility SDK, NVIDIA DLSS and Streamline, AMD FidelityFX, Visual C++ runtime, LarpCity replacement shaders.
- This repository is distributed under the GNU GPL v3 (`LICENSE`).

---

## Français

### C'est quoi
**VI-AIO** est le pack tout-en-un : un seul installateur pour le solo **et** le multijoueur, avec tout son code source dans ce dépôt.
- **VI Launcher** : le menu (Continuer / Nouvelle partie, Paramètres, mises à jour, VI-MP), en français, anglais et russe.
- **VI-SP** (solo) : le lanceur du jeu, un [LarpCity](https://github.com/larpcity/larp) modifié (`vi-sp/`). Il affiche son propre écran de chargement pendant la compilation des shaders (pipelines faits / total, temps restant, musique), lance l'intro, puis passe les écrans PLAYER / profil à ta place.
- **VI-MP** (multijoueur, *en test*, code dans [elaaabozak/VI-MP](https://github.com/elaaabozak/VI-MP), `vi-mp/`) :
  - menu : Profil, Serveurs, Amis, Salon, Paramètres ;
  - connexion Discord au lancement de VI-MP (pas de bot ni de secret : chaque serveur demande lui-même à Discord qui joue). VI-MP se lance seulement depuis VI Launcher ;
  - liste des serveurs publics (les serveurs se signalent eux-mêmes à la liste maître) et serveurs récents, avec joueurs, ping et mode en direct ;
  - amis : ajoute des joueurs depuis un salon, vois où ils jouent, rejoins-les ;
  - serveur dédié `Server\Launch Server.exe` : tout le monde peut héberger, ressources Lua, bans par compte Discord + IP + PC ;
  - en jeu (en test) : les positions des joueurs sont synchronisées, les autres joueurs apparaissent et marchent.

### Versions
- **`-Release`** : versions stables, proposées en mise à jour par le launcher.
- **`-Testing`** : versions de test, publiées en **pré-release** (jamais proposées par le launcher). On reste en test tant que le multijoueur n'est pas stable.

### Configuration requise
- Windows 10 ou 11, 64 bits, une carte graphique NVIDIA ou AMD DirectX 12 avec des pilotes à jour.
- Ta propre copie du jeu, obtenue légalement (avec `game_scarlett_master.exe`).
- VI-MP : un compte Discord.

### Installation
1. Télécharge **`VI-AIO-<version>-Release.exe`** (ou `-Testing`) dans [Releases](../../releases).
2. Lance-le. Si SmartScreen affiche « Windows a protégé votre ordinateur » : **Informations complémentaires → Exécuter quand même** (non signé).
3. Choisis le dossier du jeu. Les fichiers du jeu sont seulement **déplacés** dans un dossier `Content` (rien n'est copié, modifié ni supprimé).
4. Choisis les raccourcis, **Installer**, **Terminer**.

### Mise à jour
Déjà installé ? Télécharge **`VI-AIO-Update-<version>-Release.exe`** (ou `-Testing`) et lance-le : il trouve ton installation et la met à jour. Le launcher affiche « Mise à jour dispo » quand une nouvelle **Release** sort (il lit seulement le numéro de la dernière release sur GitHub, rien n'est envoyé).

> **Premier lancement après une mise à jour :** les shaders peuvent être recompilés une fois (l'écran de chargement affiche la progression et le temps restant). Les lancements suivants sont rapides.

### Paramètres
Mode (Qualité = Xbox Series X, Performance = Xbox Series S), images par seconde, nom du joueur, langue (français / anglais / russe), toutes les options graphiques du `settings.ini` du jeu avec leur description, benchmark, et **Logs** (désactivé par défaut, à activer seulement pour un dépannage).

### Héberger un serveur VI-MP
Lance `Server\Launch Server.exe` et réponds aux questions (nom, joueurs, mot de passe, port, public ou caché). Ouvre son port TCP (30120 par défaut) dans ta box et ton pare-feu pour les joueurs sur Internet. Console : `help`, `status`, `kick`, `ban`, `unban`, `bans`, `start` / `stop` / `restart <ressource>`.

### Désinstallation
**Paramètres Windows → Applications → VI Launcher → Désinstaller** (ou `VI-Uninstall.exe`). Seul ce que l'installateur a mis est retiré, et il peut ressortir tes fichiers du jeu de `Content`. Les fichiers du jeu et les sauvegardes ne sont jamais supprimés.

### Problèmes fréquents
- **« Jeu introuvable »** : `VI Launcher.exe` doit être à côté de `Content`, avec `Content\game_scarlett_master.exe` dedans.
- **Le jeu ne démarre pas** : active **Logs** dans les Paramètres, relance, puis envoie `Content\logs\` sur le Discord.
- **VI-MP reste sur « Initialisation »** : autorise VI-MP sur la page Discord ouverte dans ton navigateur, puis reviens.

### Compiler
Voir [Build from source](#build-from-source) (Visual Studio 2022 + Rust 1.98.1).

### Crédits et licence
- **VI-SP** est une version modifiée du [lanceur LarpCity](https://github.com/larpcity/larp) (GPL-3.0 ou ultérieure), à partir du commit `df13626` ; les changements sont listés dans [`vi-sp/NOTICE.md`](vi-sp/NOTICE.md). Le crédit et les droits du lanceur appartiennent aux auteurs de LarpCity.
- VI-MP utilise ScriptHookVI (nanoeray, MIT) et Lua 5.4 (MIT).
- Ce dépôt est distribué sous licence GNU GPL v3 (`LICENSE`).

---

## Русский

### Что это
**VI-AIO** — пакет «всё в одном»: один установщик для одиночной игры **и** мультиплеера, весь исходный код в этом репозитории.
- **VI Launcher**: меню (Продолжить / Новая игра, Настройки, обновления, VI-MP) на русском, английском и французском.
- **VI-SP** (одиночная игра): раннер игры, модифицированный [LarpCity](https://github.com/larpcity/larp) (`vi-sp/`), со своим экраном загрузки во время компиляции шейдеров.
- **VI-MP** (мультиплеер, *тестируется*): меню, вход через Discord, список публичных серверов, друзья, выделенный сервер `Server\Launch Server.exe` с ресурсами на Lua и банами по Discord + IP + ПК.

### Версии
- **`-Release`** — стабильные версии, лаунчер предлагает их как обновления.
- **`-Testing`** — тестовые версии (pre-release), лаунчер их не предлагает. Мы остаёмся в тестовом режиме, пока мультиплеер не станет стабильным.

### Установка
1. Скачайте **`VI-AIO-<версия>-Release.exe`** (или `-Testing`) в [Releases](../../releases).
2. Запустите. Если SmartScreen пишет «Windows защитила ваш компьютер»: **Подробнее → Выполнить в любом случае**.
3. Выберите папку с игрой: файлы игры только **перемещаются** в папку `Content`.
4. Выберите ярлыки, **Установить**, **Готово**.

Обновление: **`VI-AIO-Update-<версия>-Release.exe`** (или `-Testing`). Нужна ваша собственная, легально полученная копия игры. Помощь: Discord ниже.

---

### Community / Communauté / Сообщество
https://discord.gg/RwxdJ8BHn7

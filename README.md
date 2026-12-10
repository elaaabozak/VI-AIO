# VI-SP

<img width="1211" height="723" alt="Screenshot 2026-12-10 122858" src="https://github.com/user-attachments/assets/269bfc15-23f8-4075-aae2-6cd2899bd7b1" />


**Unofficial fan project. Not affiliated with, endorsed by or connected to Rockstar Games or Take-Two Interactive.**
No game files are included or linked here: you need your own, legally obtained copy of the game.

[![Discord](https://img.shields.io/badge/Discord-Join-5865F2?logo=discord&logoColor=white)](https://discord.gg/RwxdJ8BHn7)

[English](#english) · [Français](#français)

---

## English

### What it is
An all-in-one package, with its full source code in this repository:
- **VI Launcher**: the menu (Continue / New game, Settings, updates, VI-MP).
- **VI-SP** (solo): the game runner, a modified [LarpCity](https://github.com/larpcity/larp) (`vi-sp/`). It shows its own loading screen while shaders compile (progress, time left, music), plays the intro, then passes the PLAYER / profile screens for you.
- **VI-MP** (multiplayer, *in development*): server browser, Join / Host, and the dedicated server `Server\Launch Server.exe` (a `server.cfg` is created on first run: players, password, resources...).

### Requirements
- Windows 10 or 11, 64-bit, an NVIDIA or AMD DirectX 12 graphics card with up-to-date drivers.
- Your own, legally obtained copy of the game (its files, with `game_scarlett_master.exe`).

### Install
1. Download **`VI-Setup-<version>-public.exe`** from [Releases](../../releases).
2. Run it. If SmartScreen shows "Windows protected your PC": **More info → Run anyway** (not code-signed).
3. Choose your game folder. The game files are only **moved** into a `Content` folder (nothing is copied, changed or deleted).
4. Choose shortcuts, **Install**, **Finish**.

```
<your game folder>\
  VI Launcher.exe   VI-MP.exe   README.txt   VI-Uninstall.exe
  Content\          <- your game files
  Content\bin\      <- VI-SP.exe, its license, DLLs, D3D12, dlss, fsr, Streamline, shader-replace
  Server\           <- Launch Server.exe (VI-MP), server.cfg.example
```

### Update
Already installed? Download **`VI-Update-<version>-public.exe`** and run it: it finds your install and updates it. The launcher shows "Update available" when a new release is out (it only reads the latest release tag on GitHub, nothing is sent).

> **First launch after an update to 1.1.x:** the shaders are compiled again once (the loading screen shows the progress and time left). The next launches are fast.

### Settings
Mode (Quality = Xbox Series X, Performance = Xbox Series S), frame rate, player name, language (English/French), every graphics option of the game's `settings.ini` with a description, and **Logs** (off by default, turn on only for troubleshooting).

### Uninstall
**Windows Settings → Apps → VI Launcher → Uninstall** (or `VI-Uninstall.exe`). It removes only what the setup installed and can move your game files back out of `Content`. Game files and saves are never deleted.

### Troubleshooting
- **"Game not found"**: `VI Launcher.exe` must sit next to `Content`, with `Content\game_scarlett_master.exe` inside.
- **The game does not start**: turn **Logs** on in Settings, launch again, then send `Content\logs\` on Discord.

### Build from source
- Clone with the VI-MP sources (a submodule, [elaaabozak/VI-MP](https://github.com/elaaabozak/VI-MP)): `git clone --recursive https://github.com/elaaabozak/VI-SP.git`.
- **Launcher, setup, server**: Visual Studio 2022 ("Desktop development with C++"), run `BUILD.bat`. Public build (no pictures): `cmake -S . -B build-public -DVI_PUBLIC=ON` then `cmake --build build-public --config Release`. `make-update.bat` builds everything into `release\Setup` and `release\Update`.
- **VI-SP**: Rust 1.98.1 MSVC (`vi-sp/rust-toolchain.toml`):
  ```
  cd vi-sp
  set LARP_BUILD=vi-sp-<version>
  cargo build --release -p vi-sp
  ```
  then copy `target\release\VI-SP.exe` to `Content\bin\`.

### Credits and license
- **VI-SP** is a modified version of the [LarpCity runner](https://github.com/larpcity/larp) (GPL-3.0-or-later), forked from commit `df13626`; what changed is listed in [`vi-sp/NOTICE.md`](vi-sp/NOTICE.md). Credit and copyright of the runner belong to the LarpCity authors.
- Third-party runtimes in the release (`Content\bin\THIRD-PARTY.txt`): DirectX 12 Agility SDK, NVIDIA DLSS and Streamline, AMD FidelityFX, Visual C++ runtime, LarpCity replacement shaders.
- This repository is distributed under the GNU GPL v3 (`LICENSE`).

---

## Français

### C'est quoi
Un pack tout-en-un, avec tout son code source dans ce dépôt :
- **VI Launcher** : le menu (Continuer / Nouvelle partie, Paramètres, mises à jour, VI-MP).
- **VI-SP** (solo) : le lanceur du jeu, un [LarpCity](https://github.com/larpcity/larp) modifié (`vi-sp/`). Il affiche son propre écran de chargement pendant la compilation des shaders (progression, temps restant, musique), lance l'intro, puis passe les écrans PLAYER / profil à ta place.
- **VI-MP** (multijoueur, *en développement*) : liste des serveurs, Rejoindre / Héberger, et le serveur dédié `Server\Launch Server.exe` (un `server.cfg` est créé au premier lancement : joueurs, mot de passe, ressources...).

### Configuration requise
- Windows 10 ou 11, 64 bits, une carte graphique NVIDIA ou AMD DirectX 12 avec des pilotes à jour.
- Ta propre copie du jeu, obtenue légalement (avec `game_scarlett_master.exe`).

### Installation
1. Télécharge **`VI-Setup-<version>-public.exe`** dans [Releases](../../releases).
2. Lance-le. Si SmartScreen affiche « Windows a protégé votre ordinateur » : **Informations complémentaires → Exécuter quand même** (non signé).
3. Choisis le dossier du jeu. Les fichiers du jeu sont seulement **déplacés** dans un dossier `Content` (rien n'est copié, modifié ni supprimé).
4. Choisis les raccourcis, **Installer**, **Terminer**.

### Mise à jour
Déjà installé ? Télécharge **`VI-Update-<version>-public.exe`** et lance-le : il trouve ton installation et la met à jour. Le launcher affiche « Mise à jour dispo » quand une nouvelle version sort (il lit seulement le numéro de la dernière release sur GitHub, rien n'est envoyé).

> **Premier lancement après la mise à jour 1.1.x :** les shaders sont recompilés une fois (l'écran de chargement affiche la progression et le temps restant). Les lancements suivants sont rapides.

### Paramètres
Mode (Qualité = Xbox Series X, Performance = Xbox Series S), images par seconde, nom du joueur, langue, toutes les options graphiques du `settings.ini` du jeu avec leur description, et **Logs** (désactivé par défaut, à activer seulement pour un dépannage).

### Désinstallation
**Paramètres Windows → Applications → VI Launcher → Désinstaller** (ou `VI-Uninstall.exe`). Seul ce que l'installateur a mis est retiré, et il peut ressortir tes fichiers du jeu de `Content`. Les fichiers du jeu et les sauvegardes ne sont jamais supprimés.

### Problèmes fréquents
- **« Jeu introuvable »** : `VI Launcher.exe` doit être à côté de `Content`, avec `Content\game_scarlett_master.exe` dedans.
- **Le jeu ne démarre pas** : active **Logs** dans les Paramètres, relance, puis envoie `Content\logs\` sur le Discord.

### Compiler
Voir [Build from source](#build-from-source) (Visual Studio 2022 + Rust 1.98.1).

### Crédits et licence
- **VI-SP** est une version modifiée du [lanceur LarpCity](https://github.com/larpcity/larp) (GPL-3.0 ou ultérieure), à partir du commit `df13626` ; les changements sont listés dans [`vi-sp/NOTICE.md`](vi-sp/NOTICE.md). Le crédit et les droits du lanceur appartiennent aux auteurs de LarpCity.
- Ce dépôt est distribué sous licence GNU GPL v3 (`LICENSE`).

### Communauté / Community
https://discord.gg/RwxdJ8BHn7

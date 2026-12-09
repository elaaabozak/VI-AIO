# VI Launcher

![VI Launcher](docs/screenshot-1.0.3.png)

**Unofficial fan project. Not affiliated with, endorsed by or connected to Rockstar Games or Take-Two Interactive.**
No game files are included or linked here: you need your own, legally obtained copy of the game.

[![Discord](https://img.shields.io/badge/Discord-Join-5865F2?logo=discord&logoColor=white)](https://discord.gg/nRYZYmhGqx)

[English](#english) · [Français](#français)

---

## English

### Requirements
- Windows 10 or 11, 64-bit.
- An NVIDIA or AMD graphics card with up-to-date drivers (DirectX 12).
- Your own, legally obtained copy of the game (its files, with `game_scarlett_master.exe`).
- Microsoft Visual C++ runtime: included (`msvcp140.dll`, `vcruntime140*.dll`); if Windows still asks, install the "Visual C++ Redistributable x64" from Microsoft.

### Install (recommended)
1. Download **`VI-Setup-v1.0.exe`** from the [Releases](../../releases) page.
2. Run it. If Windows SmartScreen shows "Windows protected your PC", click **More info → Run anyway** (the setup is not code-signed).
3. **Choose your game folder**: the folder where your game's files are (`game_scarlett_master.exe` inside).
4. The setup lists the game files it will put into a `Content` folder there. They are only **moved** (renamed on the same disk): nothing is copied, changed or deleted. Confirm.
5. Choose the shortcuts (desktop, Start menu), click **Install**, then **Finish** (optionally launching VI Launcher).

Result:
```
<your game folder>\
  VI Launcher.exe   VI-MP.exe   README.txt   VI-Uninstall.exe
  Content\          <- your game files
  Content\bin\      <- IVGame.exe, its license, DLLs, D3D12, dlss, fsr, Streamline, shader-replace
```

### Use
- **VI Launcher.exe**: Continue (or New game when there is no save yet), Discord, VI-MP, Settings. When a newer release is published here, the launcher shows an "Update available" banner (it only reads the latest release tag from GitHub, nothing is sent). Mouse, keyboard (arrows, Enter, Esc) or Xbox pad.
- **Settings**: Mode (Quality = Xbox Series X settings, Performance = Xbox Series S), frame rate 30/40/60, player name, language (English/French), and every graphics option of the game's `settings.ini`, each with a description. Changes are saved at once.
- **Play**: the launcher starts the game, covers the shader loading, then shows **Play** with your key (Enter, Xbox A or PlayStation Cross).
- **VI-MP** *(in development)*: server browser, Join and Host. Playing together is not there yet.

### Uninstall
Windows **Settings → Apps → Installed apps → VI Launcher → Uninstall** (or run `VI-Uninstall.exe`). It removes only what the setup installed, and can move your game files back out of `Content`. Your game files and saves are never deleted.

### Manual install (zip)
Download **`VI-Launcher-v1.0-FULL.zip`**, put your game files in a `Content` folder, and unzip next to it (so you get `VI Launcher.exe` beside `Content`).

### Troubleshooting
- **"Game not found"**: `VI Launcher.exe` must be in the folder that holds `Content`, and `Content\game_scarlett_master.exe` must exist.
- **SmartScreen warning**: **More info → Run anyway**.
- **"Could not move ... into Content"** in the setup: close the game and any program using its files, then run the setup again (nothing was changed: the setup puts everything back).
- **The game does not start**: check `Content\logs\play.log`.

### Build from source
- Launcher: Visual Studio 2022 ("Desktop development with C++"), double-click `BUILD.bat`. Your own pictures can go in `assets/` (not in this repository, see `assets/README.txt`). Public build without any picture (only our own music): `cmake -S . -B build-public -DVI_PUBLIC=ON` then `cmake --build build-public --config Release`.
- Setup: `cmake -S installer -B build-setup -DVI_PAYLOAD=<release folder>`, then build `vi_uninstall`, then `vi_setup`.
- IVGame (the exact source of the `IVGame.exe` we distribute): upstream [larpcity/larp](https://github.com/larpcity/larp) tag `v1.3.0`, commit `f2d29fea48a920b608c2e750d25ebfe06e0288c2`, plus `vendor/ivgame.patch` (3 files: window title, F9, F10). Rust toolchain from the repository's `rust-toolchain.toml` (1.98.1, MSVC):
  ```
  git clone --branch v1.3.0 https://github.com/larpcity/larp.git
  cd larp
  git checkout f2d29fea48a920b608c2e750d25ebfe06e0288c2
  git apply ../vendor/ivgame.patch
  set LARP_BUILD=v1.3.0-vi
  cargo build --release -p larp
  ```
  then copy `target\release\larp.exe` to `Content\bin\IVGame.exe`.

### Community
News, help and feedback on our Discord: https://discord.gg/nRYZYmhGqx

### Credits and license
- **IVGame** is the [LarpCity runner](https://github.com/larpcity/larp) v1.3.0 (GPL-3.0) with `vendor/ivgame.patch` (window titled "VI", F9/F10 overlays off). Credit and copyright of the runner belong to the LarpCity authors.
- Third-party runtimes in the release (`Content\bin\THIRD-PARTY.txt`): Microsoft DirectX 12 Agility SDK, NVIDIA DLSS and Streamline, AMD FidelityFX, Microsoft Visual C++ runtime, LarpCity replacement shaders.
- This repository is distributed under the GNU GPL v3 (`vendor/LICENSE-GPL-3.0.txt`).

---

## Français

### Configuration requise
- Windows 10 ou 11, 64 bits.
- Une carte graphique NVIDIA ou AMD avec des pilotes à jour (DirectX 12).
- Ta propre copie du jeu, obtenue légalement (ses fichiers, avec `game_scarlett_master.exe`).
- Runtime Microsoft Visual C++ : inclus ; si Windows le demande quand même, installe le « Visual C++ Redistributable x64 » de Microsoft.

### Installation (conseillée)
1. Télécharge **`VI-Setup-v1.0.exe`** dans la page [Releases](../../releases).
2. Lance-le. Si Windows SmartScreen affiche « Windows a protégé votre ordinateur », clique **Informations complémentaires → Exécuter quand même** (l'installateur n'est pas signé).
3. **Choisis le dossier du jeu** : le dossier où sont les fichiers de ton jeu (avec `game_scarlett_master.exe`).
4. L'installateur liste les fichiers du jeu qu'il va ranger dans un dossier `Content`. Ils sont seulement **déplacés** (renommés sur le même disque) : rien n'est copié, modifié ni supprimé. Confirme.
5. Choisis les raccourcis (bureau, menu Démarrer), clique **Installer**, puis **Terminer** (avec le lancement de VI Launcher si tu veux).

### Utilisation
- **VI Launcher.exe** : Continuer (ou Nouvelle partie s'il n'y a pas encore de sauvegarde), Discord, VI-MP, Paramètres. Quand une nouvelle release est publiée ici, le launcher affiche « Mise à jour dispo » (il lit seulement le numéro de la dernière release sur GitHub, rien n'est envoyé). Souris, clavier (flèches, Entrée, Échap) ou manette Xbox.
- **Paramètres** : Mode (Qualité = réglages Xbox Series X, Performance = Xbox Series S), images par seconde 30/40/60, nom du joueur, langue (anglais/français), et toutes les options graphiques du `settings.ini` du jeu, chacune avec sa description. Enregistré tout de suite.
- **Jouer** : le launcher lance le jeu, cache le chargement des shaders, puis affiche **Jouer** avec ta touche (Entrée, A Xbox ou ✕ PlayStation).
- **VI-MP** *(en développement)* : liste des serveurs, Rejoindre et Héberger. Jouer ensemble n'est pas encore disponible.

### Désinstallation
**Paramètres Windows → Applications → Applications installées → VI Launcher → Désinstaller** (ou lance `VI-Uninstall.exe`). Seul ce que l'installateur a mis est retiré, et il peut ressortir tes fichiers du jeu de `Content`. Tes fichiers du jeu et tes sauvegardes ne sont jamais supprimés.

### Installation manuelle (zip)
Télécharge **`VI-Launcher-v1.0-FULL.zip`**, range les fichiers de ton jeu dans un dossier `Content`, et dézippe à côté (pour avoir `VI Launcher.exe` à côté de `Content`).

### Problèmes fréquents
- **« Jeu introuvable »** : `VI Launcher.exe` doit être dans le dossier qui contient `Content`, et `Content\game_scarlett_master.exe` doit exister.
- **Alerte SmartScreen** : **Informations complémentaires → Exécuter quand même**.
- **« Impossible de déplacer ... dans Content »** pendant l'installation : ferme le jeu et tout programme qui utilise ses fichiers, puis relance (rien n'a été changé : l'installateur remet tout en place).
- **Le jeu ne démarre pas** : regarde `Content\logs\play.log`.

### Communauté
Actus, aide et retours sur notre Discord : https://discord.gg/nRYZYmhGqx

### Crédits et licence
- **IVGame** est le [lanceur LarpCity](https://github.com/larpcity/larp) v1.3.0 (GPL-3.0) avec `vendor/ivgame.patch` (fenêtre « VI », menus F9/F10 coupés). Le crédit et les droits du lanceur appartiennent aux auteurs de LarpCity.
- Ce dépôt est distribué sous licence GNU GPL v3 (`vendor/LICENSE-GPL-3.0.txt`).

VI-ENGINE MODS  /  MODS DE VI-ENGINE
====================================

EN - Mods run in solo only, never in multiplayer (VIMP). Turn them on or off in VI Launcher:
Settings > Advanced > Mods. "Open the mods folder" opens this folder.

  Content\mods\<ModName>\<ModName>.asi   a script mod (ScriptHookVI): calls the game's natives,
                                         reads keys, runs a loop each frame. Most mods are this.
  Content\mods\<file>.dll / <file>.asi   a native mod, loaded as it is when the game starts.

A folder whose name starts with "_" is skipped: _ExampleMod is an example, off. Rename it
"ExampleMod" to switch it on (F5 saves your position, F6 takes you back there).
Its source, example_mod.cpp, shows how a mod is made; build it as a DLL named .asi, against
ScriptHookVI's SDK (main.h, ScriptHookVI.lib: in the sources, VIEngine/scripthook).
ScriptHookVI.dll, in this folder, runs the script mods: keep it. Without any mod it does nothing.
The log of script mods: Content\mods\ScriptHookVI\ScriptHookVI.log.

FR - Les mods fonctionnent uniquement en solo, jamais en multijoueur (VIMP). Activez-les ou
désactivez-les dans VI Launcher : Paramètres > Avancé > Mods. « Ouvrir le dossier des mods »
ouvre ce dossier.

  Content\mods\<NomDuMod>\<NomDuMod>.asi   un mod script (ScriptHookVI) : appelle les natives du
                                           jeu, lit les touches, tourne à chaque image.
  Content\mods\<fichier>.dll / .asi        un mod natif, chargé tel quel au démarrage du jeu.

Un dossier dont le nom commence par « _ » est ignoré : _ExampleMod est un exemple, désactivé.
Renommez-le « ExampleMod » pour l'activer (F5 enregistre votre position, F6 vous y ramène).
Son code source, example_mod.cpp, montre comment créer un mod : compilez-le en DLL nommée .asi,
avec le SDK de ScriptHookVI (main.h, ScriptHookVI.lib : dans les sources, VIEngine/scripthook).
ScriptHookVI.dll, dans ce dossier, fait tourner les mods script : gardez-le. Sans mod, il ne fait rien.
Le journal des mods script : Content\mods\ScriptHookVI\ScriptHookVI.log.

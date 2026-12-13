// The one place the version is written (exes' version information, the launcher's
// update check, the setup and the update installer).
#pragma once
#define VI_VERSION_MAJOR 1
#define VI_VERSION_MINOR 3
#define VI_VERSION_PATCH 1
#define VI_VERSION_STR "1.3.1"
#define VI_VERSION_WSTR L"1.3.1"
// The multiplayer sync's own revision: client and server must match it too (builds of the same version
// with a different sync were let in and saw each other wrong). Raised at each sync change.
#define VI_SYNC_REV "s6"
#define VI_SYNC_REV_W L"s6"
// VI-MP's own version (VI-Browser.exe, Launch Server.exe, the server list's "Version" line).
#define VI_MP_VERSION_MAJOR 0
#define VI_MP_VERSION_MINOR 1
#define VI_MP_VERSION_PATCH 4
#define VI_MP_VERSION_STR "0.1.4"
#define VI_MP_VERSION_WSTR L"0.1.4"

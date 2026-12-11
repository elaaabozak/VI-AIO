// ExampleMod: a VI-SP (solo) mod, to show how a mod is made. F5 saves where the player stands,
// F6 takes them back there. Built with ScriptHookVI's SDK (vi-mp/shvi/sdk/main.h), as ExampleMod.asi.
//
// How a mod is installed: Content\mods\<ModName>\<ModName>.asi. A folder whose name starts with
// '_' is skipped: this one ships as Content\mods\_ExampleMod; rename it ExampleMod to switch it on.
// Mods only run in solo (VI-SP), and only while "Mods" is on in VI Launcher's settings; VI-MP's
// servers never run them.
//
// A mod's life: DllMain registers ScriptMain; ScriptMain runs as a script (a loop that WAITs,
// on the game's script thread); keys come from a keyboard handler; the game's natives are called
// with invoke<>(hash, arguments...) on the script thread only.
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "main.h"

namespace
{
    // The natives used, looked up by name (ScriptHookVI knows their hashes; mods\ScriptHookVI\natives.ini lists them).
    UINT64 PLAYER_PED_ID, GET_ENTITY_COORDS, SET_ENTITY_COORDS_NO_OFFSET;

    volatile bool g_save = false, g_restore = false;   // set by the keys, done by the script
    bool g_have = false;
    Vector3 g_saved{};

    void Say(const char* text) { shviLog(text); }   // mods\ScriptHookVI\ScriptHookVI.log, lines "[mod] ..."

    // Keys: called on the window's thread, so it only notes what to do.
    void OnKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp)
    {
        if (isUp || wasDown)
            return;
        if (key == VK_F5)
            g_save = true;
        else if (key == VK_F6)
            g_restore = true;
    }

    void ScriptMain()
    {
        // The natives are known once ScriptHookVI found the game's native table.
        while (!(PLAYER_PED_ID = shviNativeByName("PLAYER_PED_ID")) || !(GET_ENTITY_COORDS = shviNativeByName("GET_ENTITY_COORDS")) ||
               !(SET_ENTITY_COORDS_NO_OFFSET = shviNativeByName("SET_ENTITY_COORDS_NO_OFFSET")))
            WAIT(1000);
        Say("ExampleMod: ready (F5 saves the position, F6 goes back to it)");
        for (;;)
        {
            const Entity ped = invoke<Entity>(PLAYER_PED_ID);
            if (ped.valid() && g_save)
            {
                g_saved = invoke<Vector3>(GET_ENTITY_COORDS, ped, false);
                g_have = true;
                char line[128];
                sprintf_s(line, "ExampleMod: position saved (x %.1f, y %.1f, z %.1f)", g_saved.x, g_saved.y, g_saved.z);
                Say(line);
            }
            if (ped.valid() && g_restore && g_have)
            {
                invokeVoid(SET_ENTITY_COORDS_NO_OFFSET, ped, g_saved, false, false, 0, -1.0f);
                Say("ExampleMod: back to the saved position");
            }
            g_save = g_restore = false;
            WAIT(0);   // once per game frame
        }
    }
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        scriptRegister(module, ScriptMain);
        keyboardHandlerRegister(OnKey);
    }
    else if (reason == DLL_PROCESS_DETACH)
    {
        keyboardHandlerUnregister(OnKey);
        scriptUnregister(module);
    }
    return TRUE;
}

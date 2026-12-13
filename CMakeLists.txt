# VI Launcher ("VI Launcher.exe") and VI-Browser ("VI-Browser.exe", VI-MP's menus), built into <build>\out.
# Both come from src/launcher/launcher.cpp; VI-Browser.exe is built with VI_MP defined (installed as Content\App\VI-Browser.exe).
cmake_minimum_required(VERSION 3.21)
project(VILauncher LANGUAGES C CXX)

if(NOT WIN32)
    message(FATAL_ERROR "The launcher is a Windows program.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static C++ runtime: the exes need no msvcp140 / vcruntime140 DLLs next to them.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Resources, each one only if its file is in assets/ (they are not in the repository):
# icon (1), splash music (RCDATA 2), loading image (3), menu background (4),
# tile pictures continue|updates|vimp|settings .png/.jpg (10..13). Without them the
# launcher shows plain colours and plays no music.
# Hardening for every exe and DLL (security review, finding 24): Control Flow Guard, and the compiler's
# security checks (/sdl: stricter stack cookies, pointers cleared after delete, uninitialised-use checks).
# /wd4996 /wd4146: those two warnings stay warnings (the CRT's "unsafe function" notes, unsigned negation in
# the hash code), so /sdl does not turn them into build errors.
if(MSVC)
    add_compile_options(/guard:cf /sdl /wd4996 /wd4146)
    add_link_options(/guard:cf)
endif()
option(VI_PUBLIC "Public build: no pictures built in (only the music, assets/SplashAudio.mp3, our own), exes in <build>/out" OFF)
if(VI_PUBLIC)
    add_compile_definitions(VI_PUBLIC_BUILD)   # no developer switches (--snapshot) in public builds
    set(VI_ASSETS ${CMAKE_CURRENT_BINARY_DIR}/no-assets)
else()
    set(VI_ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets)
endif()
file(GLOB VI_ASSET_FILES CONFIGURE_DEPENDS ${VI_ASSETS}/*)   # a picture added or removed: reconfigured
set(VI_RC "5 RCDATA \"${CMAKE_CURRENT_SOURCE_DIR}/src/launcher/settings_default.ini\"
")   # the runner's default settings.ini
foreach(entry "2 RCDATA SplashAudio.mp3" "3 RCDATA loading.png" "4 RCDATA Launcher.jpg")
    string(REPLACE " " ";" parts "${entry}")
    list(GET parts 0 id)
    list(GET parts 1 kind)
    list(GET parts 2 file)
    set(src ${VI_ASSETS}/${file})
    if(VI_PUBLIC AND file STREQUAL "SplashAudio.mp3")
        set(src ${CMAKE_CURRENT_SOURCE_DIR}/assets/${file})   # our own music: in every build
    endif()
    if(EXISTS ${src})
        string(APPEND VI_RC "${id} ${kind} \"${src}\"\n")
    endif()
endforeach()
set(VI_TILE_ID 10)
foreach(tile continue updates vimp settings)
    set(found "")
    foreach(name ${tile} tile_${tile})
        foreach(ext png jpg jpeg)
            if(NOT found AND EXISTS ${VI_ASSETS}/${name}.${ext})
                set(found ${VI_ASSETS}/${name}.${ext})
            endif()
        endforeach()
    endforeach()
    if(found)
        string(APPEND VI_RC "${VI_TILE_ID} RCDATA \"${found}\"\n")
    endif()
    math(EXPR VI_TILE_ID "${VI_TILE_ID} + 1")
endforeach()
# VI-MP's cards: the drawn pictures of assets/ (mp_play.jpg, mp_host.jpg; private builds), else our own
# (src/launcher/art, made by make_art.py).
foreach(card "20;vimp_play;mp_play" "21;vimp_host;mp_host")
    list(GET card 0 id)
    list(GET card 1 ours)
    list(GET card 2 drawn)
    if(EXISTS ${VI_ASSETS}/${drawn}.jpg)
        string(APPEND VI_RC "${id} RCDATA \"${VI_ASSETS}/${drawn}.jpg\"\n")
    else()
        string(APPEND VI_RC "${id} RCDATA \"${CMAKE_CURRENT_SOURCE_DIR}/src/launcher/art/${ours}.jpg\"\n")
    endif()
endforeach()
set(VI_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/generated)
# Each exe its own icon (branding/): VI Launcher's neon palm "VI"; VI-Browser and Launch Server: the neon
# palm "VI-MP" (branding/vi-mp.ico, 1.3.0); assets/bozak.ico when branding/ has none.
set(VI_LAUNCHER_ICON ${CMAKE_CURRENT_SOURCE_DIR}/branding/vi-launcher.ico)
if(NOT EXISTS ${VI_LAUNCHER_ICON})
    set(VI_LAUNCHER_ICON ${VI_ASSETS}/bozak.ico)
endif()
set(VI_MP_ICON ${CMAKE_CURRENT_SOURCE_DIR}/branding/vi-mp.ico)
if(NOT EXISTS ${VI_MP_ICON})
    set(VI_MP_ICON ${VI_LAUNCHER_ICON})
endif()
set(VI_LAUNCHER_RC "${VI_RC}")
if(EXISTS ${VI_LAUNCHER_ICON})
    string(PREPEND VI_LAUNCHER_RC "1 ICON \"${VI_LAUNCHER_ICON}\"\n")
endif()
# VI-MP alone: its menus' music (assets/vimp_music.bin, scrambled by src/launcher/scramble_music.py).
set(VI_MP_RC "${VI_RC}")
if(EXISTS ${VI_MP_ICON})
    string(PREPEND VI_MP_RC "1 ICON \"${VI_MP_ICON}\"\n")
endif()
# VI-MP's menus background (src/launcher/art/vimp_bg.jpg, made by make_mp_bg.py).
string(APPEND VI_MP_RC "23 RCDATA \"${CMAKE_CURRENT_SOURCE_DIR}/src/launcher/art/vimp_bg.jpg\"\n")
# The server browser's default server banner (the neon VI-MP logo, src/launcher/art/vimp_banner.jpg).
string(APPEND VI_MP_RC "25 RCDATA \"${CMAKE_CURRENT_SOURCE_DIR}/src/launcher/art/vimp_banner.jpg\"\n")
string(APPEND VI_MP_RC "26 RCDATA \"${CMAKE_CURRENT_SOURCE_DIR}/src/launcher/art/vimp_worldmap.jpg\"\n")   # Home's neon world map (make_worldmap.py)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/assets/vimp_music.bin)
    string(APPEND VI_MP_RC "22 RCDATA \"${CMAKE_CURRENT_SOURCE_DIR}/assets/vimp_music.bin\"\n")
endif()
# VI-MP's generic save (assets/saves, private builds): zipped into VI-MP (RCDATA 24), so the launcher can
# make Content\App\mp\saves-default again if it was deleted.
if(EXISTS ${VI_ASSETS}/saves)
    file(MAKE_DIRECTORY ${VI_GENERATED})
    execute_process(COMMAND ${CMAKE_COMMAND} -E tar cf ${VI_GENERATED}/mp_save.zip --format=zip .
                    WORKING_DIRECTORY ${VI_ASSETS}/saves RESULT_VARIABLE VI_SAVE_ZIP)
    if(VI_SAVE_ZIP EQUAL 0 AND EXISTS ${VI_GENERATED}/mp_save.zip)
        string(APPEND VI_MP_RC "24 RCDATA \"${VI_GENERATED}/mp_save.zip\"\n")
    endif()
endif()
file(CONFIGURE OUTPUT ${VI_GENERATED}/vi_mp.rc CONTENT "${VI_MP_RC}")
file(CONFIGURE OUTPUT ${VI_GENERATED}/vi.rc CONTENT "${VI_LAUNCHER_RC}")

function(vi_exe target output rc)
    add_executable(${target} WIN32 src/launcher/launcher.cpp ${VI_GENERATED}/${rc} src/common/version.rc src/common/app.manifest)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN ${ARGN})
    target_link_libraries(${target} PRIVATE windowscodecs ole32 user32 gdi32 comdlg32 msimg32 winmm advapi32 ws2_32 xinput shell32 winhttp crypt32)
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8 /W4 $<$<CONFIG:Release>:/O2>)
    endif()
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "${output}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_BINARY_DIR}/out
    )
endfunction()

vi_exe(vi_launcher "VI Launcher" vi.rc)
vi_exe(vi_mp "VI-Browser" vi_mp.rc VI_MP)

# VI-MP and Discord's Social SDK (friends, Rich Presence, global chat): only when the SDK, from
# Discord's developer portal, is in assets\DiscordSocialSdk-<version>\ (it is not in the repository).
file(GLOB VI_SOCIAL_SDK_DIRS LIST_DIRECTORIES true ${CMAKE_CURRENT_SOURCE_DIR}/assets/DiscordSocialSdk-*/discord_social_sdk)
if(VI_SOCIAL_SDK_DIRS)
    list(GET VI_SOCIAL_SDK_DIRS 0 VI_SOCIAL_SDK)
    message(STATUS "VI-MP: Discord Social SDK found (${VI_SOCIAL_SDK})")
    target_compile_definitions(vi_mp PRIVATE VIMP_SOCIAL_SDK)
    target_include_directories(vi_mp PRIVATE ${VI_SOCIAL_SDK}/include)
    target_link_libraries(vi_mp PRIVATE ${VI_SOCIAL_SDK}/lib/release/discord_partner_sdk.lib)
    add_custom_command(TARGET vi_mp POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${VI_SOCIAL_SDK}/bin/release/discord_partner_sdk.dll $<TARGET_FILE_DIR:vi_mp>)
endif()

# VI-MP dedicated server (console): Server\Launch Server.exe, with its server.cfg, resources\
# and discord.secret in that folder. The VI-MP icon when branding\vi-mp.ico is there.
set(VI_SERVER_RC "")
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/branding/vi-mp.ico)
    set(VI_SERVER_RC "1 ICON \"${CMAKE_CURRENT_SOURCE_DIR}/branding/vi-mp.ico\"\n")
endif()
file(CONFIGURE OUTPUT ${VI_GENERATED}/server.rc CONTENT "${VI_SERVER_RC}")
# Lua 5.4 (vi-mp/server/lua, MIT) for the server's resources.
file(GLOB VI_LUA_SOURCES CONFIGURE_DEPENDS vi-mp/server/lua/*.c)
add_library(vi_lua STATIC ${VI_LUA_SOURCES})
target_compile_definitions(vi_lua PRIVATE _CRT_SECURE_NO_WARNINGS)
add_executable(vi_mp_server vi-mp/server/server.cpp vi-mp/server/scripting.cpp ${VI_GENERATED}/server.rc src/common/version.rc src/common/app.manifest)
target_compile_definitions(vi_mp_server PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN VI_SERVER)
target_link_libraries(vi_mp_server PRIVATE vi_lua ws2_32 winhttp bcrypt)
if(MSVC)
    target_compile_options(vi_mp_server PRIVATE /utf-8 /W4 $<$<CONFIG:Release>:/O2>)
endif()
set_target_properties(vi_mp_server PROPERTIES
    OUTPUT_NAME "Launch Server"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_BINARY_DIR}/out/Server
)
# The example resources beside it: out\Server\resources\VI-MPServer ...
add_custom_command(TARGET vi_mp_server POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/vi-mp/server/resources $<TARGET_FILE_DIR:vi_mp_server>/resources)
set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT vi_launcher)

# VI-MP in game: ScriptHookVI (vi-mp/shvi, MIT, nanoeray) and VI-MP's mod on it (vi-mp/plugin).
# Only VI-MP Game.exe loads them, from Content\bin\mp\ (never solo VI-SP.exe).
add_library(vi_shvi SHARED vi-mp/shvi/src/core.cpp src/common/version.rc)
target_compile_definitions(vi_shvi PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(vi_shvi PRIVATE user32)
add_library(vi_mp_mod SHARED vi-mp/plugin/vimp_sync.cpp src/common/version.rc)
target_include_directories(vi_mp_mod PRIVATE vi-mp/shvi/sdk vi-mp/server/lua)   # client scripts: Lua 5.4
target_link_libraries(vi_mp_mod PRIVATE vi_shvi ws2_32 vi_lua)
if(MSVC)
    target_compile_options(vi_shvi PRIVATE /utf-8 /EHa /std:c++17 $<$<CONFIG:Release>:/O2>)
    target_compile_options(vi_mp_mod PRIVATE /utf-8 /EHa $<$<CONFIG:Release>:/O2>)
endif()
set_target_properties(vi_shvi PROPERTIES OUTPUT_NAME "ScriptHookVI"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_BINARY_DIR}/out/mp
    ARCHIVE_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_BINARY_DIR}/lib)
set_target_properties(vi_mp_mod PROPERTIES OUTPUT_NAME "VI-MP" SUFFIX ".asi"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_BINARY_DIR}/out/mp/mods/VI-MP)

# The example mod for solo (mods-example/ExampleMod): Content\mods\_ExampleMod\ExampleMod.asi, off until renamed.
add_library(vi_example_mod SHARED mods-example/ExampleMod/example_mod.cpp)
target_include_directories(vi_example_mod PRIVATE vi-mp/shvi/sdk)
target_link_libraries(vi_example_mod PRIVATE vi_shvi)
if(MSVC)
    target_compile_options(vi_example_mod PRIVATE /utf-8 $<$<CONFIG:Release>:/O2>)
endif()
set_target_properties(vi_example_mod PROPERTIES OUTPUT_NAME "ExampleMod" SUFFIX ".asi"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_BINARY_DIR}/out/mods/_ExampleMod)

# mp_icon: VI-MP's game program made from VI-SP.exe with VI-MP's icon (DEV-INSTALL, make-update).
add_executable(vi_mp_icon src/tools/mp_icon.cpp)
target_compile_definitions(vi_mp_icon PRIVATE UNICODE _UNICODE)
set_target_properties(vi_mp_icon PROPERTIES OUTPUT_NAME "mp_icon" RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_CURRENT_BINARY_DIR}/tools)

@echo off
setlocal EnableDelayedExpansion
rem ==========================================================================
rem  DEV-INSTALL.bat - build everything and install it into the game folder
rem    1. BUILD.bat: VI Launcher, VI-MP, Launch Server (+ resources), ScriptHookVI, VI-MP.asi
rem    2. cargo build --release -p vi-sp: VI-SP.exe (also copied as Content\App\VI-MP.exe, VI-MP's game)
rem    3. copies them into the game folder (VI_GAME_DIR, default D:\Games\BozakVI)
rem    4. pictures of every screen in build\snap (VI Launcher.exe / Content\App\VI-Browser.exe --snapshot)
rem  Everything is written to dev-install.log beside this file.
rem  Close VI Launcher, VI-MP, the game and the server first (their files are in use).
rem  The window closes by itself (the log says what happened). Option: DEV-INSTALL.bat /pause (waits after an error)
rem ==========================================================================
cd /d "%~dp0"
rem VI-MP's menu music, sent in parts: joined once into assets\vimp_music.bin.
if exist "assets\vimp_music.part0" if not exist "assets\vimp_music.bin" copy /b "assets\vimp_music.part0" + "assets\vimp_music.part1" + "assets\vimp_music.part2" "assets\vimp_music.bin" >nul
if exist "assets\vimp_music.bin" del "assets\vimp_music.part*" 2>nul
set "LOG=%~dp0dev-install.log"
if not defined VI_GAME_DIR set "VI_GAME_DIR=D:\Games\BozakVI"
set "GAME=%VI_GAME_DIR%"
for /f "tokens=3" %%v in ('findstr /c:"#define VI_VERSION_STR" src\common\version.h') do set "V=%%~v"
echo ===== DEV-INSTALL %date% %time% (version %V%, into %GAME%) ===== > "%LOG%"
echo  ===== VI: build and install into %GAME% =====
echo  (log: %LOG%)

echo  [1/3] Launcher, VI-MP, server, ScriptHookVI, VI-MP.asi (Visual Studio)...
echo ----- BUILD.bat ----- >> "%LOG%"
call "%~dp0BUILD.bat" /nopause >> "%LOG%" 2>&1
if errorlevel 1 (
    echo  [ERROR] BUILD.bat failed
    goto failed
)

echo  [2/3] VI-SP.exe (cargo, a few minutes when the runner changed)...
echo ----- cargo build ----- >> "%LOG%"
where cargo >nul 2>nul || set "PATH=%USERPROFILE%\.cargo\bin;%PATH%"
pushd "%~dp0vi-sp"
set "VI_BUILD=vi-sp-%V%"
cargo build --release -p vi-sp >> "%LOG%" 2>&1
set "CARGO_ERR=%errorlevel%"
popd
if not "%CARGO_ERR%"=="0" (
    echo  [ERROR] cargo build failed
    goto failed
)

rem --- Programs still running from the game folder: their files cannot be replaced ---
set "BUSY="
for %%p in ("VI Launcher.exe" "VI-MP.exe" "VI-SP.exe" "VI-Browser.exe" "VI-MP-App.exe" "VI-MP Game.exe" "Launch Server.exe") do (
    tasklist /fi "imagename eq %%~p" /nh 2>nul | "%SystemRoot%\System32\find.exe" /i "%%~p" >nul && set "BUSY=!BUSY! %%~p,"
)
if defined BUSY (
    echo BUSY: close these first:%BUSY% >> "%LOG%"
    echo  [ERROR] Close these first:%BUSY%
    goto failed
)

echo  [3/3] Copying into %GAME%...
echo ----- copy ----- >> "%LOG%"
set "FAILS=0"
rem 1.2.0: the runner's folder is Content\App (it was Content\bin): renamed once, with all it holds.
if exist "%GAME%\Content\bin\" if not exist "%GAME%\Content\App\" ren "%GAME%\Content\bin" App >> "%LOG%" 2>&1
if not exist "%GAME%\Content\App\" (
    echo  [ERROR] %GAME%\Content\App not found: set VI_GAME_DIR to your game folder
    echo NO GAME FOLDER %GAME% >> "%LOG%"
    goto failed
)
mkdir "%GAME%\Server" 2>nul
mkdir "%GAME%\Content\App\mp\mods\VI-MP" 2>nul
call :put "build\out\VI Launcher.exe" "%GAME%\VI Launcher.exe"
rem VI-MP's menus: Content\App\VI-Browser.exe (the game folder keeps only VI Launcher.exe, Content and Server).
call :put "build\out\VI-Browser.exe" "%GAME%\Content\App\VI-Browser.exe"
rem 1.3.0: VI-MP-App.exe was renamed VI-Browser.exe: the old name goes.
if exist "%GAME%\Content\App\VI-MP-App.exe" del "%GAME%\Content\App\VI-MP-App.exe" >> "%LOG%" 2>&1
rem Discord's Social SDK (VI-MP: friends, Rich Presence, global chat), when VI-MP was built with it.
if exist "build\out\discord_partner_sdk.dll" call :put "build\out\discord_partner_sdk.dll" "%GAME%\Content\App\discord_partner_sdk.dll"
rem The older places: VI-MP.exe and the dll beside VI Launcher.exe; the settings into Content\config.
if exist "%GAME%\VI-MP.exe" del "%GAME%\VI-MP.exe" >> "%LOG%" 2>&1
if exist "%GAME%\discord_partner_sdk.dll" del "%GAME%\discord_partner_sdk.dll" >> "%LOG%" 2>&1
mkdir "%GAME%\Content\config" 2>nul
for %%f in (launcher.ini VI-MP.ini servers.json friends.json VI-MP-profile.img) do if exist "%GAME%\%%f" if not exist "%GAME%\Content\config\%%f" move "%GAME%\%%f" "%GAME%\Content\config\%%f" >> "%LOG%" 2>&1
call :put "build\out\Server\Launch Server.exe" "%GAME%\Server\Launch Server.exe"
rem server.cfg is made by the server at its first start (no example file any more).
if exist "%GAME%\Server\server.cfg.example" del "%GAME%\Server\server.cfg.example" >> "%LOG%" 2>&1
rem The server's default loading screen (loading_image / loading_music empty): our picture and the loading music.
mkdir "%GAME%\Server\loading" 2>nul
if exist "assets\loading-server.jpg" call :put "assets\loading-server.jpg" "%GAME%\Server\loading\default.jpg"
if exist "assets\SplashAudio.mp3" call :put "assets\SplashAudio.mp3" "%GAME%\Server\loading\default.mp3"
call :put "build\out\mp\ScriptHookVI.dll" "%GAME%\Content\App\mp\ScriptHookVI.dll"
call :put "build\out\mp\mods\VI-MP\VI-MP.asi" "%GAME%\Content\App\mp\mods\VI-MP\VI-MP.asi"
rem VI-MP's starting save (used when the player has no story save): assets\saves (private).
if exist "assets\saves\" robocopy "assets\saves" "%GAME%\Content\App\mp\saves-default" /E /NFL /NDL /NJH /NJS >> "%LOG%" 2>&1
call :put "vi-sp\target\release\VI-SP.exe" "%GAME%\Content\App\VI-SP.exe"
rem VI-SP's loading screen picture (ours: assets\loading.bmp).
if exist "assets\loading.bmp" call :put "assets\loading.bmp" "%GAME%\Content\App\loading.bmp"
rem VI-MP's game program: VI-SP.exe with VI-MP's icon (build\tools\mp_icon.exe), else a plain copy.
if exist "build\tools\mp_icon.exe" ("build\tools\mp_icon.exe" "vi-sp\target\release\VI-SP.exe" "%GAME%\Content\App\VI-MP.exe" >> "%LOG%" 2>&1) else call :put "vi-sp\target\release\VI-SP.exe" "%GAME%\Content\App\VI-MP.exe"
rem The game program's older name (VI-MP Game.exe): replaced by Content\App\VI-MP.exe.
if exist "%GAME%\Content\App\VI-MP Game.exe" del "%GAME%\Content\App\VI-MP Game.exe" >> "%LOG%" 2>&1
rem Solo mods: Content\mods with its README and the example mod (off: _ExampleMod), never the player's own mods touched.
mkdir "%GAME%\Content\mods\_ExampleMod" 2>nul
call :put "mods-example\README.txt" "%GAME%\Content\mods\README.txt"
if exist "build\out\mods\_ExampleMod\ExampleMod.asi" call :put "build\out\mods\_ExampleMod\ExampleMod.asi" "%GAME%\Content\mods\_ExampleMod\ExampleMod.asi"
call :put "mods-example\ExampleMod\example_mod.cpp" "%GAME%\Content\mods\_ExampleMod\example_mod.cpp"
call :put "installer\extra\THIRD-PARTY.txt" "%GAME%\Content\App\THIRD-PARTY.txt"
rem The example resources: added or updated, the server owner's own resources left alone.
robocopy "build\out\Server\resources" "%GAME%\Server\resources" /E /NFL /NDL /NJH /NJS >> "%LOG%" 2>&1
if %errorlevel% GEQ 8 set /a FAILS+=1
if not "%FAILS%"=="0" (
    echo  [ERROR] %FAILS% file^(s^) not copied
    goto failed
)
rem The dedicated server, for any Windows PC or server without the game: release\Dedicated Server.
set "DS=%~dp0release\Dedicated Server"
if exist "%DS%" rmdir /s /q "%DS%"
mkdir "%DS%\loading"
copy /y "build\out\Server\Launch Server.exe" "%DS%\" >nul
robocopy "vi-mp\server\resources" "%DS%\resources" /E /NFL /NDL /NJH /NJS >nul
copy /y "vi-mp\server\dedicated\README.txt" "%DS%\" >nul
copy /y "vi-mp\server\dedicated\Start Server.bat" "%DS%\" >nul
if exist "assets\loading-server.jpg" copy /y "assets\loading-server.jpg" "%DS%\loading\default.jpg" >nul
if exist "assets\SplashAudio.mp3" copy /y "assets\SplashAudio.mp3" "%DS%\loading\default.mp3" >nul
rem --- Pictures of every screen (the installed exes, so with the game's settings), for checking the look ---
echo  [4/4] Screen pictures in build\snap...
if exist "%~dp0build\snap" rmdir /s /q "%~dp0build\snap"
set "VI_DEV_SNAPSHOT=1"
start "" /wait "%GAME%\VI Launcher.exe" --snapshot "%~dp0build\snap\launcher"
start "" /wait "%GAME%\Content\App\VI-Browser.exe" --snapshot "%~dp0build\snap\vimp"
for %%f in ("%~dp0build\snap\launcher\*.png" "%~dp0build\snap\vimp\*.png") do echo   snapshot %%~nxf >> "%LOG%"
echo DEV-INSTALL OK >> "%LOG%"
echo.
echo  Done: everything is in %GAME%.
exit /b 0

:put
copy /y %1 %2 >nul 2>> "%LOG%"
if errorlevel 1 (
    echo   NOT COPIED: %~1 -^> %~2 >> "%LOG%"
    set /a FAILS+=1
) else (
    echo   copied %~1 -^> %~2 >> "%LOG%"
)
exit /b 0

:failed
echo DEV-INSTALL FAILED >> "%LOG%"
echo.
echo  Failed: see %LOG%
if /i "%~1"=="/pause" pause
exit /b 1

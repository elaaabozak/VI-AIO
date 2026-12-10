@echo off
setlocal EnableDelayedExpansion
rem ==========================================================================
rem  DEV-INSTALL.bat - build everything and install it into the game folder
rem    1. BUILD.bat: VI Launcher, VI-MP, Launch Server (+ resources), ScriptHookVI, VI-MP.asi
rem    2. cargo build --release -p vi-sp: VI-SP.exe (also copied as Content\bin\VI-MP.exe, VI-MP's game)
rem    3. copies them into the game folder (VI_GAME_DIR, default D:\Games\BozakVI)
rem    4. pictures of every screen in build\snap (VI Launcher.exe / VI-MP.exe --snapshot)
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
set "LARP_BUILD=vi-sp-%V%"
cargo build --release -p vi-sp >> "%LOG%" 2>&1
set "CARGO_ERR=%errorlevel%"
popd
if not "%CARGO_ERR%"=="0" (
    echo  [ERROR] cargo build failed
    goto failed
)

rem --- Programs still running from the game folder: their files cannot be replaced ---
set "BUSY="
for %%p in ("VI Launcher.exe" "VI-MP.exe" "VI-SP.exe" "VI-MP Game.exe" "Launch Server.exe") do (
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
if not exist "%GAME%\Content\bin\" (
    echo  [ERROR] %GAME%\Content\bin not found: set VI_GAME_DIR to your game folder
    echo NO GAME FOLDER %GAME% >> "%LOG%"
    goto failed
)
mkdir "%GAME%\Server" 2>nul
mkdir "%GAME%\Content\bin\mp\mods\VI-MP" 2>nul
call :put "build\out\VI Launcher.exe" "%GAME%\VI Launcher.exe"
call :put "build\out\VI-MP.exe" "%GAME%\VI-MP.exe"
rem Discord's Social SDK (VI-MP: friends, Rich Presence, global chat), when VI-MP was built with it.
if exist "build\out\discord_partner_sdk.dll" call :put "build\out\discord_partner_sdk.dll" "%GAME%\discord_partner_sdk.dll"
call :put "build\out\Server\Launch Server.exe" "%GAME%\Server\Launch Server.exe"
call :put "vi-mp\server\server.cfg.example" "%GAME%\Server\server.cfg.example"
call :put "build\out\mp\ScriptHookVI.dll" "%GAME%\Content\bin\mp\ScriptHookVI.dll"
call :put "build\out\mp\mods\VI-MP\VI-MP.asi" "%GAME%\Content\bin\mp\mods\VI-MP\VI-MP.asi"
call :put "vi-sp\target\release\VI-SP.exe" "%GAME%\Content\bin\VI-SP.exe"
rem VI-SP's loading screen picture (ours: assets\loading.bmp).
if exist "assets\loading.bmp" call :put "assets\loading.bmp" "%GAME%\Content\bin\loading.bmp"
rem VI-MP's game program: VI-SP.exe with VI-MP's icon (build\tools\mp_icon.exe), else a plain copy.
if exist "build\tools\mp_icon.exe" ("build\tools\mp_icon.exe" "vi-sp\target\release\VI-SP.exe" "%GAME%\Content\bin\VI-MP.exe" >> "%LOG%" 2>&1) else call :put "vi-sp\target\release\VI-SP.exe" "%GAME%\Content\bin\VI-MP.exe"
rem The game program's older name (VI-MP Game.exe): replaced by Content\bin\VI-MP.exe.
if exist "%GAME%\Content\bin\VI-MP Game.exe" del "%GAME%\Content\bin\VI-MP Game.exe" >> "%LOG%" 2>&1
call :put "installer\extra\THIRD-PARTY.txt" "%GAME%\Content\bin\THIRD-PARTY.txt"
rem The example resources: added or updated, the server owner's own resources left alone.
robocopy "build\out\Server\resources" "%GAME%\Server\resources" /E /NFL /NDL /NJH /NJS >> "%LOG%" 2>&1
if %errorlevel% GEQ 8 set /a FAILS+=1
if not "%FAILS%"=="0" (
    echo  [ERROR] %FAILS% file^(s^) not copied
    goto failed
)
rem --- Pictures of every screen (the installed exes, so with the game's settings), for checking the look ---
echo  [4/4] Screen pictures in build\snap...
if exist "%~dp0build\snap" rmdir /s /q "%~dp0build\snap"
start "" /wait "%GAME%\VI Launcher.exe" --snapshot "%~dp0build\snap\launcher"
start "" /wait "%GAME%\VI-MP.exe" --snapshot "%~dp0build\snap\vimp"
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

@echo off
setlocal
title LarpCity - Series S (Keyboard + Mouse)
set "VI_ROOT=%~dp0"
if "%VI_ROOT:~-1%"=="\" set "VI_ROOT=%VI_ROOT:~0,-1%"

if not exist "%VI_ROOT%\game-dir.txt" (
    echo ERROR: game-dir.txt not found!
    echo Please run 1-Select-Game-Folder.bat first to choose your game folder.
    pause
    exit /b 1
)

rem game-dir.txt is UTF-8 (written by 1-Select-Game-Folder.bat): read it with code page 65001, then restore.
set "VI_OLD_CP="
for /f "tokens=2 delims=:." %%c in ('chcp') do set /a "VI_OLD_CP=%%c"
chcp 65001 >nul
set /p "VI_GAME_DIR="<"%VI_ROOT%\game-dir.txt"
if defined VI_OLD_CP chcp %VI_OLD_CP% >nul
set "VI_GAME_DIR=%VI_GAME_DIR:"=%"
if "%VI_GAME_DIR:~-1%"=="\" set "VI_GAME_DIR=%VI_GAME_DIR:~0,-1%"
set "VI_GAME_EXE=%VI_GAME_DIR%\game_scarlett_master.exe"

if not exist "%VI_GAME_EXE%" (
    echo ERROR: game_scarlett_master.exe not found at:
    echo   %VI_GAME_EXE%
    echo Please re-run 1-Select-Game-Folder.bat and pick the correct folder.
    pause
    exit /b 1
)

if not exist "%VI_ROOT%\cache" mkdir "%VI_ROOT%\cache"
if not exist "%VI_ROOT%\data" mkdir "%VI_ROOT%\data"
if not exist "%VI_ROOT%\logs" mkdir "%VI_ROOT%\logs"
if not exist "%VI_ROOT%\mods" mkdir "%VI_ROOT%\mods"

set "VI_CACHE_DIR=%VI_ROOT%\cache"
set "VI_DATA_DIR=%VI_ROOT%\data"
set "VI_DLSS_PATH=%VI_ROOT%\bin\dlss"
set "VI_FSR_PATH=%VI_ROOT%\bin\fsr"
set "VI_SHADER_REPLACE=%VI_ROOT%\bin\shader-replace"
set "VI_CONTROLS=mnk"
set "VI_CONTROLS_INI=%VI_ROOT%\controls.ini"
set "VI_PROMPTS=keys"
set "VI_MOUSE_CAMERA=direct"
set "VI_KEYBOARD_DRIVING=1"
set "VI_VEHICLE_AUTO_CENTER=0"
set "VI_DISPLAY_MODE=borderless"
set "VI_PRELOAD_THREADS=high"

echo Starting ViSp (Series S, Keyboard + Mouse)...
echo Game:     %VI_GAME_DIR%
echo Mode:     Keyboard + Mouse (PC key prompts, direct 1:1 mouse, keyboard driving)
echo Data:     %VI_DATA_DIR%
echo Cache:    %VI_CACHE_DIR%
echo In-game:  F10 = Settings, F9 = Overlay, F7 = 1st-Person, Alt+Enter = Fullscreen
echo.

pushd "%VI_ROOT%"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "$log = Join-Path (Join-Path $env:VI_ROOT 'logs') ('vi-sp-seriess-kbm-{0:yyyyMMdd-HHmmss}.log' -f (Get-Date)); Write-Host ('Log: ' + $log); & (Join-Path $env:VI_ROOT 'bin\VI-SP.exe') run $env:VI_GAME_EXE --console series-s --execute 2>&1 | Tee-Object -LiteralPath $log; exit $LASTEXITCODE"
set "RC=%ERRORLEVEL%"
popd
if not "%RC%"=="0" (
    echo.
    echo ViSp ended with code %RC%. Bundling the logs for a bug report:
    "%VI_ROOT%\bin\VI-SP.exe" zip-logs
    echo Attach the zip named above to your report. Review it for personal information first.
    pause
)
exit /b %RC%
@echo off
setlocal
rem ==========================================================================
rem  make-update.bat - builds VI-AIO for the current version (src\common\version.h) into
rem  Developper\release: the installer with solo (VI-SP) and multiplayer (VI-MP), one build only
rem  (every picture, icon and music in it is our own). Channel: Testing (default) or Release.
rem    release\VI-AIO-<v>-<channel>.exe           the installer
rem    release\VI-AIO-Update-<v>-<channel>.exe    the update installer
rem    release\SHA256SUMS-<v>-<channel>.txt
rem  Needs: Visual Studio 2022, the runner files (DLLs, D3D12, dlss, fsr, Streamline,
rem  shader-replace) kept in release\runner (made once from VI_GAME_DIR\Content\bin);
rem  VI-SP.exe from vi-sp\target\release. Nothing is written outside Developper.
rem ==========================================================================
cd /d "%~dp0"
for /f "tokens=3" %%v in ('findstr /c:"#define VI_VERSION_STR" src\common\version.h') do set "V=%%~v"
set "CHANNEL=Testing"
if /i "%~1"=="Release" set "CHANNEL=Release"
echo  ===== VI-AIO %V%-%CHANNEL%: release build =====

set "CMAKE=cmake"
where cmake >nul 2>nul || for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "CMAKE=%%i\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"

rem 1. VI Launcher, VI-MP, the server and VI-MP's game mod (build\out), then VI-SP.exe.
call "%~dp0BUILD.bat" /nopause || goto failed
pushd vi-sp
cargo build --release -p vi-sp || (popd & goto failed)
popd

rem 2. The payload folder, laid out as installed. The runner's files come from release\runner,
rem made once from the game's install (VI_GAME_DIR, default D:\Games\BozakVI; only read).
if not defined VI_GAME_DIR set "VI_GAME_DIR=D:\Games\BozakVI"
set "RUNNER=release\runner"
if not exist "release\runner\D3D12\" if exist "release\payload-private\Content\bin\D3D12\" robocopy "release\payload-private\Content\bin" "release\runner" /E /NFL /NDL /NJH /NJS >nul
if not exist "release\runner\D3D12\" if exist "%VI_GAME_DIR%\Content\bin\D3D12\" robocopy "%VI_GAME_DIR%\Content\bin" "release\runner" /E /XF *.log *.dmp /NFL /NDL /NJH /NJS >nul
if not exist "%RUNNER%\D3D12\" goto failed
echo  Runner files from %RUNNER%
set "P=release\payload"
if exist "%P%" rmdir /s /q "%P%"
mkdir "%P%\Content\bin"
rem The runner's folders and DLLs; VI-SP.exe from its own build, not an older runner.
robocopy "%RUNNER%" "%P%\Content\bin" /E /XF launch.ps1 larp.exe IVGame.exe IVGame-LICENSE.txt loading.bmp VI-SP.exe VI-MP.exe "VI-MP Game.exe" *.log *.ini /NFL /NDL /NJH /NJS >nul
copy /y "vi-sp\target\release\VI-SP.exe" "%P%\Content\bin\" >nul
rem VI-MP's game program: VI-SP.exe with VI-MP's icon (same program: shared caches).
"build\tools\mp_icon.exe" "vi-sp\target\release\VI-SP.exe" "%P%\Content\bin\VI-MP.exe" >nul || copy /y "vi-sp\target\release\VI-SP.exe" "%P%\Content\bin\VI-MP.exe" >nul
rem The loading screen's picture (ours: assets\loading.bmp, made by src\launcher\art\make_launcher_art.py).
if exist "assets\loading.bmp" copy /y "assets\loading.bmp" "%P%\Content\bin\" >nul
rem VI-MP in game: ScriptHookVI (MIT, nanoeray) and VI-MP's mod, loaded only by Content\bin\VI-MP.exe.
robocopy "build\out\mp" "%P%\Content\bin\mp" /E /XF *.log *.ini *.tsv /NFL /NDL /NJH /NJS >nul
copy /y "vi-mp\shvi\LICENSE" "%P%\Content\bin\mp\ScriptHookVI-LICENSE.txt" >nul
copy /y "vi-sp\LICENSE" "%P%\Content\bin\VI-SP-LICENSE.txt" >nul
copy /y "installer\extra\README.txt" "%P%\Content\bin\" >nul
copy /y "installer\extra\THIRD-PARTY.txt" "%P%\Content\bin\" >nul
copy /y "build\out\VI Launcher.exe" "%P%\" >nul
copy /y "build\out\VI-MP.exe" "%P%\" >nul
rem Discord's Social SDK (VI-MP: friends, Rich Presence, global chat), when VI-MP was built with it.
if exist "build\out\discord_partner_sdk.dll" copy /y "build\out\discord_partner_sdk.dll" "%P%\" >nul
rem The VI-MP dedicated server: Server\Launch Server.exe, an example settings file and the example
rem resources (a server's server.cfg and own resources are made on the player's PC, never shipped).
mkdir "%P%\Server"
copy /y "build\out\Server\Launch Server.exe" "%P%\Server\" >nul
copy /y "vi-mp\server\server.cfg.example" "%P%\Server\" >nul
robocopy "vi-mp\server\resources" "%P%\Server\resources" /E /NFL /NDL /NJH /NJS >nul

rem 3. Setup, uninstaller and update installer.
"%CMAKE%" -S installer -B build-setup -DVI_PAYLOAD="%~dp0%P%" >nul || goto failed
"%CMAKE%" --build build-setup --config Release --target vi_uninstall || goto failed
"%CMAKE%" --build build-setup --config Release --target vi_setup vi_patch || goto failed
copy /y "build-setup\out\VI-Setup.exe" "release\VI-AIO-%V%-%CHANNEL%.exe" >nul || goto failed
copy /y "build-setup\out\VI-Update-%V%.exe" "release\VI-AIO-Update-%V%-%CHANNEL%.exe" >nul || goto failed

echo.
echo  Done:
powershell -NoProfile -Command "Get-ChildItem 'release' -Filter 'VI-AIO*%V%-%CHANNEL%.exe' | ForEach-Object { (Get-FileHash $_.FullName -Algorithm SHA256).Hash + '  ' + $_.Name }" > "release\SHA256SUMS-%V%-%CHANNEL%.txt"
type "release\SHA256SUMS-%V%-%CHANNEL%.txt"
exit /b 0

:failed
echo  [ERROR] The build failed.
exit /b 1

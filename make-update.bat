@echo off
setlocal
rem ==========================================================================
rem  make-update.bat - builds VI-AIO for the current version (src\common\version.h) into
rem  Developper\release: the installer with solo (VI-SP) and multiplayer (VI-MP), one build, with the
rem  pictures of assets\. Channel: Testing (default) or Release. KIND: -Private (these pictures are
rem  ours to use, not to publish: Discord only, never GitHub); set KIND= empty for a public build.
rem    release\VI-AIO-<v><KIND>-<channel>.exe           the installer
rem    release\SHA256SUMS-<v><KIND>-<channel>.txt
rem  Needs: Visual Studio 2022, the runner files (DLLs, D3D12, dlss, fsr, Streamline,
rem  shader-replace) kept in release\runner (made once from VI_GAME_DIR\Content\App);
rem  VI-SP.exe from vi-sp\target\release. Nothing is written outside Developper.
rem ==========================================================================
cd /d "%~dp0"
for /f "tokens=3" %%v in ('findstr /c:"#define VI_VERSION_STR" src\common\version.h') do set "V=%%~v"
set "CHANNEL=Testing"
if /i "%~1"=="Release" set "CHANNEL=Release"
if not defined KIND set "KIND=-Private"
if /i "%~2"=="Public" set "KIND="
echo  ===== VI-AIO %V%%KIND%-%CHANNEL%: release build =====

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
if not exist "release\runner\D3D12\" if exist "release\payload-private\Content\App\D3D12\" robocopy "release\payload-private\Content\App" "release\runner" /E /NFL /NDL /NJH /NJS >nul
if not exist "release\runner\D3D12\" if exist "%VI_GAME_DIR%\Content\bin\D3D12\" robocopy "%VI_GAME_DIR%\Content\bin" "release\runner" /E /XF *.log *.dmp /NFL /NDL /NJH /NJS >nul
if not exist "release\runner\D3D12\" if exist "%VI_GAME_DIR%\Content\App\D3D12\" robocopy "%VI_GAME_DIR%\Content\App" "release\runner" /E /XF *.log *.dmp /NFL /NDL /NJH /NJS >nul
if not exist "%RUNNER%\D3D12\" goto failed
echo  Runner files from %RUNNER%
set "P=release\payload"
if exist "%P%" rmdir /s /q "%P%"
mkdir "%P%\Content\App"
rem The runner's folders and DLLs; VI-SP.exe from its own build, not an older runner.
robocopy "%RUNNER%" "%P%\Content\App" /E /XF launch.ps1 larp.exe IVGame.exe IVGame-LICENSE.txt loading.bmp VI-SP.exe VI-MP.exe VI-MP-App.exe VI-Browser.exe "VI-MP Game.exe" *.log *.ini /NFL /NDL /NJH /NJS >nul
copy /y "vi-sp\target\release\VI-SP.exe" "%P%\Content\App\" >nul
rem VI-MP's game program: VI-SP.exe with VI-MP's icon (same program: shared caches).
"build\tools\mp_icon.exe" "vi-sp\target\release\VI-SP.exe" "%P%\Content\App\VI-MP.exe" >nul || copy /y "vi-sp\target\release\VI-SP.exe" "%P%\Content\App\VI-MP.exe" >nul
rem The loading screen's picture (ours: assets\loading.bmp, made by src\launcher\art\make_launcher_art.py).
if exist "assets\loading.bmp" copy /y "assets\loading.bmp" "%P%\Content\App\" >nul
rem VI-MP in game: ScriptHookVI (MIT, nanoeray) and VI-MP's mod, loaded only by Content\App\VI-MP.exe.
robocopy "build\out\mp" "%P%\Content\App\mp" /E /XF *.log *.ini *.tsv /NFL /NDL /NJH /NJS >nul
copy /y "vi-mp\shvi\LICENSE" "%P%\Content\App\mp\ScriptHookVI-LICENSE.txt" >nul
rem VI-MP's starting save (used when the player has no story save): assets\saves (private builds only).
if exist "assets\saves\" robocopy "assets\saves" "%P%\Content\App\mp\saves-default" /E /NFL /NDL /NJH /NJS >nul
copy /y "vi-sp\LICENSE" "%P%\Content\App\VI-SP-LICENSE.txt" >nul
copy /y "installer\extra\README.txt" "%P%\Content\App\" >nul
copy /y "installer\extra\THIRD-PARTY.txt" "%P%\Content\App\" >nul
rem Solo mods: the README and the example mod (off until its folder is renamed ExampleMod).
mkdir "%P%\Content\mods\_ExampleMod"
copy /y "mods-example\README.txt" "%P%\Content\mods\" >nul
copy /y "build\out\mods\_ExampleMod\ExampleMod.asi" "%P%\Content\mods\_ExampleMod\" >nul
copy /y "mods-example\ExampleMod\example_mod.cpp" "%P%\Content\mods\_ExampleMod\" >nul
copy /y "build\out\VI Launcher.exe" "%P%\" >nul
rem VI-MP's menus in Content\App (the game folder: VI Launcher.exe, Content and Server only).
copy /y "build\out\VI-Browser.exe" "%P%\Content\App\VI-Browser.exe" >nul
rem Discord's Social SDK (VI-MP: friends, Rich Presence, global chat), when VI-MP was built with it.
if exist "build\out\discord_partner_sdk.dll" copy /y "build\out\discord_partner_sdk.dll" "%P%\Content\App\" >nul
rem The VI-MP dedicated server: Server\Launch Server.exe, an example settings file and the example
rem resources (a server's server.cfg and own resources are made on the player's PC, never shipped).
mkdir "%P%\Server"
copy /y "build\out\Server\Launch Server.exe" "%P%\Server\" >nul
rem The server's default loading screen: our picture and the loading music (private build).
mkdir "%P%\Server\loading"
if exist "assets\loading-server.jpg" copy /y "assets\loading-server.jpg" "%P%\Server\loading\default.jpg" >nul
if exist "assets\SplashAudio.mp3" copy /y "assets\SplashAudio.mp3" "%P%\Server\loading\default.mp3" >nul
robocopy "vi-mp\server\resources" "%P%\Server\resources" /E /NFL /NDL /NJH /NJS >nul

rem 3. Setup, uninstaller and update installer.
"%CMAKE%" -S installer -B build-setup -DVI_PAYLOAD="%~dp0%P%" >nul || goto failed
"%CMAKE%" --build build-setup --config Release --target vi_uninstall || goto failed
"%CMAKE%" --build build-setup --config Release --target vi_setup || goto failed
copy /y "build-setup\out\VI-Setup.exe" "release\VI-AIO-%V%%KIND%-%CHANNEL%.exe" >nul || goto failed

echo.
echo  Done:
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
powershell -NoProfile -Command "Compress-Archive -Path '%DS%\*' -DestinationPath 'release\VI-MP-Dedicated-Server-%V%.zip' -Force"
powershell -NoProfile -Command "Get-ChildItem 'release' -Filter 'VI-AIO*%V%%KIND%-%CHANNEL%.exe' | ForEach-Object { (Get-FileHash $_.FullName -Algorithm SHA256).Hash + '  ' + $_.Name }" > "release\SHA256SUMS-%V%%KIND%-%CHANNEL%.txt"
type "release\SHA256SUMS-%V%%KIND%-%CHANNEL%.txt"
exit /b 0

:failed
echo  [ERROR] The build failed.
exit /b 1

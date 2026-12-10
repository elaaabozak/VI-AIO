@echo off
setlocal
rem ==========================================================================
rem  make-update.bat - builds everything for the current version
rem  (src\common\version.h) into Developper\release:
rem    VI-Setup-<v>.exe            public  (neutral pictures, our music)
rem    VI-Setup-<v>-private.exe    private (your pictures; Discord only, never GitHub)
rem    VI-Update-<v>.exe           public update installer
rem    VI-Update-<v>-private.exe   private update installer (Discord only)
rem  Needs: Visual Studio 2022, the runner files in ..\VI\Content\bin
rem  (DLLs, D3D12, dlss, fsr, Streamline, shader-replace); VI-SP.exe from vi-sp\target\release.
rem ==========================================================================
cd /d "%~dp0"
for /f "tokens=3" %%v in ('findstr /c:"#define VI_VERSION_STR" src\common\version.h') do set "V=%%~v"
echo  ===== VI Launcher %V%: release build =====

set "CMAKE=cmake"
where cmake >nul 2>nul || for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "CMAKE=%%i\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"

rem 1. Launchers: private (your assets, into ..\VI) and public (no pictures).
call "%~dp0BUILD.bat" /nopause || goto failed
"%CMAKE%" -S . -B build-public -DVI_PUBLIC=ON >nul || goto failed
"%CMAKE%" --build build-public --config Release || goto failed

rem 2. Payload folders, laid out as installed.
for %%k in (public private) do (
    if exist "release\payload-%%k" rmdir /s /q "release\payload-%%k"
    mkdir "release\payload-%%k\Content\bin"
    rem The runner's folders and DLLs; VI-SP.exe from its own build, not an older runner.
    robocopy "..\VI\Content\bin" "release\payload-%%k\Content\bin" /E /XF launch.ps1 larp.exe IVGame.exe IVGame-LICENSE.txt loading.bmp VI-SP.exe /NFL /NDL /NJH /NJS >nul
    copy /y "vi-sp\target\release\VI-SP.exe" "release\payload-%%k\Content\bin\" >nul
    copy /y "vi-sp\LICENSE" "release\payload-%%k\Content\bin\VI-SP-LICENSE.txt" >nul
    copy /y "release\VI-Launcher-v1.0-FULL\README.txt" "release\payload-%%k\" >nul
    copy /y "release\VI-Launcher-v1.0-FULL\Content\bin\THIRD-PARTY.txt" "release\payload-%%k\Content\bin\" >nul
)
rem The loading screen's picture (VI-SP draws a gradient without it): private build only.
copy /y "..\VI\Content\bin\loading.bmp" "release\payload-private\Content\bin\" >nul
copy /y "build-public\out\VI Launcher.exe" "release\payload-public\" >nul
copy /y "build-public\out\VI-MP.exe" "release\payload-public\" >nul
copy /y "..\VI\VI Launcher.exe" "release\payload-private\" >nul
copy /y "..\VI\VI-MP.exe" "release\payload-private\" >nul
rem The VI-MP dedicated server: Server\Launch Server.exe and an example settings file
rem (its server.cfg, resources and discord.secret are made on the player's PC, never shipped).
for %%k in (public private) do mkdir "release\payload-%%k\Server"
copy /y "build-public\out\Server\Launch Server.exe" "release\payload-public\Server\" >nul
copy /y "..\VI\Server\Launch Server.exe" "release\payload-private\Server\" >nul
for %%k in (public private) do copy /y "src\server\server.cfg.example" "release\payload-%%k\Server\" >nul

rem 3. Setup, uninstaller and update installer for each variant.
for %%k in (public private) do (
    "%CMAKE%" -S installer -B build-setup-%%k -DVI_PAYLOAD="%~dp0release\payload-%%k" >nul || goto failed
    "%CMAKE%" --build build-setup-%%k --config Release --target vi_uninstall || goto failed
    "%CMAKE%" --build build-setup-%%k --config Release --target vi_setup vi_patch || goto failed
)
copy /y "build-setup-public\out\VI-Setup.exe" "release\VI-Setup-%V%.exe" >nul
copy /y "build-setup-public\out\VI-Update-%V%.exe" "release\VI-Update-%V%.exe" >nul
copy /y "build-setup-private\out\VI-Setup.exe" "release\VI-Setup-%V%-private.exe" >nul
copy /y "build-setup-private\out\VI-Update-%V%.exe" "release\VI-Update-%V%-private.exe" >nul

echo.
echo  Done. In release\:
dir /b "release\*%V%*.exe"
powershell -NoProfile -Command "Get-ChildItem 'release\*%V%*.exe' | ForEach-Object { (Get-FileHash $_.FullName -Algorithm SHA256).Hash + '  ' + $_.Name }" > "release\SHA256SUMS-%V%.txt"
type "release\SHA256SUMS-%V%.txt"
exit /b 0

:failed
echo  [ERROR] The build failed.
exit /b 1

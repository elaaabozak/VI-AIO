@echo off
rem PUBLISH-TESTING.bat - publishes VI 1.2.0 "Testing Only" on GitHub:
rem   1. the release build (make-update.bat: public and private setups, the private ones stay here)
rem   2. VI-MP then VI-SP committed and pushed on the branch mp-sync (main is not touched)
rem   3. the tag v1.2.0-testing and a GitHub PRE-RELEASE with the PUBLIC setup and update only
rem      (a pre-release is never "latest": the launcher's update check does not offer it)
rem Log: publish.log. Needs git (your GitHub sign-in); gh (GitHub CLI) for the upload, else the
rem release page opens in your browser with the files' folder, to drop them in.
setlocal
cd /d "%~dp0"
set "TAG=v1.2.0-testing"
set "V=1.2.0"
set "TITLE=VI 1.2.0 - Testing Only (VI-MP 0.1.0)"
set "LOG=%~dp0publish.log"
echo ===== PUBLISH %TAG% %DATE% %TIME% ===== > "%LOG%"

for /f %%b in ('git rev-parse --abbrev-ref HEAD') do set "B1=%%b"
for /f %%b in ('git -C vi-mp rev-parse --abbrev-ref HEAD') do set "B2=%%b"
if not "%B1%"=="mp-sync" (echo VI-SP is not on the branch mp-sync ^(%B1%^) >> "%LOG%" & goto failed)
if not "%B2%"=="mp-sync" (echo VI-MP is not on the branch mp-sync ^(%B2%^) >> "%LOG%" & goto failed)

echo [1/4] Release build (make-update.bat, a few minutes)...
call "%~dp0make-update.bat" >> "%LOG%" 2>&1 || goto failed
if not exist "release\Setup\Public\VI-Setup-%V%-public.exe" goto failed
powershell -NoProfile -Command "Get-ChildItem 'release\Setup\Public','release\Update\Public' -Filter '*%V%*.exe' | ForEach-Object { (Get-FileHash $_.FullName -Algorithm SHA256).Hash + '  ' + $_.Name }" > "release\SHA256SUMS-%V%-public.txt"

(
echo VI-MP 0.1.0 ^(testing^): FiveM-style menu, Discord sign-in, server list, friends, bans
echo.
echo - Client: side bar ^(Profile, Servers, Friends, Lobby, Settings^), Initialisation screen with Discord
echo   sign-in ^(implicit grant, no secret^), Discord pictures, public ^(master list^) and recent servers with
echo   live INFO, friends kept by Discord id, HWID for bans, Russian
echo - Server: Discord tokens checked with Discord ^(no central service^), bans by Discord id + IP + PC
echo   ^(bans.txt, ban/unban/bans^), master server list ^(master = 1, heartbeats checked with INFO^)
echo.
echo Co-Authored-By: Claude Opus 5.5 ^<noreply@anthropic.com^>
echo Claude-Session: https://claude.ai/code/session_01XYVjNb67u2JsQE1M6M7KJo
) > "%TEMP%\vimp-commit.txt"
(
echo VI 1.2.0 ^(testing^): VI-MP 0.1.0, faster menus, Russian, release as pre-release
echo.
echo - Launcher: square soft shapes and blurs cached ^(smooth VI-MP^), real blurred background, our own
echo   VI-MP card pictures, Russian ^(UI, settings, loading screen^), VI-MP starts only from VI Launcher
echo - VI-MP 0.1.0 ^(vi-mp submodule^)
echo - CI: submodules checked out; a tag with a suffix ^(v1.2.0-testing^) is published as a pre-release
echo - DEV-INSTALL.bat, BACKUP.bat, PUBLISH-TESTING.bat
echo.
echo Co-Authored-By: Claude Opus 5.5 ^<noreply@anthropic.com^>
echo Claude-Session: https://claude.ai/code/session_01XYVjNb67u2JsQE1M6M7KJo
) > "%TEMP%\visp-commit.txt"

echo [2/4] VI-MP: commit and push (mp-sync)...
git -C vi-mp add CMakeLists.txt README.md client docs plugin server >> "%LOG%" 2>&1 || goto failed
git -C vi-mp commit -F "%TEMP%\vimp-commit.txt" >> "%LOG%" 2>&1
git -C vi-mp push origin mp-sync >> "%LOG%" 2>&1 || goto failed

echo [3/4] VI-SP: commit and push (mp-sync)...
git add .gitignore CMakeLists.txt TODO.md make-update.bat DEV-INSTALL.bat BACKUP.bat PUBLISH-TESTING.bat .github/workflows/windows-release.yml docs/releases installer/extra/THIRD-PARTY.txt src/common/version.h src/common/version.rc src/launcher/launcher.cpp src/launcher/lang_ru.inc src/launcher/settings_ru.inc src/launcher/art vi-sp/crates/vi-sp-hle/src/modules/vi_loading.rs vi-mp >> "%LOG%" 2>&1 || goto failed
git commit -F "%TEMP%\visp-commit.txt" >> "%LOG%" 2>&1
git push origin mp-sync >> "%LOG%" 2>&1 || goto failed

echo [4/4] Tag %TAG% and the pre-release...
git tag -a %TAG% -m "%TITLE%" >> "%LOG%" 2>&1
git push origin %TAG% >> "%LOG%" 2>&1 || goto failed
set "FILES="release\Setup\Public\VI-Setup-%V%-public.exe" "release\Update\Public\VI-Update-%V%-public.exe" "release\SHA256SUMS-%V%-public.txt""
where gh >nul 2>nul || goto browser
gh release create %TAG% --repo elaaabozak/VI-SP --prerelease --verify-tag --title "%TITLE%" --notes-file docs\releases\1.2.0-testing.md %FILES% >> "%LOG%" 2>&1 && goto done
rem Already made by the CI (the tag's push): its files and text added to it.
gh release upload %TAG% --repo elaaabozak/VI-SP --clobber %FILES% >> "%LOG%" 2>&1 || goto browser
gh release edit %TAG% --repo elaaabozak/VI-SP --prerelease --title "%TITLE%" --notes-file docs\releases\1.2.0-testing.md >> "%LOG%" 2>&1 || goto browser
goto done

:browser
echo No GitHub CLI: the release page opens; drop the 3 files of the folder that opens. >> "%LOG%"
start "" "https://github.com/elaaabozak/VI-SP/releases/new?tag=%TAG%&prerelease=1"
start "" explorer /select,"%~dp0release\Setup\Public\VI-Setup-%V%-public.exe"
echo.
echo  Code pushed and tag %TAG% made. On the page that opened: title "%TITLE%",
echo  text from docs\releases\1.2.0-testing.md, tick "Set as a pre-release", drop:
echo    release\Setup\Public\VI-Setup-%V%-public.exe
echo    release\Update\Public\VI-Update-%V%-public.exe
echo    release\SHA256SUMS-%V%-public.txt
echo PUBLISH OK (release page to finish in the browser) >> "%LOG%"
pause
exit /b 0

:done
echo PUBLISH OK >> "%LOG%"
echo.
echo  PUBLISH OK: https://github.com/elaaabozak/VI-SP/releases/tag/%TAG%
pause
exit /b 0

:failed
echo PUBLISH FAILED >> "%LOG%"
echo.
echo  PUBLISH FAILED (see publish.log)
pause
exit /b 1

@echo off
rem MAIN-UPDATE.bat - puts the work of the branch mp-sync on main (what GitHub shows first).
rem   VI-MP: mp-sync merged into main (main keeps its own commits, e.g. README edits made on GitHub).
rem   VI-SP: main keeps its short history: ONE new commit on top of main with mp-sync's files,
rem          vi-mp pointing at VI-MP's new main. The working folder and the branch mp-sync are not touched.
rem Log: main-update.log
setlocal
cd /d "%~dp0"
set "LOG=%~dp0main-update.log"
echo ===== MAIN UPDATE %DATE% %TIME% ===== > "%LOG%"
set "MSG=%TEMP%\main-msg.txt"
>"%MSG%" echo VI-AIO 1.3.0 / VI-MP 0.1.3 (testing): vehicle sync after reconnect, clean arrival, no map icons, money or slow motion online
>>"%MSG%" echo.
>>"%MSG%" echo Vehicles kept where they were left (server tracks them), made only near the player and put on the ground;
>>"%MSG%" echo loading screen until the world is clean; ScriptHookVI native blocks for map icons, slow motion and the money HUD; client Lua.
>>"%MSG%" echo.
>>"%MSG%" echo Co-Authored-By: Claude Opus 5.5 ^<noreply@anthropic.com^>

rem --- VI-MP: merge mp-sync into main (detached: no local branch moved) ---
git -C vi-mp fetch origin >> "%LOG%" 2>&1 || goto failed
git -C vi-mp checkout --detach origin/main >> "%LOG%" 2>&1 || goto failed
rem On a conflict (a README edited on GitHub and here) the merge STOPS (no side is chosen for you):
rem bring the GitHub edits into mp-sync first, then run this again.
git -C vi-mp merge --no-edit -F "%MSG%" mp-sync >> "%LOG%" 2>&1 || goto vimpfail
git -C vi-mp push origin HEAD:main >> "%LOG%" 2>&1 || goto vimpfail
for /f %%s in ('git -C vi-mp rev-parse HEAD') do set "VIMP=%%s"
git -C vi-mp checkout mp-sync >> "%LOG%" 2>&1
>>"%LOG%" echo VI-MP main: %VIMP%

rem --- VI-SP: one commit on main with mp-sync's files ---
git fetch origin >> "%LOG%" 2>&1 || goto failed
set "GIT_INDEX_FILE=%TEMP%\vi-main.index"
if exist "%GIT_INDEX_FILE%" del "%GIT_INDEX_FILE%"
git read-tree origin/mp-sync >> "%LOG%" 2>&1 || goto failed
git update-index --cacheinfo 160000,%VIMP%,vi-mp >> "%LOG%" 2>&1 || goto failed
rem main keeps its own CI file (edited on GitHub; this PC's copy may be older).
for /f %%w in ('git rev-parse origin/main:.github/workflows/windows-release.yml') do set "WF=%%w"
if defined WF git update-index --cacheinfo 100644,%WF%,.github/workflows/windows-release.yml >> "%LOG%" 2>&1
for /f %%t in ('git write-tree') do set "TREE=%%t"
set "GIT_INDEX_FILE="
del "%TEMP%\vi-main.index" 2>nul
for /f %%c in ('git commit-tree %TREE% -p origin/main -F "%MSG%"') do set "NEWC=%%c"
if "%NEWC%"=="" goto failed
git push origin %NEWC%:refs/heads/main >> "%LOG%" 2>&1 || goto failed
>>"%LOG%" echo VI-SP main: %NEWC%
>>"%LOG%" echo MAIN UPDATE OK
exit /b 0

:vimpfail
git -C vi-mp merge --abort >> "%LOG%" 2>&1
git -C vi-mp checkout mp-sync >> "%LOG%" 2>&1
:failed
set "GIT_INDEX_FILE="
>>"%LOG%" echo MAIN UPDATE FAILED
echo MAIN UPDATE FAILED (see main-update.log)
pause
exit /b 1

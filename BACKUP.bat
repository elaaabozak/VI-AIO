@echo off
rem BACKUP.bat - a private copy of all our code, on this PC (in case GitHub goes away).
rem   1. git bundles of VI-SP and VI-MP: every branch, tag and commit (restore: git clone <file>.bundle)
rem   2. the whole folder as it is now, uncommitted work and local files included, without the builds
rem Where: D:\VI-Backups (or the folder given: BACKUP.bat E:\MyBackups). Log: backup.log
setlocal
cd /d "%~dp0"
set "DEST=D:\VI-Backups"
if not "%~1"=="" set "DEST=%~1"
for /f %%i in ('powershell -NoProfile -Command "Get-Date -Format yyyy-MM-dd_HH-mm"') do set "STAMP=%%i"
if not exist "%DEST%" mkdir "%DEST%"
set "LOG=%~dp0backup.log"
echo VI backup %STAMP% to %DEST% > "%LOG%"

echo [1/3] VI-SP history (git bundle)...
git bundle create "%DEST%\VI-SP_%STAMP%.bundle" --all >> "%LOG%" 2>&1 || goto failed
echo [2/3] VI-MP history (git bundle)...
git -C vi-mp bundle create "%DEST%\VI-MP_%STAMP%.bundle" --all >> "%LOG%" 2>&1 || goto failed
echo [3/3] The whole folder (zip, without the builds)...
pushd ..
tar -a -c -f "%DEST%\Developper_%STAMP%.zip" ^
  --exclude "Developper/build" --exclude "Developper/build-*" --exclude "Developper/release" ^
  --exclude "Developper/vi-sp/target" --exclude "Developper/vi-mp/build" --exclude "*.log" ^
  --exclude "discord.secret" "Developper" >> "%LOG%" 2>&1
set "ERR=%ERRORLEVEL%"
popd
if not "%ERR%"=="0" goto failed

dir /-c "%DEST%\*%STAMP%*" >> "%LOG%"
echo BACKUP OK: %DEST% >> "%LOG%"
echo.
echo BACKUP OK: %DEST%
echo Copy that folder to a USB drive or your own cloud too, to keep a copy outside this PC.
if /i "%~2"=="/pause" pause
exit /b 0

:failed
echo BACKUP FAILED (see backup.log) >> "%LOG%"
echo BACKUP FAILED (see backup.log)
pause
exit /b 1

@echo off
rem SHIP.bat - the code to GitHub: PUSH-CODE.bat (branch mp-sync), then MAIN-UPDATE.bat (main).
cd /d "%~dp0"
call "%~dp0PUSH-CODE.bat" || exit /b 1
call "%~dp0MAIN-UPDATE.bat" || exit /b 1
echo SHIP OK

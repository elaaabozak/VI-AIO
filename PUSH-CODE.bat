@echo off
rem PUSH-CODE.bat - sends the code to GitHub (branch mp-sync of VI-MP, then VI-SP; main is not touched).
rem Commits the changes of the files git already follows (and the new ones named below); builds,
rem logs, release\ and secrets stay out (.gitignore). The commit message is push-message.txt (not
rem committed; "Update" without it). Log: push.log
setlocal
cd /d "%~dp0"
set "LOG=%~dp0push.log"
echo ===== PUSH %DATE% %TIME% ===== > "%LOG%"
set "MSGFILE=%TEMP%\push-msg.txt"
if exist "%~dp0push-message.txt" (copy /y "%~dp0push-message.txt" "%MSGFILE%" >nul) else (>"%MSGFILE%" echo Update)
>>"%MSGFILE%" echo.
>>"%MSGFILE%" echo Co-Authored-By: Claude Opus 5.5 ^<noreply@anthropic.com^>
>>"%MSGFILE%" echo Claude-Session: https://claude.ai/code/session_01XYVjNb67u2JsQE1M6M7KJo

for /f %%b in ('git rev-parse --abbrev-ref HEAD') do set "B1=%%b"
for /f %%b in ('git -C vi-mp rev-parse --abbrev-ref HEAD') do set "B2=%%b"
>>"%LOG%" echo VI-SP on %B1%, VI-MP on %B2%
if not "%B1%"=="mp-sync" goto failed
if not "%B2%"=="mp-sync" goto failed

git -C vi-mp add -u >> "%LOG%" 2>&1 || goto failed
rem New files of the code folders too (.gitignore keeps builds, logs and secrets out).
git -C vi-mp add client plugin server shvi docs >> "%LOG%" 2>&1
git -C vi-mp diff --cached --quiet || git -C vi-mp commit -F "%MSGFILE%" >> "%LOG%" 2>&1
git -C vi-mp push origin mp-sync >> "%LOG%" 2>&1 || goto failed

rem Our TODO stays on this PC only (in .gitignore): taken off GitHub, the file itself kept.
git rm --cached --ignore-unmatch -q TODO.md >> "%LOG%" 2>&1
git add -u >> "%LOG%" 2>&1 || goto failed
rem New files of the code folders too (.gitignore keeps builds, logs, assets and secrets out).
git add src branding docs installer mods-example >> "%LOG%" 2>&1
rem Our scripts next to this one (new ones too).
git add -- *.bat >> "%LOG%" 2>&1
git add vi-mp >> "%LOG%" 2>&1
git diff --cached --quiet || git commit -F "%MSGFILE%" >> "%LOG%" 2>&1
git push origin mp-sync >> "%LOG%" 2>&1 || goto failed
git log -1 --oneline >> "%LOG%" 2>&1
>>"%LOG%" echo PUSH OK
exit /b 0

:failed
>>"%LOG%" echo PUSH FAILED
echo PUSH FAILED (see push.log)
pause
exit /b 1

@echo off
rem push-wiki.bat - puts the VI-AIO docs on the GitHub wiki (elaaabozak/VI-AIO.wiki).
rem Each run: gets the wiki (a copy in %LOCALAPPDATA%\VI-AIO-wiki), copies the pages from the docs below,
rem commits and pushes. The wiki's own Home page is kept if it already exists (ours is used otherwise);
rem the sidebar lists every page. Log: push-wiki.log (next to this file).
rem   docs\wiki\commands.md                   -> Commands
rem   vi-mp\server\resources\README.md        -> Scripting-Resources
rem   VI-MP-Resources\README.md               -> Resource-Pack
rem   docs\releases\1.3.0.md                  -> Release-1.3.0
rem   docs\wiki\Home.md, docs\wiki\_Sidebar.md
setlocal
cd /d "%~dp0"
set "DOCS=%~dp0"
set "ROOT=%~dp0..\.."
set "LOG=%~dp0push-wiki.log"
set "REMOTE=https://github.com/elaaabozak/VI-AIO.wiki.git"
set "WIKI=%LOCALAPPDATA%\VI-AIO-wiki"
echo ===== WIKI %DATE% %TIME% ===== > "%LOG%"

where git >nul 2>&1 || (echo Git is not installed or not in PATH. & goto failed)

if not exist "%WIKI%\.git" (
    echo Getting the wiki from GitHub...
    git clone "%REMOTE%" "%WIKI%" >> "%LOG%" 2>&1 || goto failed
) else (
    git -C "%WIKI%" pull --rebase >> "%LOG%" 2>&1 || goto failed
)

echo Copying the pages...
copy /y "%DOCS%commands.md" "%WIKI%\Commands.md" >> "%LOG%" 2>&1 || goto failed
copy /y "%ROOT%\vi-mp\server\resources\README.md" "%WIKI%\Scripting-Resources.md" >> "%LOG%" 2>&1 || goto failed
copy /y "%ROOT%\VI-MP-Resources\README.md" "%WIKI%\Resource-Pack.md" >> "%LOG%" 2>&1 || goto failed
copy /y "%ROOT%\docs\releases\1.3.0.md" "%WIKI%\Release-1.3.0.md" >> "%LOG%" 2>&1 || goto failed
copy /y "%DOCS%_Sidebar.md" "%WIKI%\_Sidebar.md" >> "%LOG%" 2>&1 || goto failed
if not exist "%WIKI%\Home.md" copy /y "%DOCS%Home.md" "%WIKI%\Home.md" >> "%LOG%" 2>&1

git -C "%WIKI%" add -A >> "%LOG%" 2>&1 || goto failed
git -C "%WIKI%" diff --cached --quiet && (
    echo Nothing new for the wiki.
    >>"%LOG%" echo Nothing to commit
    goto done
)
set "MSGFILE=%TEMP%\vi-wiki-msg.txt"
>"%MSGFILE%" echo Update the wiki from the docs
>>"%MSGFILE%" echo.
>>"%MSGFILE%" echo Co-Authored-By: Claude Opus 5.5 ^<noreply@anthropic.com^>
>>"%MSGFILE%" echo Claude-Session: https://claude.ai/code/session_019ssn7MuvCeVA2cEgoCFFpC
git -C "%WIKI%" commit -F "%MSGFILE%" >> "%LOG%" 2>&1 || goto failed
echo Sending to GitHub...
git -C "%WIKI%" push >> "%LOG%" 2>&1 || goto failed

:done
>>"%LOG%" echo WIKI OK
echo WIKI OK: https://github.com/elaaabozak/VI-AIO/wiki
pause
exit /b 0

:failed
>>"%LOG%" echo WIKI FAILED
echo WIKI FAILED (see push-wiki.log).
pause
exit /b 1

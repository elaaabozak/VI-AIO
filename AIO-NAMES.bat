@echo off
rem AIO-NAMES.bat (one time): the 1.2.0 build already made, copied under its VI-AIO names
rem (make-update.bat now writes those names itself). Then opens the public files' folder.
setlocal
cd /d "%~dp0release"
set "V=1.2.0"
set "C=Testing"
copy /y "Setup\Public\VI-Setup-%V%-public.exe" "Setup\Public\VI-AIO-%V%-%C%.exe" >nul || goto failed
copy /y "Update\Public\VI-Update-%V%-public.exe" "Update\Public\VI-AIO-Update-%V%-%C%.exe" >nul || goto failed
copy /y "Setup\Private\VI-Setup-%V%-private.exe" "Setup\Private\VI-AIO-%V%-Private-%C%.exe" >nul || goto failed
copy /y "Update\Private\VI-Update-%V%-private.exe" "Update\Private\VI-AIO-Update-%V%-Private-%C%.exe" >nul || goto failed
powershell -NoProfile -Command "Get-ChildItem 'Setup\Public','Update\Public' -Filter 'VI-AIO*%V%*%C%.exe' | ForEach-Object { (Get-FileHash $_.FullName -Algorithm SHA256).Hash + '  ' + $_.Name }" > "SHA256SUMS-%V%-%C%.txt"
powershell -NoProfile -Command "Get-ChildItem 'Setup','Update' -Recurse -Filter 'VI-AIO*%V%*%C%.exe' | ForEach-Object { (Get-FileHash $_.FullName -Algorithm SHA256).Hash + '  ' + $_.Name }" > "SHA256SUMS-%V%-%C%-all.txt"
type "SHA256SUMS-%V%-%C%-all.txt" > "%~dp0aio-names.log"
echo AIO NAMES OK >> "%~dp0aio-names.log"
start "" explorer "%~dp0release\Setup\Public"
exit /b 0
:failed
echo AIO NAMES FAILED >> "%~dp0aio-names.log"
pause
exit /b 1

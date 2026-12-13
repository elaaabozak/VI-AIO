@echo off
setlocal
rem ==========================================================================
rem  VI Launcher - one double-click build
rem  Requires  : Visual Studio 2022 (Community is enough) with the
rem              "Desktop development with C++" workload (CMake and Windows SDK included).
rem
rem  Result    : build\out\VI Launcher.exe, VI-Browser.exe, Server\ (copy them next to Content).
rem  Build files go to Developper\build (nothing to change there).
rem  This file lives in Developper\ with src\ and CMakeLists.txt.
rem  Option    : BUILD.bat /nopause  (no pause at the end, for scripts)
rem ==========================================================================

cd /d "%~dp0"
set "NOPAUSE="
if /i "%~1"=="/nopause" set "NOPAUSE=1"
echo.
echo  ===== VI Launcher: build =====
echo.

rem --- 1. Find CMake (in PATH, otherwise the one shipped with Visual Studio) ---
set "CMAKE=cmake"
where cmake >nul 2>nul
if %errorlevel%==0 goto cmake_ok

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vs
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR goto no_vs
set "CMAKE=%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" goto no_cmake

:cmake_ok
rem --- 2. Configure: first time only (CMake then updates itself) ---
rem An old build folder configured for C:\BOZAK (before the reorganization) is recreated.
if exist "build\CMakeCache.txt" (
    findstr /i /r /c:"^CMAKE_HOME_DIRECTORY:INTERNAL=.*Developper$" "build\CMakeCache.txt" >nul || rmdir /s /q "build"
)
if exist "build\CMakeCache.txt" goto build
echo  [1/2] Configuring the project (first time only)...
"%CMAKE%" -S . -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 goto failed

:build
echo.
echo  [2/2] Optimized build (Release, all CPU cores)...
"%CMAKE%" --build build --config Release --parallel
if errorlevel 1 goto failed

echo.
echo  Done! The launcher is ready here:
echo    %~dp0build\out\VI Launcher.exe
echo  Copy VI Launcher.exe, VI-Browser.exe and Server\ next to your game's Content folder.
echo.
if not defined NOPAUSE pause
exit /b 0

:no_vs
echo  [ERROR] Visual Studio 2022 not found.
echo  Install "Visual Studio 2022 Community" with the
echo  "Desktop development with C++" workload, then run BUILD.bat again.
if not defined NOPAUSE pause
exit /b 1

:no_cmake
echo  [ERROR] CMake not found in Visual Studio.
echo  In "Visual Studio Installer" ^> Modify ^> Individual components,
echo  tick "C++ CMake tools for Windows", then run BUILD.bat again.
if not defined NOPAUSE pause
exit /b 1

:failed
echo.
echo  [ERROR] The build failed. Copy the messages above
echo  and send them for diagnosis.
if not defined NOPAUSE pause
exit /b 1

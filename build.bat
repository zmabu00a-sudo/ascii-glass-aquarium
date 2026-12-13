@echo off
setlocal enabledelayedexpansion

cd /d "%~dp0"

echo ============================================================
echo   ASCII Glass Aquarium - Single-EXE Release Build
echo ============================================================

set "CXX="
set "WINDRES="
set "USE_MSVC=0"

:: 1. Check g++ in PATH
where g++ >nul 2>&1
if %ERRORLEVEL%==0 (
    set "CXX=g++"
    set "WINDRES=windres"
)

:: 2. Auto-discover WinLibs MinGW-w64 installed via winget or common dirs
set "MINGW_BIN="
if "%CXX%"=="" (
    for /d %%D in ("%LOCALAPPDATA%\Microsoft\WinGet\Packages\BrechtSanders.WinLibs*") do (
        if exist "%%~D\mingw64\bin\g++.exe" (
            set "MINGW_BIN=%%~D\mingw64\bin"
        )
    )
)
if "%CXX%"=="" if "%MINGW_BIN%"=="" (
    for %%P in ("C:\msys64\ucrt64\bin" "C:\msys64\mingw64\bin" "C:\mingw64\bin") do (
        if exist "%%~P\g++.exe" (
            set "MINGW_BIN=%%~P"
        )
    )
)
if not "%MINGW_BIN%"=="" (
    set "PATH=%MINGW_BIN%;!PATH!"
    set "CXX=%MINGW_BIN%\g++.exe"
    set "WINDRES=%MINGW_BIN%\windres.exe"
)

:: 3. Fallback to MSVC cl.exe if already in Developer Command Prompt
if "%CXX%"=="" (
    where cl >nul 2>&1
    if %ERRORLEVEL%==0 (
        set "USE_MSVC=1"
    )
)

if "%CXX%"=="" if "%USE_MSVC%"=="0" (
    echo [ERROR] No C++ compiler found: g++ or cl.exe
    echo Please install MinGW-w64 WinLibs: winget install BrechtSanders.WinLibs.POSIX.UCRT
    exit /b 1
)

if not exist build mkdir build

if "%USE_MSVC%"=="1" (
    echo [Toolchain] MSVC cl.exe
    rc /nologo /fo build\app.res assets\app.rc
    if errorlevel 1 exit /b 1

    cl /nologo /std:c++17 /O2 /MT /utf-8 /EHsc /W3 ^
        /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /DWINVER=0x0A00 /D_WIN32_WINNT=0x0A00 ^
        /Isrc /Iassets /Fo:build\ /Fe:AsciiAquarium.exe ^
        src\main.cpp ^
        src\core\Localization.cpp ^
        src\core\ResourceMonitor.cpp ^
        src\storage\JsonStorage.cpp ^
        src\wallpaper\WorkerWHost.cpp ^
        src\wallpaper\AutoPause.cpp ^
        src\input\DesktopHooks.cpp ^
        src\audio\ProceduralAudio.cpp ^
        src\sim\Creatures.cpp ^
        src\sim\FoodBox.cpp ^
        src\sim\AquariumSim.cpp ^
        src\render\AquariumRenderer.cpp ^
        src\ui\TrayIcon.cpp ^
        src\ui\ControlWindow.cpp ^
        build\app.res ^
        /link /SUBSYSTEM:WINDOWS ^
        d2d1.lib dwrite.lib windowscodecs.lib winmm.lib psapi.lib shell32.lib ole32.lib uuid.lib dwmapi.lib wtsapi32.lib comctl32.lib gdi32.lib user32.lib advapi32.lib
    if errorlevel 1 exit /b 1
) else (
    echo [Toolchain] MinGW-w64 g++: %CXX%
    "%WINDRES%" -I assets assets\app.rc -O coff -o build\app.res
    if errorlevel 1 exit /b 1

    "%CXX%" -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter ^
        -finput-charset=UTF-8 -fexec-charset=UTF-8 ^
        -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 ^
        -Isrc -Iassets ^
        src\main.cpp ^
        src\core\Localization.cpp ^
        src\core\ResourceMonitor.cpp ^
        src\storage\JsonStorage.cpp ^
        src\wallpaper\WorkerWHost.cpp ^
        src\wallpaper\AutoPause.cpp ^
        src\input\DesktopHooks.cpp ^
        src\audio\ProceduralAudio.cpp ^
        src\sim\Creatures.cpp ^
        src\sim\FoodBox.cpp ^
        src\sim\AquariumSim.cpp ^
        src\render\AquariumRenderer.cpp ^
        src\ui\TrayIcon.cpp ^
        src\ui\ControlWindow.cpp ^
        build\app.res ^
        -o AsciiAquarium.exe ^
        -mwindows -municode -static -static-libgcc -static-libstdc++ -s ^
        -ld2d1 -ldwrite -lwindowscodecs -lwinmm -lpsapi -lshell32 -lole32 -luuid -ldwmapi -lwtsapi32 -lcomctl32 -lgdi32 -luser32 -ladvapi32
    if errorlevel 1 exit /b 1
)

echo.
echo [SUCCESS] Built AsciiAquarium.exe
for %%I in (AsciiAquarium.exe) do echo [SIZE] %%~zI bytes
endlocal
exit /b 0

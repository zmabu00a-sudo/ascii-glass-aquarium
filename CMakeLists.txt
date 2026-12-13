cmake_minimum_required(VERSION 3.18)
project(AsciiAquarium VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SOURCES
    src/main.cpp
    src/core/Localization.cpp
    src/core/ResourceMonitor.cpp
    src/storage/JsonStorage.cpp
    src/wallpaper/WorkerWHost.cpp
    src/wallpaper/AutoPause.cpp
    src/input/DesktopHooks.cpp
    src/audio/ProceduralAudio.cpp
    src/sim/Creatures.cpp
    src/sim/FoodBox.cpp
    src/sim/AquariumSim.cpp
    src/render/AquariumRenderer.cpp
    src/ui/TrayIcon.cpp
    src/ui/ControlWindow.cpp
    assets/app.rc
)

add_executable(AsciiAquarium WIN32 ${SOURCES})

target_include_directories(AsciiAquarium PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/assets
)

target_compile_definitions(AsciiAquarium PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
)

if(MSVC)
    target_compile_options(AsciiAquarium PRIVATE /W4 /O2 /MT /utf-8 /EHsc)
    target_link_options(AsciiAquarium PRIVATE /SUBSYSTEM:WINDOWS)
else()
    # MinGW-w64 GCC / Clang
    target_compile_options(AsciiAquarium PRIVATE
        -O2
        -Wall
        -Wextra
        -Wno-unused-parameter
        -finput-charset=UTF-8
        -fexec-charset=UTF-8
    )
    target_link_options(AsciiAquarium PRIVATE
        -mwindows
        -municode
        -static
        -static-libgcc
        -static-libstdc++
        -s
    )
endif()

target_link_libraries(AsciiAquarium PRIVATE
    d2d1
    dwrite
    windowscodecs
    winmm
    psapi
    shell32
    ole32
    uuid
    dwmapi
    wtsapi32
    comctl32
    gdi32
    user32
    advapi32
)

cmake_minimum_required(VERSION 3.21)
cmake_policy(SET CMP0091 NEW)

project(ZaYuCursorHalo LANGUAGES CXX RC)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

set(ZAYU_CORE_SOURCES
    src/core/base.cpp
    src/core/keys.cpp
    src/core/settings.cpp
    src/core/key_display_core.cpp
    src/core/trail_raster.cpp
    src/core/input_hooks.cpp
    src/core/sound.cpp
)

set(ZAYU_APP_SOURCES
    src/main.cpp
    src/app.cpp
    src/gfx/theme.cpp
    src/gfx/draw.cpp
    src/gfx/keycaps.cpp
    src/effects/halo_overlay.cpp
    src/effects/key_overlay.cpp
    src/effects/trail_overlay.cpp
    src/effects/click_ripples.cpp
    src/effects/timer_widget.cpp
    src/ui/settings_window.cpp
    src/ui/settings_pages.cpp
    src/ui/tray_panel.cpp
    src/app.rc
    res/tray_active.ico
    res/tray_paused.ico
    res/dseg7-modern.ttf
)

add_executable(ZaYuCursorHalo WIN32 ${ZAYU_CORE_SOURCES} ${ZAYU_APP_SOURCES})
target_include_directories(ZaYuCursorHalo PRIVATE src third_party/minimp3)
target_compile_features(ZaYuCursorHalo PRIVATE cxx_std_17)
target_compile_options(ZaYuCursorHalo PRIVATE
    /utf-8
    /W4
    /permissive-
    /EHsc
    /O2
    /Gy
    /Gw
)
target_compile_definitions(ZaYuCursorHalo PRIVATE
    UNICODE
    _UNICODE
    WINVER=0x0601
    _WIN32_WINNT=0x0601
    NTDDI_VERSION=0x06010000
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)
target_link_libraries(ZaYuCursorHalo PRIVATE
    gdiplus
    comdlg32
    shell32
    ole32
    user32
    gdi32
    advapi32
    winmm
)
# The manifest is embedded from src/app.rc. Disable MSBuild's generated copy.
target_link_options(ZaYuCursorHalo PRIVATE
    /MANIFEST:NO
    /SUBSYSTEM:WINDOWS,6.01
    /DYNAMICBASE
    /NXCOMPAT
    /OPT:REF
    /OPT:ICF
)
set_target_properties(ZaYuCursorHalo PROPERTIES OUTPUT_NAME "ZaYuCursorHalo")

if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/tests.cpp")
    add_executable(ZaYuCursorHaloTests
        tests/tests.cpp
        src/core/base.cpp
        src/core/keys.cpp
        src/core/settings.cpp
        src/core/key_display_core.cpp
        src/core/trail_raster.cpp
        src/gfx/theme.cpp
        src/gfx/draw.cpp
    )
    target_include_directories(ZaYuCursorHaloTests PRIVATE src)
    target_compile_features(ZaYuCursorHaloTests PRIVATE cxx_std_17)
    target_compile_options(ZaYuCursorHaloTests PRIVATE /utf-8 /W4 /permissive- /EHsc /O2)
    target_compile_definitions(ZaYuCursorHaloTests PRIVATE
        UNICODE
        _UNICODE
        WINVER=0x0601
        _WIN32_WINNT=0x0601
        NTDDI_VERSION=0x06010000
        NOMINMAX
        WIN32_LEAN_AND_MEAN
    )
    target_link_libraries(ZaYuCursorHaloTests PRIVATE gdiplus shell32 ole32 gdi32 user32 advapi32)
    target_link_options(ZaYuCursorHaloTests PRIVATE /SUBSYSTEM:CONSOLE,6.01 /MANIFEST:NO)
    set_target_properties(ZaYuCursorHaloTests PROPERTIES OUTPUT_NAME "ZaYuCursorHaloTests")
endif()

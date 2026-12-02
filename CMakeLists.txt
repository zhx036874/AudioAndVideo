cmake_minimum_required(VERSION 3.20)
project(Lumina VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_definitions(_WIN32_WINNT=0x0A00 WINVER=0x0A00 UNICODE _UNICODE NOMINMAX)
endif()

# Windows 播放器保持原样：Media Foundation + Win32。Linux 上不编译这一支。
if(WIN32)
    add_library(lumina_core STATIC
        src/Log.cpp
        src/Util.cpp
        src/Playlist.cpp
        src/Settings.cpp
        src/RemoteMedia.cpp
    )
    target_include_directories(lumina_core PUBLIC include)
    target_link_libraries(lumina_core PUBLIC ole32 propsys shell32 shlwapi ws2_32)
    if(MSVC)
        target_compile_options(lumina_core PRIVATE /utf-8 /W4 /permissive- /EHsc)
    endif()

    add_executable(Lumina WIN32
        src/main.cpp
        src/Player.cpp
        src/MainWindow.cpp
        src/SelfTest.cpp
        resources/Lumina.rc
    )
    target_include_directories(Lumina PRIVATE include resources)
    target_link_libraries(Lumina PRIVATE lumina_core
        mfplat mf mfuuid evr strmiids
        gdiplus dwmapi comctl32 comdlg32 Magnification
        ole32 oleaut32 uuid user32 gdi32
        propsys shell32 shlwapi
    )
    if(MSVC)
        target_compile_options(Lumina PRIVATE /utf-8 /W4 /permissive- /EHsc)
        # 清单由 resources/Lumina.rc 嵌入，避免链接器再生成一份同 ID 清单。
        target_link_options(Lumina PRIVATE "/MANIFEST:NO")
    endif()
    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT Lumina)

    add_executable(lumina_tests tests/test_core.cpp)
    target_link_libraries(lumina_tests PRIVATE lumina_core)
    if(MSVC)
        target_compile_options(lumina_tests PRIVATE /utf-8 /W4 /permissive- /EHsc)
    endif()

    enable_testing()
    add_test(NAME core COMMAND lumina_tests)
endif()

option(LUMINA_BUILD_QT "构建可在 Linux 上编译的 Qt 播放器" ON)
set(LUMINA_QT_AVAILABLE OFF)
if(LUMINA_BUILD_QT)
    find_package(Qt6 QUIET COMPONENTS Widgets Multimedia MultimediaWidgets)
    if(Qt6_FOUND)
        set(LUMINA_QT_AVAILABLE ON)
        add_subdirectory(qt)
    else()
        message(STATUS "LuminaQt: 未找到 Qt6（Widgets、Multimedia、MultimediaWidgets），已跳过。")
    endif()
endif()

if(NOT WIN32 AND NOT LUMINA_QT_AVAILABLE)
    message(FATAL_ERROR
        "Linux 上需要 Qt6 的 Widgets、Multimedia、MultimediaWidgets。\n"
        "见 docs/Linux与Qt.md。也可以指定 -DCMAKE_PREFIX_PATH=Qt 安装目录。")
endif()

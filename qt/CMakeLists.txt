if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.20)
    project(LuminaQt VERSION 1.1.0 LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia MultimediaWidgets)
endif()

set(CMAKE_AUTOMOC ON)

qt_add_executable(LuminaQt
    src/main.cpp
    src/MainWindow.h
    src/MainWindow.cpp
    ../src/RemoteMedia.cpp
)

target_include_directories(LuminaQt PRIVATE ../include)

target_link_libraries(LuminaQt PRIVATE
    Qt6::Widgets
    Qt6::Multimedia
    Qt6::MultimediaWidgets
)
if(WIN32)
    target_link_libraries(LuminaQt PRIVATE ws2_32)
endif()

if(MSVC)
    target_compile_options(LuminaQt PRIVATE /utf-8 /W4 /permissive- /EHsc)
else()
    target_compile_options(LuminaQt PRIVATE -Wall -Wextra)
endif()

if(CMAKE_CONFIGURATION_TYPES)
    foreach(cfg ${CMAKE_CONFIGURATION_TYPES})
        string(TOUPPER "${cfg}" cfg_upper)
        set_target_properties(LuminaQt PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${cfg_upper} "${CMAKE_BINARY_DIR}/${cfg}")
    endforeach()
else()
    set_target_properties(LuminaQt PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()

install(TARGETS LuminaQt RUNTIME DESTINATION bin)
if(UNIX AND NOT APPLE)
    install(FILES share/lumina-qt.desktop DESTINATION share/applications)
endif()

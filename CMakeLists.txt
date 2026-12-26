# One Key Chords: a VST3 plugin for Linux, macOS and Windows. See README.md.
cmake_minimum_required(VERSION 3.16)

if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
endif()

project(OneKeyChords VERSION 1.0.0 LANGUAGES C CXX)
include(cmake/Plugin.cmake)

set(ENGINE src/Engine.cpp src/ChordTable.cpp)

music_toolbox_plugin(
    TITLE "One Key Chords"
    COMMON ${ENGINE} src/ChordNames.cpp
    DSP src/ChordPlugin.cpp
    UI src/ChordUI.cpp)

music_toolbox_tests(
    ENGINE_TEST test/engine_test.cpp ${ENGINE} src/ChordNames.cpp
    PLUGIN_TEST test/plugin_test.cpp src/ChordTable.cpp)

if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        add_test(NAME chord_table_is_current
                 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_chord_table.py" --check)
    endif()
endif()

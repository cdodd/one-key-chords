# How the plugin is built. This file is the same in both plugins: see "Shared code" in README.md.
#
#   include(cmake/Plugin.cmake)            after project()
#   music_toolbox_plugin(TITLE "Plugin Name" COMMON ... DSP ... UI ...)
#   music_toolbox_tests(ENGINE_TEST ... PLUGIN_TEST ...)
include(CTest)
if(APPLE)
    enable_language(OBJC OBJCXX)
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Leave nothing for users to install: link the compiler's own libraries into the plugin
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
elseif(MINGW)
    add_link_options(-static $<$<CONFIG:Release>:-s>)
elseif(NOT APPLE)
    add_link_options(-static-libgcc -static-libstdc++ $<$<CONFIG:Release>:-s>)
endif()

# ---- The plugin framework (ISC licence)

set(DPF_DIR "" CACHE PATH "A DPF checkout to use (empty: download the pinned version)")
if(DPF_DIR)
    # A copy, because it is patched
    set(DPF_SOURCE "${CMAKE_BINARY_DIR}/dpf-source")
    if(NOT EXISTS "${DPF_SOURCE}")
        file(COPY "${DPF_DIR}/" DESTINATION "${DPF_SOURCE}" PATTERN .git EXCLUDE)
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" "-DDIR=${DPF_SOURCE}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/PatchDpf.cmake"
                    RESULT_VARIABLE result)
    if(result)
        message(FATAL_ERROR "Could not patch DPF")
    endif()
    add_subdirectory("${DPF_SOURCE}" "${CMAKE_BINARY_DIR}/dpf" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(dpf
        GIT_REPOSITORY https://github.com/DISTRHO/DPF.git
        GIT_TAG b2db699be0a10fb06690313ac5e097bfb4fe5d66
        PATCH_COMMAND "${CMAKE_COMMAND}" -DDIR=<SOURCE_DIR> -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/PatchDpf.cmake")
    FetchContent_MakeAvailable(dpf)
    set(DPF_SOURCE "${dpf_SOURCE_DIR}")
endif()

# ---- The plugin, named after the project

function(music_toolbox_plugin)
    cmake_parse_arguments(ARG "" TITLE "COMMON;DSP;UI" ${ARGN})

    set(generated "${CMAKE_BINARY_DIR}/generated")
    add_custom_command(
        OUTPUT "${generated}/Fonts.hpp"
        COMMAND "${CMAKE_COMMAND}" "-DOUT=${generated}/Fonts.hpp" "-DDIR=${CMAKE_CURRENT_SOURCE_DIR}/resources"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Fonts.cmake"
        DEPENDS cmake/Fonts.cmake resources/NotoSans-Regular.ttf resources/NotoSans-Bold.ttf
        VERBATIM)

    dpf_add_plugin(${PROJECT_NAME}
        TARGETS vst3
        UI_TYPE opengl
        NO_SHARED_RESOURCES
        FILES_COMMON ${ARG_COMMON}
        FILES_DSP ${ARG_DSP}
        FILES_UI ${ARG_UI} "${generated}/Fonts.hpp")
    target_include_directories(${PROJECT_NAME} PUBLIC src shared "${generated}")
    target_compile_definitions(${PROJECT_NAME} PUBLIC
        PLUGIN_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
        PLUGIN_VERSION_MINOR=${PROJECT_VERSION_MINOR}
        PLUGIN_VERSION_PATCH=${PROJECT_VERSION_PATCH})

    if(APPLE)
        set(PLUGIN_TITLE "${ARG_TITLE}")
        string(TOLOWER "${ARG_TITLE}" PLUGIN_BUNDLE_ID)
        string(REPLACE " " "-" PLUGIN_BUNDLE_ID "${PLUGIN_BUNDLE_ID}")
        configure_file(cmake/Info.plist.in "${CMAKE_BINARY_DIR}/bin/${PROJECT_NAME}.vst3/Contents/Info.plist" @ONLY)
    endif()
endfunction()

# ---- Tests. Each list is a test's source files.

function(music_toolbox_tests)
    if(NOT BUILD_TESTING)
        return()
    endif()
    cmake_parse_arguments(ARG "" "" "ENGINE_TEST;PLUGIN_TEST" ${ARGN})

    add_executable(engine_test ${ARG_ENGINE_TEST})
    target_include_directories(engine_test PRIVATE src shared)
    add_test(NAME engine COMMAND engine_test)

    # Loads the finished plugin the way a host does
    add_executable(plugin_test ${ARG_PLUGIN_TEST})
    target_include_directories(plugin_test PRIVATE src shared "${DPF_SOURCE}/distrho/src")
    target_link_libraries(plugin_test PRIVATE ${CMAKE_DL_LIBS})
    if(APPLE)
        target_link_libraries(plugin_test PRIVATE "-framework CoreFoundation")
    endif()
    add_dependencies(plugin_test ${PROJECT_NAME}-vst3)
    add_test(NAME plugin COMMAND plugin_test "${CMAKE_BINARY_DIR}/bin/${PROJECT_NAME}.vst3")
endfunction()

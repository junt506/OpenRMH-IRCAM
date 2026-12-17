# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# Cross-platform build of OpenRMH-IRCAM (docs/port/HANDOVER.md §3).
# The legacy Windows app keeps building from src/IRCAM Thermal Viewer.sln; this file does not touch it.

cmake_minimum_required(VERSION 3.24)

project(OpenRMH-IRCAM
    VERSION 4.0.0
    DESCRIPTION "Cross-platform thermal camera viewer (port of IRCAM Thermal Viewer by Rune Mark Hansen)"
    HOMEPAGE_URL "https://github.com/junt506/OpenRMH-IRCAM"
    LANGUAGES C CXX)

# A first configure that failed half way (a compiler or ninja not installed yet) leaves a cache whose per-build-type flags
# are empty; every later build in that folder is then silently unoptimised (found 2026-12-16: 10 times slower). Repaired.
if(NOT MSVC AND "${CMAKE_CXX_FLAGS}" STREQUAL "" AND "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}" STREQUAL ""
   AND "${CMAKE_CXX_FLAGS_RELEASE}" STREQUAL "")
    message(STATUS "Empty optimisation flags in the CMake cache: set to the usual ones")
    foreach(lang C CXX)
        set(CMAKE_${lang}_FLAGS_DEBUG "-g" CACHE STRING "" FORCE)
        set(CMAKE_${lang}_FLAGS_RELEASE "-O3 -DNDEBUG" CACHE STRING "" FORCE)
        set(CMAKE_${lang}_FLAGS_RELWITHDEBINFO "-O2 -g -DNDEBUG" CACHE STRING "" FORCE)
        set(CMAKE_${lang}_FLAGS_MINSIZEREL "-Os -DNDEBUG" CACHE STRING "" FORCE)
    endforeach()
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(IRCAM_BUILD_TESTS "Build unit tests" ON)
option(IRCAM_BUILD_TOOLS "Build command-line tools" ON)
option(IRCAM_WERROR "Treat warnings in new code as errors" ON)
option(IRCAM_SANITIZE "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(IRCAM_FUZZ "Build libFuzzer targets (clang; implies IRCAM_SANITIZE)" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(IrcamWarnings)
include(IrcamLegacyResources)

find_package(Python3 COMPONENTS Interpreter)

if(IRCAM_FUZZ)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "IRCAM_FUZZ needs clang (libFuzzer)")
    endif()
    # Coverage and sanitizers for every target, the core and third-party code included
    add_compile_options(-fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()

add_subdirectory(third_party)
add_subdirectory(core)
add_subdirectory(camera)

# Renderer (Qt 6 OpenGL, ADR-014): built when Qt 6 is found; the core and camera layers never depend on it.
option(IRCAM_BUILD_RENDER "Build the OpenGL renderer when Qt 6 is available" ON)
if(IRCAM_BUILD_RENDER)
    find_package(Qt6 QUIET COMPONENTS Gui OpenGL)
endif()
if(IRCAM_BUILD_RENDER AND Qt6_FOUND)
    add_subdirectory(render)
    message(STATUS "Renderer: on (Qt ${Qt6_VERSION})")
    find_package(Qt6 QUIET COMPONENTS Widgets OpenGLWidgets Test)
    if(TARGET Qt6::Widgets AND TARGET Qt6::OpenGLWidgets)
        add_subdirectory(app)
        message(STATUS "App (ircam-viewer): on")
        # The Qt Quick viewfinder (ADR-016), next to the Widgets app until parity.
        find_package(Qt6 QUIET COMPONENTS Quick QuickControls2 Qml Svg)
        if(TARGET Qt6::Quick AND TARGET Qt6::QuickControls2 AND TARGET Qt6::Qml)
            add_subdirectory(app/quick)
            message(STATUS "Viewfinder (ircam-viewfinder): on")
        endif()
    endif()
else()
    message(STATUS "Renderer: off (Qt 6 Gui/OpenGL not found)")
endif()

if(IRCAM_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

if(IRCAM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests/core)
    add_subdirectory(tests/camera)
    if(TARGET ircam_render)
        add_subdirectory(tests/render)
    endif()
    if(TARGET ircam_app AND TARGET Qt6::Test)
        add_subdirectory(tests/app)
    endif()
    add_subdirectory(tests/fuzz)
endif()

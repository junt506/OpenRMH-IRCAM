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

if(IRCAM_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

if(IRCAM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests/core)
    add_subdirectory(tests/camera)
    add_subdirectory(tests/fuzz)
endif()

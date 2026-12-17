# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# libircam_core: pure C++20, no OS headers, no /clr (handover §3). Must build with GCC, Clang and MSVC.

add_library(ircam_core STATIC
    src/palettes.cpp
    src/clear_view.cpp
    src/surface_plot.cpp
    src/warm_detector.cpp
    src/warm_tracker.cpp
    src/camera_motion.cpp
    src/warm_regions.cpp
    src/cameras.cpp
    src/snapshot.cpp
    src/sha256.cpp
    src/text_format.cpp
    src/csv.cpp
    src/session.cpp
    src/emissivity.cpp
    src/alarms.cpp
    src/data_logging.cpp
    src/line_analysis.cpp
    src/avi.cpp
    src/raw_recording.cpp
    src/live_camera.cpp
    src/colorbar.cpp
    src/histogram.cpp
    src/plot2d.cpp
    src/live_pipeline.cpp
    src/subpixel.cpp
    src/measurements.cpp
    src/radiometry.cpp
    src/temperature.cpp
    src/camera_profile.cpp
    legacy/RMH_MathConversions_Core.cpp
    legacy/RMH_ThermalCameraSupport_Core.cpp
    legacy/RMH_AnalysisMode_Core.cpp
    legacy/RMH_ImageProcessing_Core.cpp
)
add_library(ircam::core ALIAS ircam_core)

include(cmake_profiles.cmake)
target_sources(ircam_core PRIVATE "${_ircam_profiles_cpp}")

target_include_directories(ircam_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/legacy"
)
target_link_libraries(ircam_core
    PUBLIC ircam_legacy_resources
    PRIVATE ircam_stb ircam_json
)
set_target_properties(ircam_core PROPERTIES POSITION_INDEPENDENT_CODE ON OUTPUT_NAME ircam_core)
ircam_set_warnings(ircam_core)

# Code moved verbatim from src/ keeps the author's style: report its warnings, but do not fail the build on them
# (handover §11: "legacy code exempt until touched"). New code in src/ stays under -Werror.
set(_ircam_legacy_sources
    legacy/RMH_MathConversions_Core.cpp
    legacy/RMH_ThermalCameraSupport_Core.cpp
    legacy/RMH_AnalysisMode_Core.cpp
    legacy/RMH_ImageProcessing_Core.cpp)
if(MSVC)
    set_source_files_properties(${_ircam_legacy_sources} PROPERTIES COMPILE_OPTIONS "/WX-;/wd4244;/wd4267;/wd4100;/wd4189")
else()
    set_source_files_properties(${_ircam_legacy_sources} PROPERTIES COMPILE_OPTIONS
        "-Wno-error;-Wno-unused-variable;-Wno-unused-but-set-variable;-Wno-unused-parameter")
endif()

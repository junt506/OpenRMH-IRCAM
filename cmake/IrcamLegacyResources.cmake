# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# The author's pure-ISO-C++ resource headers in src/ (palettes, camera table, emissivity table, ...) are the source of
# truth. The core compiles them verbatim instead of keeping copies that could drift (docs/DECISIONS.md ADR-005).
#
# Only the headers on this allow-list are copied into a private include directory, so core code can never pick up a
# Windows-only header from src/ by accident. tests/core/test_legacy_resources.cpp checks the list is still pure.

set(IRCAM_LEGACY_RESOURCE_HEADERS
    RMH_CustomColorPalette_Resources.h
    RMH_SupportedIRCameras_Resources.h
    RMH_EmissivityTable_Resources.h
    RMH_FrameBufferLimits.h
    RMH_DataLoggingFeature_Resources.h
    RMH_TemperatureAlarms_Resources.h
    RMH_GeneralTriggerEvent_Resources.h
    RMH_FullFrameTempData_Resources.h
    RMH_2DPlotDataSetSources_Resources.h
)

set(IRCAM_LEGACY_INCLUDE_DIR "${CMAKE_BINARY_DIR}/legacy_include")
foreach(h IN LISTS IRCAM_LEGACY_RESOURCE_HEADERS)
    configure_file("${CMAKE_SOURCE_DIR}/src/${h}" "${IRCAM_LEGACY_INCLUDE_DIR}/${h}" COPYONLY)
endforeach()

add_library(ircam_legacy_resources INTERFACE)
# SYSTEM: the author's headers are compiled as-is and are exempt from -Werror on new code.
target_include_directories(ircam_legacy_resources SYSTEM INTERFACE "${IRCAM_LEGACY_INCLUDE_DIR}")

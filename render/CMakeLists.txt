# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# libircam_render: OpenGL 3.3 live-view rendering through Qt's OpenGL layer (ADR-014). Display only.
add_library(ircam_render STATIC src/thermal_renderer.cpp)
add_library(ircam::render ALIAS ircam_render)
target_include_directories(ircam_render PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(ircam_render PUBLIC ircam::core Qt6::Gui Qt6::OpenGL)
ircam_set_warnings(ircam_render)

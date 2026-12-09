# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors

# doctest (MIT) - unit tests only, never shipped
add_library(ircam_doctest INTERFACE)
target_include_directories(ircam_doctest SYSTEM INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/doctest")

# stb_image / stb_image_write (public domain or MIT, see stb/LICENSE) - PNG I/O for RAW snapshots
add_library(ircam_stb STATIC stb/stb_impl.c)
target_include_directories(ircam_stb SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/stb")
set_target_properties(ircam_stb PROPERTIES POSITION_INDEPENDENT_CODE ON)

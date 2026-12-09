# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors

# doctest (MIT) - unit tests only, never shipped
add_library(ircam_doctest INTERFACE)
target_include_directories(ircam_doctest SYSTEM INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/doctest")
# MSVC: doctest's forward-declared std::ostream breaks string_view stringification; use the real headers.
target_compile_definitions(ircam_doctest INTERFACE DOCTEST_CONFIG_USE_STD_HEADERS)

# stb_image / stb_image_write (public domain or MIT, see stb/LICENSE) - PNG I/O for RAW snapshots
add_library(ircam_stb STATIC stb/stb_impl.c)
target_include_directories(ircam_stb SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/stb")
set_target_properties(ircam_stb PROPERTIES POSITION_INDEPENDENT_CODE ON)
# doctest includes <ciso646> under clang to detect libc++; libstdc++ 15 marks it with #warning in C++20.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(ircam_doctest INTERFACE "-Wno-#warnings")
endif()

# nlohmann/json v3.12.0 (MIT, see nlohmann/LICENSE.MIT) - camera profiles (core/cameras/*.json)
add_library(ircam_json INTERFACE)
target_include_directories(ircam_json SYSTEM INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/nlohmann")

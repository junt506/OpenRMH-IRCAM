# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors

add_executable(ircam-raw ircam-raw/main.cpp)
target_link_libraries(ircam-raw PRIVATE ircam::core)
ircam_set_warnings(ircam-raw)

# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors

add_executable(ircam-raw ircam-raw/main.cpp)
target_link_libraries(ircam-raw PRIVATE ircam::core)
ircam_set_warnings(ircam-raw)

foreach(_tool ircam-doctor ircam-capture ircam-clearview-bench ircam-tracking-bench)
    add_executable(${_tool} ${_tool}/main.cpp)
    target_link_libraries(${_tool} PRIVATE ircam::camera)
    ircam_set_warnings(${_tool})
endforeach()

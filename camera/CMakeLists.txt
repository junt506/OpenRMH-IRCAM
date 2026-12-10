# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# libircam_camera: ICameraBackend and its backends (docs/DECISIONS.md ADR-011). The synthetic and replay backends
# are portable; platform backends (V4L2, DirectShow, libusb) are added per platform.

find_package(Threads REQUIRED)

add_library(ircam_camera STATIC
    src/backend.cpp
    src/synthetic_backend.cpp
    src/replay_backend.cpp
    src/frame_stats.cpp
    src/usb_path.cpp
)
add_library(ircam::camera ALIAS ircam_camera)
target_include_directories(ircam_camera PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(ircam_camera PUBLIC ircam::core Threads::Threads)
ircam_set_warnings(ircam_camera)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(ircam_camera PRIVATE src/v4l2_backend.cpp src/uevent.cpp)  # kernel UAPI headers only, no libv4l
endif()

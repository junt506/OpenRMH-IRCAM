# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors

add_executable(ircam_camera_tests
    ../core/test_main.cpp
    test_triple_buffer.cpp
    test_synthetic_backend.cpp
    test_replay_backend.cpp
    test_frame_stats.cpp
    test_p3_protocol.cpp
)
target_link_libraries(ircam_camera_tests PRIVATE ircam::camera ircam_doctest)
if(WIN32)
    target_sources(ircam_camera_tests PRIVATE test_directshow_backend.cpp)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(ircam_camera_tests PRIVATE test_v4l2_backend.cpp test_usb_path.cpp)
endif()
ircam_set_warnings(ircam_camera_tests)
add_test(NAME camera.unit COMMAND ircam_camera_tests)

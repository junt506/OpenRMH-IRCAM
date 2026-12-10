# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
set(CMAKE_AUTOMOC ON)
add_executable(ircam_app_tests test_live_view.cpp)
target_link_libraries(ircam_app_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_app_tests)
add_test(NAME app.live_view COMMAND ircam_app_tests)
# Needs a window system (QOpenGLWidget is not supported on the "offscreen" platform): the desktop session locally,
# Xvfb (xcb) on CI. Mesa is not ASan-instrumented, so its leak reports are not ours.
set_tests_properties(app.live_view PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")

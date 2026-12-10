# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
add_executable(ircam_render_tests ../core/test_main.cpp test_thermal_renderer.cpp)
target_link_libraries(ircam_render_tests PRIVATE ircam::render ircam::core ircam_doctest)
ircam_set_warnings(ircam_render_tests)
add_test(NAME render.unit COMMAND ircam_render_tests)
# Offscreen GL; Mesa's driver is not ASan-instrumented, so leak reports from it are not ours.
set_tests_properties(render.unit PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;ASAN_OPTIONS=detect_leaks=0")

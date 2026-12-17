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

# The UI-neutral session objects shared by the Widgets and Quick interfaces.
add_executable(ircam_session_tests test_live_session.cpp)
target_link_libraries(ircam_session_tests PRIVATE ircam_app Qt6::Test)
target_compile_definitions(ircam_session_tests PRIVATE IRCAM_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures")
ircam_set_warnings(ircam_session_tests)
add_test(NAME app.live_session COMMAND ircam_session_tests)
set_tests_properties(app.live_session PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

# Display-only tracker motion (sticky choice, spring).
add_executable(ircam_tracker_motion_tests test_tracker_motion.cpp)
target_link_libraries(ircam_tracker_motion_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_tracker_motion_tests)
add_test(NAME app.tracker_motion COMMAND ircam_tracker_motion_tests)
set_tests_properties(app.tracker_motion PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The Qt Quick viewfinder (built when Qt Quick is available).
if(TARGET ircam_quick)
    add_executable(ircam_viewfinder_tests test_viewfinder.cpp)
    target_link_libraries(ircam_viewfinder_tests PRIVATE ircam_quickplugin ircam_quick Qt6::Test)
    target_compile_definitions(ircam_viewfinder_tests PRIVATE IRCAM_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    ircam_set_warnings(ircam_viewfinder_tests)
    add_test(NAME app.viewfinder COMMAND ircam_viewfinder_tests)
    set_tests_properties(app.viewfinder PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")
    # Captures on a display scaled to 150 %: in the screen's own pixels.
    add_test(NAME app.viewfinder_scaled COMMAND ircam_viewfinder_tests asSeenRecordsTheLiveScreen asSeenRecordingChangesNothingOnTheScreen snapshotHotkeyAndTool)
    set_tests_properties(app.viewfinder_scaled PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_SCALE_FACTOR=1.5")
endif()

# Display-only temporal noise filter.
add_executable(ircam_display_filter_tests test_display_filter.cpp)
target_link_libraries(ircam_display_filter_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_display_filter_tests)
add_test(NAME app.display_filter COMMAND ircam_display_filter_tests)
set_tests_properties(app.display_filter PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The live view's measurement elements.
add_executable(ircam_measurement_tests test_measurements.cpp)
target_link_libraries(ircam_measurement_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_measurement_tests)
add_test(NAME app.measurements COMMAND ircam_measurement_tests)
set_tests_properties(app.measurements PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_tracking_tests test_tracking.cpp)
target_link_libraries(ircam_tracking_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_tracking_tests)
add_test(NAME app.tracking COMMAND ircam_tracking_tests)
set_tests_properties(app.tracking PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_captures_tests test_captures.cpp)
target_link_libraries(ircam_captures_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_captures_tests)
add_test(NAME app.captures COMMAND ircam_captures_tests)
set_tests_properties(app.captures PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_playback_tests test_playback.cpp)
target_link_libraries(ircam_playback_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_playback_tests)
add_test(NAME app.playback COMMAND ircam_playback_tests)
set_tests_properties(app.playback PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_alarms_logging_tests test_alarms_logging.cpp)
target_link_libraries(ircam_alarms_logging_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_alarms_logging_tests)
add_test(NAME app.alarmslogging COMMAND ircam_alarms_logging_tests)
set_tests_properties(app.alarmslogging PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_plots_tests test_plots.cpp)
target_link_libraries(ircam_plots_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_plots_tests)
add_test(NAME app.plots COMMAND ircam_plots_tests)
set_tests_properties(app.plots PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_camera_config_tests test_camera_config.cpp)
target_link_libraries(ircam_camera_config_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_camera_config_tests)
add_test(NAME app.cameraconfig COMMAND ircam_camera_config_tests)
set_tests_properties(app.cameraconfig PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_statistics_tests test_statistics.cpp)
target_link_libraries(ircam_statistics_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_statistics_tests)
add_test(NAME app.statistics COMMAND ircam_statistics_tests)
set_tests_properties(app.statistics PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_view_options_tests test_view_options.cpp)
target_link_libraries(ircam_view_options_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_view_options_tests)
add_test(NAME app.viewoptions COMMAND ircam_view_options_tests)
set_tests_properties(app.viewoptions PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_histogram_tests test_histogram.cpp)
target_link_libraries(ircam_histogram_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_histogram_tests)
add_test(NAME app.histogram COMMAND ircam_histogram_tests)
set_tests_properties(app.histogram PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_surface_tests test_surface.cpp)
target_link_libraries(ircam_surface_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_surface_tests)
add_test(NAME app.surface COMMAND ircam_surface_tests)
set_tests_properties(app.surface PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_last_session_tests test_last_session.cpp)
target_link_libraries(ircam_last_session_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_last_session_tests)
add_test(NAME app.lastsession COMMAND ircam_last_session_tests)
set_tests_properties(app.lastsession PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_help_tests test_help.cpp)
target_link_libraries(ircam_help_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_help_tests)
add_test(NAME app.help COMMAND ircam_help_tests)
set_tests_properties(app.help PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_calibration_tests test_calibration.cpp)
target_link_libraries(ircam_calibration_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_calibration_tests)
target_compile_definitions(ircam_calibration_tests PRIVATE IRCAM_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures")
add_test(NAME app.calibration COMMAND ircam_calibration_tests)
set_tests_properties(app.calibration PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

add_executable(ircam_camera_access_tests test_camera_access.cpp)
target_link_libraries(ircam_camera_access_tests PRIVATE ircam_app Qt6::Test)
target_compile_definitions(ircam_camera_access_tests PRIVATE IRCAM_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
ircam_set_warnings(ircam_camera_access_tests)
add_test(NAME app.camera_access COMMAND ircam_camera_access_tests)
set_tests_properties(app.camera_access PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;QT_QPA_PLATFORM=offscreen")

# The camera checked against a thermometer.
add_executable(ircam_reference_check_tests test_reference_check.cpp)
target_link_libraries(ircam_reference_check_tests PRIVATE ircam_app Qt6::Test)
ircam_set_warnings(ircam_reference_check_tests)
add_test(NAME app.reference_check COMMAND ircam_reference_check_tests)
set_tests_properties(app.reference_check PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

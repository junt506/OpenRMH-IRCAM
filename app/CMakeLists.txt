# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# ircam-viewer: the Qt 6 Widgets application (Phase 4). Qt is linked dynamically (LGPL-3.0).
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
add_library(ircam_app STATIC src/colorbar_widget.cpp src/display_filter.cpp src/live_session.cpp src/live_view.cpp src/live_view_tools.cpp src/main_window.cpp src/measurement_model.cpp src/source_catalog.cpp src/status_log.cpp src/status_panel.cpp src/tool_controller.cpp src/tracker_motion.cpp src/undo_history.cpp src/tracking_model.cpp src/capture_controller.cpp src/playback_model.cpp src/captures_model.cpp src/reading_sources.cpp src/alarms_model.cpp src/alert_sound.cpp src/reference_check.cpp src/periodic_triggers.cpp src/data_logger.cpp src/plot_model.cpp src/camera_config_model.cpp src/statistics_model.cpp src/view_options.cpp src/histogram_model.cpp src/surface_model.cpp src/session_store.cpp src/help_controller.cpp src/calibration_controller.cpp src/camera_access.cpp resources/app.qrc)
target_include_directories(ircam_app PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(ircam_app PUBLIC ircam::render ircam::camera ircam::core Qt6::Widgets Qt6::OpenGLWidgets)
ircam_set_warnings(ircam_app)

add_executable(ircam-viewer src/main.cpp)
target_link_libraries(ircam-viewer PRIVATE ircam_app)
ircam_set_warnings(ircam-viewer)

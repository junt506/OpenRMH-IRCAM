# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# ircam-viewfinder: the Qt Quick main interface (design docs/superpowers/specs/2026-12-10-viewfinder-ui-design.md,
# ADR-016). Runs on Qt's OpenGL backend so ThermalRenderer draws the image unchanged. Qt is linked dynamically.
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
add_library(ircam_quick STATIC
    temperature_tape_item.h temperature_tape_item.cpp
    plot_view.h plot_view.cpp
    histogram_view.h histogram_view.cpp
    surface_view.h surface_view.cpp
    thermal_image_item.h thermal_image_item.cpp
    tracker_model.h tracker_model.cpp
    hotkey_filter.h hotkey_filter.cpp
    viewfinder_app.h viewfinder_app.cpp
    foreign_types.h
    ../resources/viewfinder.qrc
)
target_include_directories(ircam_quick PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ircam_quick PUBLIC ircam_app Qt6::Quick Qt6::QuickControls2 Qt6::Qml Qt6::OpenGL)
if(TARGET Qt6::Svg)
    target_link_libraries(ircam_quick PUBLIC Qt6::Svg)
endif()
ircam_set_warnings(ircam_quick)
if(MSVC)
    target_compile_options(ircam_quick PRIVATE /wd4702)  # qmlcachegen's generated sources (see IrcamWarnings.cmake)
endif()

qt_policy(SET QTP0001 NEW)  # modules under :/qt/qml/, the engine's default import path
qt_policy(SET QTP0004 NEW)  # a qmldir for the qml/ subdirectory too
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(ircam_quick
    URI IrcamUi
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/IrcamUi"
    QML_FILES
        qml/Main.qml
        qml/Viewfinder.qml
        qml/Theme.qml
        qml/StatusLine.qml
        qml/Brackets.qml
        qml/Toasts.qml
        qml/TemperatureTape.qml
        qml/TrackerCrosshair.qml
        qml/Rail.qml
        qml/ToolGrid.qml
        qml/SettingsScreen.qml
        qml/DecimalSpin.qml
        qml/PendingScreen.qml
        qml/ElementLabel.qml
        qml/CrossMark.qml
        qml/ExtremeMark.qml
        qml/SpotItem.qml
        qml/LineItem.qml
        qml/BoxFrame.qml
        qml/RoiItem.qml
        qml/DualBoxItem.qml
        qml/CursorLabel.qml
        qml/LiveContextMenu.qml
        qml/ZoomBoxItem.qml
        qml/ZoomPane.qml
        qml/TrackingTile.qml
        qml/TrackingPanel.qml
        qml/TrackingOverlay.qml
        qml/PlaybackBar.qml
        qml/CapturesScreen.qml
        qml/PlotsScreen.qml
        qml/PlotPanel.qml
        qml/EmissivityScreen.qml
        qml/LiveViewStatistics.qml
        qml/ColorBarMenu.qml
        qml/ValueDialog.qml
        qml/ColorBarRangeDialog.qml
        qml/HistogramMenu.qml
        qml/SurfaceScreen.qml
        qml/AboutScreen.qml
        qml/DriverNotice.qml
        qml/CameraAccessNotice.qml
)

add_executable(ircam-viewfinder main.cpp)
if(WIN32)
    # A windowed program (no console) with the author's icon, for the installer (ADR-046).
    set_target_properties(ircam-viewfinder PROPERTIES WIN32_EXECUTABLE ON)
    target_sources(ircam-viewfinder PRIVATE ${PROJECT_SOURCE_DIR}/packaging/windows/ircam-viewfinder.rc)
endif()
# The QML module lives in a static library: executables link its plugin and import it (Q_IMPORT_QML_PLUGIN).
target_link_libraries(ircam-viewfinder PRIVATE ircam_quickplugin ircam_quick)
ircam_set_warnings(ircam-viewfinder)
# The user guide (UserGuideButton) opens IRCAMSoftwareManual.pdf from the program folder: scripts/build-manual.py
# writes it to build/manual/, as for the Windows original; copied beside the program when it has been built.
set(IRCAM_MANUAL_PDF "${PROJECT_SOURCE_DIR}/build/manual/IRCAMSoftwareManual.pdf")
if(EXISTS "${IRCAM_MANUAL_PDF}")
    add_custom_command(TARGET ircam-viewfinder POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${IRCAM_MANUAL_PDF}" "$<TARGET_FILE_DIR:ircam-viewfinder>")
endif()

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The viewfinder application object: owns the UI-neutral session objects (camera session, status log, source
// catalog, tool controller) and the QML engine that shows Main.qml with them. main() and the tests both use it.
#pragma once

#include <memory>

#include <QObject>
#include <QQmlApplicationEngine>

#include "live_session.h"
#include "measurement_model.h"
#include "undo_history.h"
#include "tracking_model.h"
#include "capture_controller.h"
#include "playback_model.h"
#include "captures_model.h"
#include "alarms_model.h"
#include "data_logger.h"
#include "camera_config_model.h"
#include "statistics_model.h"
#include "view_options.h"
#include "histogram_model.h"
#include "surface_model.h"
#include "session_store.h"
#include "help_controller.h"
#include "calibration_controller.h"
#include "reference_check.h"
#include "camera_access.h"
#include "plot_model.h"
#include "periodic_triggers.h"
#include "reading_sources.h"
#include "source_catalog.h"
#include "status_log.h"
#include "tool_controller.h"
#include "tracker_model.h"

class QQuickWindow;

namespace ircam::app {

class ViewfinderApp : public QObject {
    Q_OBJECT
public:
    // Qt Quick on OpenGL (so ThermalRenderer draws unchanged) with a 3.3 core default format. Before the first window.
    static void configureGraphics();
    // Big Shoulders Display and Martian Mono, bundled (SIL OFL). Safe to call more than once.
    static void loadFonts();
    static void applyStyle();  // the controls' style, whatever the desktop's

    explicit ViewfinderApp(QObject* parent = nullptr);
    ~ViewfinderApp() override;

    bool load();  // creates the window from IrcamUi/Main.qml; false if it could not be created
    QQuickWindow* window() const { return window_; }

    LiveSession& session() { return session_; }
    StatusLog& statusLog() { return log_; }
    SourceCatalog& sources() { return sources_; }
    ToolController& tools() { return tools_; }
    TrackerModel& trackers() { return trackers_; }
    MeasurementModel& measurements() { return measurements_; }
    UndoHistory& undo() { return undo_; }
    TrackingModel& tracking() { return tracking_; }
    CaptureController& captures() { return captures_; }
    PlaybackModel& playback() { return playback_; }
    CapturesModel& captureFiles() { return captureFiles_; }
    AlarmsModel& alarms() { return alarms_; }
    PeriodicTriggers& periodic() { return periodic_; }
    DataLogger& logger() { return logger_; }
    PlotModel& plots() { return plots_; }
    CameraConfigModel& cameraConfig() { return cameraConfig_; }
    StatisticsModel& statistics() { return statistics_; }
    ViewOptions& viewOptions() { return viewOptions_; }
    HistogramModel& histogram() { return histogram_; }
    SurfaceModel& surface() { return surface_; }
    HelpController& help() { return help_; }
    CalibrationController& calibration() { return calibration_; }
    ReferenceCheck& referenceCheck() { return referenceCheck_; }
    CameraAccess& cameraAccess() { return cameraAccess_; }
    // The original's splash (3 s over the window as it opens): main() asks for it, before load().
    void setShowSplash(bool on) { showSplash_ = on; }

private:
    LiveSession session_;
    StatusLog log_;
    SourceCatalog sources_;
    ToolController tools_{&session_, &log_};
    TrackerModel trackers_{&session_};
    MeasurementModel measurements_{&session_, &log_};
    UndoHistory undo_{&measurements_, &session_, &log_};
    TrackingModel tracking_{&session_};
    CaptureController captures_{&session_, &log_};
    PlaybackModel playback_{&session_};
    CapturesModel captureFiles_{&captures_};
    ReadingSources readings_{&session_, &measurements_};
    AlarmsModel alarms_{&session_, &readings_, &log_};
    PeriodicTriggers periodic_{&session_, &log_};
    DataLogger logger_{&session_, &readings_, &log_};
    PlotModel plots_{&session_, &readings_, &logger_};
    CameraConfigModel cameraConfig_{&session_, &log_};
    StatisticsModel statistics_{&session_, &log_};
    ViewOptions viewOptions_{&session_, &log_};
    HistogramModel histogram_{&session_, &measurements_};
    SurfaceModel surface_{&session_};
    HelpController help_{&log_};
    CalibrationController calibration_{&session_, &log_};
    ReferenceCheck referenceCheck_{&session_, &log_};
    CameraAccess cameraAccess_{&log_};
    SessionStore lastSession_{&session_, &measurements_, &log_};  // RMH_Application_SaveSession
    void performAction(int action);  // an alarm's or a periodic event's action (RMH_ThermalViewer_ExecuteTriggerEventIndex)
    std::unique_ptr<QQmlApplicationEngine> engine_;
    QQuickWindow* window_ = nullptr;
    bool showSplash_ = false;
    QObject* hotkeys_ = nullptr;
    // The live view panel or the whole live screen as a picture, for snapshots and As seen recording; `done` runs later.
    void grab(CaptureController::GrabArea area, bool withColourBar, std::function<void(const QImage&)> done);
    QTimer tapeReturn_;  // puts the colour bar back into the picture after a grab without it
};

}  // namespace ircam::app

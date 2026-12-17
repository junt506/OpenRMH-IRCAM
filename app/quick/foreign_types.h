// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The UI-neutral session classes (in ircam_app, which knows nothing of QML) made known to the IrcamUi module, so QML
// can hold them in typed properties and use ToolController's enum (ToolController.MaxTrack).
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

#include "live_session.h"
#include "measurement_model.h"
#include "tracking_model.h"
#include "capture_controller.h"
#include "playback_model.h"
#include "captures_model.h"
#include "alarms_model.h"
#include "data_logger.h"
#include "camera_config_model.h"
#include "statistics_model.h"
#include "camera_access.h"
#include "help_controller.h"
#include "calibration_controller.h"
#include "view_options.h"
#include "reference_check.h"
#include "histogram_model.h"
#include "surface_model.h"
#include "plot_model.h"
#include "periodic_triggers.h"
#include "source_catalog.h"
#include "status_log.h"
#include "tool_controller.h"

namespace ircam::app {

struct LiveSessionForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::LiveSession)
    QML_NAMED_ELEMENT(LiveSession)
    QML_UNCREATABLE("provided by the application")
};

struct StatusLogForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::StatusLog)
    QML_NAMED_ELEMENT(StatusLog)
    QML_UNCREATABLE("provided by the application")
};

struct SourceCatalogForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::SourceCatalog)
    QML_NAMED_ELEMENT(SourceCatalog)
    QML_UNCREATABLE("provided by the application")
};

struct TrackingModelForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::TrackingModel)
    QML_NAMED_ELEMENT(TrackingModel)
    QML_UNCREATABLE("provided by the application")
};

struct MeasurementModelForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::MeasurementModel)
    QML_NAMED_ELEMENT(MeasurementModel)
    QML_UNCREATABLE("provided by the application")
};

struct CaptureControllerForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::CaptureController)
    QML_NAMED_ELEMENT(CaptureController)
    QML_UNCREATABLE("provided by the application")
};

struct PlaybackModelForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::PlaybackModel)
    QML_NAMED_ELEMENT(PlaybackModel)
    QML_UNCREATABLE("provided by the application")
};

struct CapturesModelForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::CapturesModel)
    QML_NAMED_ELEMENT(CapturesModel)
    QML_UNCREATABLE("provided by the application")
};

struct AlarmsModelForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::AlarmsModel)
    QML_NAMED_ELEMENT(AlarmsModel)
    QML_UNCREATABLE("provided by the application")
};

struct PeriodicTriggersForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::PeriodicTriggers)
    QML_NAMED_ELEMENT(PeriodicTriggers)
    QML_UNCREATABLE("provided by the application")
};

struct DataLoggerForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::DataLogger)
    QML_NAMED_ELEMENT(DataLogger)
    QML_UNCREATABLE("provided by the application")
};

struct PlotModelForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::PlotModel)
    QML_NAMED_ELEMENT(PlotModel)
    QML_UNCREATABLE("provided by the application")
};

struct CameraConfigModelForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::CameraConfigModel)
    QML_NAMED_ELEMENT(CameraConfigModel)
    QML_UNCREATABLE("provided by the application")
};

struct CalibrationControllerForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::CalibrationController)
    QML_NAMED_ELEMENT(CalibrationController)
    QML_UNCREATABLE("provided by the application")
};

struct CameraAccessForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::CameraAccess)
    QML_NAMED_ELEMENT(CameraAccess)
    QML_UNCREATABLE("provided by the application")
};

struct HelpControllerForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::HelpController)
    QML_NAMED_ELEMENT(HelpController)
    QML_UNCREATABLE("provided by the application")
};

struct StatisticsModelForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::StatisticsModel)
    QML_NAMED_ELEMENT(StatisticsModel)
    QML_UNCREATABLE("provided by the application")
};

struct ReferenceCheckForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::ReferenceCheck)
    QML_NAMED_ELEMENT(ReferenceCheck)
    QML_UNCREATABLE("provided by the application")
};

struct ViewOptionsForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::ViewOptions)
    QML_NAMED_ELEMENT(ViewOptions)
    QML_UNCREATABLE("provided by the application")
};

struct HistogramModelForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::HistogramModel)
    QML_NAMED_ELEMENT(HistogramModel)
    QML_UNCREATABLE("provided by the application")
};

struct SurfaceModelForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::SurfaceModel)
    QML_NAMED_ELEMENT(SurfaceModel)
    QML_UNCREATABLE("provided by the application")
};

struct ToolControllerForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::ToolController)
    QML_NAMED_ELEMENT(ToolController)
    QML_UNCREATABLE("provided by the application")
};

}  // namespace ircam::app

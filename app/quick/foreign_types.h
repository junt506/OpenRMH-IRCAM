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

struct ToolControllerForeign {
    Q_GADGET
    QML_FOREIGN(ircam::app::ToolController)
    QML_NAMED_ELEMENT(ToolController)
    QML_UNCREATABLE("provided by the application")
};

}  // namespace ircam::app

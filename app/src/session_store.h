// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The original's last session settings (RMH_Application_SaveSession.cpp; session design 2026-12-14) that the port
// does not already remember with each feature: the live and dual palettes, fixed aspect, enhanced resolution, full
// palette range adjustment, the label background and every measurement colour. Saved at exit and whenever one changes
// (a crash keeps them), set again at start with the original's messages. UI-neutral.
#pragma once

#include <QObject>
#include <QVariantMap>

namespace ircam::app {

class LiveSession;
class MeasurementModel;
class StatusLog;

class SessionStore : public QObject {
    Q_OBJECT
public:
    SessionStore(LiveSession* session, MeasurementModel* measurements, StatusLog* log, QObject* parent = nullptr);

    void load();       // RMH_Application_SetSavedSessionConfigToApplication
    void save() const;  // RMH_Application_SaveLastSessionConfigToFile

private:
    QVariantMap current() const;
    void saveIfChanged();

    LiveSession* session_;
    MeasurementModel* measurements_;
    StatusLog* log_;
    bool loaded_ = false;
    mutable QVariantMap saved_;
};

}  // namespace ircam::app

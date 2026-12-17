// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Checking the camera against a thermometer (ADR-051). The user points the middle of the picture at something whose
// temperature they know and types it; the app measures the middle for a second, works out what the camera should have
// said of it (with the emissivity, distance and air set now) and corrects the camera by the difference: one point an
// offset, two or more at least 15 degrees apart a slope too. Kept for the next start; physical temperature model only.
#pragma once

#include <vector>

#include <QObject>
#include <QVariantList>

#include "ircam/radiometry.h"

namespace ircam::app {

class LiveSession;
class StatusLog;

class ReferenceCheck : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)  // a camera that can be corrected, in the physical model
    Q_PROPERTY(bool measuring READ measuring NOTIFY changed)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(QVariantList points READ points NOTIFY changed)    // {camera, thermometer} in the display unit, as texts
    Q_PROPERTY(QString summary READ summary NOTIFY changed)       // what the correction does, in a sentence
public:
    ReferenceCheck(LiveSession* session, StatusLog* log, QObject* parent = nullptr);
    ~ReferenceCheck() override;

    bool available() const;
    bool measuring() const { return wanted_ > 0; }
    bool enabled() const { return enabled_; }
    void setEnabled(bool on);
    QVariantList points() const;
    QString summary() const;

    // The thermometer's temperature in the display unit: measures the middle of the picture, then adds the point.
    Q_INVOKABLE void add(double thermometer);
    Q_INVOKABLE void removeLast();
    Q_INVOKABLE void clear();

signals:
    void changed();

private:
    struct Point {
        radiometry::ReferencePoint reference;
        double cameraC = 0, thermometerC = 0;  // as shown then: the reading without a correction, the thermometer
    };
    void onFrame();
    void finish();
    bool apply();  // fits and sets the correction; false (and nothing changed) when the points make no sense
    void save() const;
    double shown(double celsius) const;

    LiveSession* session_;
    StatusLog* log_;
    std::vector<Point> points_;
    radiometry::ApparentCorrection fitted_;
    bool enabled_ = true;
    int wanted_ = 0, taken_ = 0;
    double sum_ = 0, thermometerC_ = 0;
};

}  // namespace ircam::app

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The original's Thermal Camera Configuration (ThermalCameraGUI CameraConfigNumericUpDowns, READ / SET / RECOVER
// DEFAULT) and the Emissivity table's loading (EmissivityTableGUI), camera-config design 2026-12-13. The boxes hold
// what the user sees: ambient and reflected in the selected unit, the rest as they are; SET converts back and applies
// through LiveSession::applyCameraConfig. Enabled while a camera is open. D35 (the original swapped ambient and
// reflected on READ and on a unit change) is fixed. UI-neutral.
#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantList>

#include "live_session.h"

namespace ircam::app {

class StatusLog;

class CameraConfigModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(double correction READ correction WRITE setCorrection NOTIFY changed)
    Q_PROPERTY(double ambient READ ambient WRITE setAmbient NOTIFY changed)
    Q_PROPERTY(double reflected READ reflected WRITE setReflected NOTIFY changed)
    Q_PROPERTY(double humidity READ humidity WRITE setHumidity NOTIFY changed)
    Q_PROPERTY(double emissivity READ emissivity WRITE setEmissivity NOTIFY changed)
    Q_PROPERTY(double distance READ distance WRITE setDistance NOTIFY changed)
    Q_PROPERTY(double temperatureMin READ temperatureMin NOTIFY changed)  // ambient / reflected range in the unit
    Q_PROPERTY(double temperatureMax READ temperatureMax NOTIFY changed)
    Q_PROPERTY(QString unit READ unit NOTIFY changed)
    Q_PROPERTY(QVariantList materials READ materials CONSTANT)  // {name, value}: RMH_EmissivityTable_Resources.h
public:
    CameraConfigModel(LiveSession* session, StatusLog* log, QObject* parent = nullptr);

    bool enabled() const;
    double correction() const { return correction_; }
    void setCorrection(double v);  // -1000..1000, not converted (the original's)
    double ambient() const { return ambient_; }
    void setAmbient(double v);  // -20..85 °C in the unit
    double reflected() const { return reflected_; }
    void setReflected(double v);
    double humidity() const { return humidity_; }
    void setHumidity(double v);  // 0..1
    double emissivity() const { return emissivity_; }
    void setEmissivity(double v);  // 0.005..1
    double distance() const { return distance_; }
    void setDistance(double v);  // 1..100 m; from 0.1 m when the physical model reads this camera (ADR-045)
    double temperatureMin() const;
    double temperatureMax() const;
    QString unit() const;
    QVariantList materials() const;

    Q_INVOKABLE void set();              // SetCameraConfigButton: RMH_ThermalViewer_SetCameraConfigParameters
    Q_INVOKABLE void read();             // ReadCameraConfigButton: RMH_ThermalViewer_ReadAndDisplayCameraConfigParameters
    Q_INVOKABLE void recoverDefaults();  // RecoverDefaultCameraSettingsButton: the boxes only
    Q_INVOKABLE void loadMaterial(int row);  // a double click in the Emissivity table

signals:
    void changed();

private:
    // The boxes from a configuration (temperatures converted to the unit); a value out of its box's range takes the
    // default (RMH_Winforms_NumericUpDown_ChangeNumber). Returns the out-of-range messages, each for its own box
    // (D35). keepCorrection: READ leaves box 0 alone, as the original.
    QStringList show(const CameraConfig& c, bool keepCorrection = false);
    void opened();  // a camera connected, or a RAW file opened
    bool isReplay() const;
    double toUnit(double celsius) const;
    double toCelsius(double inUnit) const;
    double distanceMin() const;  // the original's conversions (0.55556 for °F)

    LiveSession* session_;
    StatusLog* log_;
    double correction_ = 0.0, ambient_ = 25.1, reflected_ = 25.1, humidity_ = 0.45, emissivity_ = 0.98, distance_ = 1.0;
    float scale_ = 1.0f, offset_ = 0.0f;  // the unit the boxes are in
    CameraConfig fileConfig_;  // a RAW file's configuration, as opened (READ shows it again)
    bool fileIsVideo_ = false;
};

}  // namespace ircam::app

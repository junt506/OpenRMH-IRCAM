// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The original's camera calibration and temperature range controls (calibration design 2026-12-14):
// CalibrateCameraButton (Q, RMH_IRThermalCamera_CalibrateThermalCamera), TempRangeButton (T,
// RMH_IRThermalCamera_ChangeThermalCameraTemperatureRange), the automatic shutter and temperature-drift-based
// calibration timers and the internal camera temperatures of the camera window. The original's Sleep() waits are
// timers here, so the window stays live. UI-neutral.
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

namespace ircam::app {

class LiveSession;
class StatusLog;

class CalibrationController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)    // anything open: Q and T
    Q_PROPERTY(bool connected READ connected NOTIFY changed)    // a camera (not a file): the settings buttons
    Q_PROPERTY(bool calibrating READ calibrating NOTIFY changed)
    Q_PROPERTY(bool rangeSwitching READ rangeSwitching NOTIFY changed)
    Q_PROPERTY(bool highRange READ highRange NOTIFY changed)
    Q_PROPERTY(bool autoShutter READ autoShutter NOTIFY changed)
    Q_PROPERTY(double autoPeriod READ autoPeriod WRITE setAutoPeriod NOTIFY changed)
    Q_PROPERTY(bool driftCalibration READ driftCalibration NOTIFY changed)
    Q_PROPERTY(double driftSetPoint READ driftSetPoint WRITE setDriftSetPoint NOTIFY changed)
    Q_PROPERTY(QString detectorText READ detectorText NOTIFY changed)
    Q_PROPERTY(QString coreText READ coreText NOTIFY changed)
    Q_PROPERTY(QString shutterText READ shutterText NOTIFY changed)
public:
    CalibrationController(LiveSession* session, StatusLog* log, QObject* parent = nullptr);

    bool available() const;
    bool connected() const;
    bool calibrating() const { return calibrating_; }
    bool rangeSwitching() const { return rangeSwitching_; }
    bool highRange() const { return highRange_; }
    bool autoShutter() const { return autoShutter_; }
    double autoPeriod() const { return autoPeriod_; }
    void setAutoPeriod(double seconds);  // AutoCalPeriodUpDown: 5-600 s
    int autoIntervalMs() const { return int(unsigned(autoPeriod_)) * 1000; }  // (unsigned int)Value * 1000
    bool driftCalibration() const { return drift_; }
    double driftSetPoint() const { return driftSetPoint_; }
    void setDriftSetPoint(double value);  // SensorDriftCalUpDown: 0.05-1000
    int driftIntervalMs() const { return 2000; }
    QString detectorText() const { return detector_; }
    QString coreText() const { return core_; }
    QString shutterText() const { return shutter_; }

    Q_INVOKABLE void calibrate();
    Q_INVOKABLE void toggleRange();
    Q_INVOKABLE void toggleAutoShutter();
    Q_INVOKABLE void toggleDriftCalibration();
    Q_INVOKABLE void readInternalTemperatures();
    void autoTick();   // AutoCalTimer_Tick
    void driftTick();  // DriftCalTimer_Tick

signals:
    void changed();

private:
    void notSupported(bool automatic = false);
    void calibrateNow(bool automatic);  // automatic: from a timer (its "not supported" told once per connection)
    void setLowRangeOnConnect();
    void reset();  // RMH_ThermalViewer_HandleSellectedDeviceOrModeChange
    LiveSession* session_;
    StatusLog* log_;
    QTimer autoTimer_, driftTimer_;
    bool calibrating_ = false, rangeSwitching_ = false, highRange_ = false, autoShutter_ = false, drift_ = false;
    double autoPeriod_ = 10.0, driftSetPoint_ = 1.0;
    bool warnedAutomatic_ = false;
    int epoch_ = 0;  // bumped by reset(): a wait started before it does nothing when it ends
    QString detector_, core_, shutter_;
    int session_generation_ = -1;
};

}  // namespace ircam::app

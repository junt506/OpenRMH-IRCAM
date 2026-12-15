// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "calibration_controller.h"

#include <algorithm>
#include <cmath>

#include "ircam/camera/replay_backend.h"
#include "ircam/cameras.h"
#include "live_session.h"
#include "status_log.h"

namespace ircam::app {

namespace {
constexpr int kShutterCloseMs = 500;      // _ThermalCameraShutter_CloseTimeMs
constexpr int kShutterOpenMs = 850;       // _ThermalCameraShutter_OpenTimeMs
constexpr int kPool1RangeReadyMs = 500;   // _ThermalCameraPool1_RangeSwitchReadyTimeMs
constexpr int kRangeReadyMs = 5000;       // _ThermalCameraPool3/4_RangeSwitchReadyTimeMs (pool 5 uses pool 4's)
}  // namespace

CalibrationController::CalibrationController(LiveSession* session, StatusLog* log, QObject* parent)
    : QObject(parent), session_(session), log_(log) {
    detector_ = QStringLiteral("Camera Detector: N/A");
    core_ = QStringLiteral("Camera Core: N/A");
    shutter_ = QStringLiteral("Camera Shutter: N/A");
    connect(&autoTimer_, &QTimer::timeout, this, &CalibrationController::autoTick);
    connect(&driftTimer_, &QTimer::timeout, this, &CalibrationController::driftTick);
    // RMH_IRThermalCamera_InitIRCamera: a camera starts in the low range (SetIRCameraTemperatureRange(LowRange)).
    connect(session_, &LiveSession::opened, this, &CalibrationController::setLowRangeOnConnect);
    // The original's lost connection runs RMH_ThermalViewer_HandleSellectedDeviceOrModeChange: the timers stop.
    connect(session_, &LiveSession::cameraError, this, &CalibrationController::reset);
    connect(session_, &LiveSession::stateChanged, this, [this] {
        // A new camera (or none) starts in the low range with the automatic calibrations off.
        const int generation = session_->isOpen() ? int(session_->generation()) : -1;
        if (generation != session_generation_) {
            session_generation_ = generation;
            reset();
        }
    });
}

bool CalibrationController::available() const { return session_->isOpen(); }

bool CalibrationController::connected() const {
    return session_->isOpen() && dynamic_cast<cam::ReplayBackend*>(session_->backend()) == nullptr;
}

void CalibrationController::reset() {
    autoTimer_.stop();
    driftTimer_.stop();
    autoShutter_ = drift_ = highRange_ = false;
    calibrating_ = rangeSwitching_ = false;
    epoch_++;  // pending waits from before this reset end silently
    warnedAutomatic_ = false;
    emit changed();
}

void CalibrationController::setLowRangeOnConnect() {
    const auto model = camera(session_->cameraIndex());
    const int pool = session_->pool();
    if (!model || !model->supportsHighRange || (pool != 1 && pool != 3 && pool != 5)) return;  // pools 2/4/6: nothing sent
    cam::ICameraBackend* backend = session_->backend();
    if (backend && backend->setRange(false) == cam::ControlResult::Failed && pool == 5)
        log_->writeLine("P3 setTemperatureRange(low) failed: the camera did not accept the command", StatusType::Error);
}

void CalibrationController::notSupported(bool automatic) {
    // The automatic calibrations would repeat it every period: once per connection for them.
    if (automatic && warnedAutomatic_) return;
    if (automatic) warnedAutomatic_ = true;
    log_->writeLine("This Function Is Not Supported For The Camera In This Version Of IRCAM Thermal Viewer", StatusType::Warning);
}

void CalibrationController::calibrate() { calibrateNow(false); }

void CalibrationController::calibrateNow(bool automatic) {
    if (!available() || calibrating_ || rangeSwitching_) return;  // the original's Sleep() kept everything out
    const int pool = session_->pool();
    if (pool == 2 || pool == 4) {
        notSupported(automatic);
        return;
    }
    if (pool != 1 && pool != 3 && pool != 5) return;  // pool 6 and the analysis modes: no case in the original
    cam::ICameraBackend* backend = session_->backend();
    const cam::ControlResult result = backend ? backend->calibrate() : cam::ControlResult::NotSupported;
    if (result == cam::ControlResult::NotSupported) {
        notSupported(automatic);  // the camera's command is not available here (e.g. UVC zoom on V4L2 today)
        return;
    }
    if (result == cam::ControlResult::Failed) {
        if (pool == 5)
            log_->writeLine("P3 triggerShutterCalibration() failed: the camera did not accept the command", StatusType::Error);
        else
            log_->writeLine("Thermal Camera Calibration Failed!", StatusType::Error);
        return;
    }
    calibrating_ = true;
    emit changed();
    log_->writeLine(pool == 3 ? "Thermal Camera Shutter Is Closed..." : "Thermal Camera Is Calibrating...", StatusType::Normal);
    const int wait = pool == 5 ? kShutterCloseMs + kShutterOpenMs : pool == 3 ? kShutterCloseMs + kShutterOpenMs : kShutterCloseMs;
    const std::uint64_t generation = session_->generation();
    QTimer::singleShot(wait, Qt::PreciseTimer, this, [this, pool, generation, epoch = epoch_] {
        if (epoch != epoch_) return;  // reset since (disconnect, another camera, a lost camera): not this operation's
        calibrating_ = false;
        if (session_->isOpen() && session_->generation() == generation) {
            log_->writeLine("Thermal Camera Calibrating Finished.", StatusType::Success);
            if (pool != 5) {  // pools 1 and 3: a new look-up table from the next frame
                session_->regenerateLookUpTable();
                log_->writeLine("Generated New Temperature Look-Up Tabel.", StatusType::Normal);
            }
        }
        emit changed();
    });
}

void CalibrationController::toggleRange() {
    if (!available() || rangeSwitching_ || calibrating_) return;
    const auto model = camera(session_->cameraIndex());
    if (!model || !model->supportsHighRange) return;  // SupportsHighTemperatureRangeFlag false: nothing
    const int pool = session_->pool();
    if (pool == 2 || pool == 4) {
        notSupported();
        return;
    }
    if (pool != 1 && pool != 3 && pool != 5) return;
    const bool high = !highRange_;
    log_->writeLine("Changing Thermal Camera Temperature Range... Please Wait...", StatusType::Normal);
    cam::ICameraBackend* backend = session_->backend();
    const cam::ControlResult result = backend ? backend->setRange(high) : cam::ControlResult::NotSupported;
    if (result == cam::ControlResult::NotSupported) {
        notSupported();
        return;
    }
    if (result == cam::ControlResult::Failed) {  // the range did not change: say so, change nothing
        if (pool == 5)
            log_->writeLine(high ? "P3 setTemperatureRange(high) failed: the camera did not accept the command"
                                 : "P3 setTemperatureRange(low) failed: the camera did not accept the command",
                            StatusType::Error);
        else
            log_->writeLine("Thermal Camera Temperature Range Change Failed!", StatusType::Error);
        return;
    }
    highRange_ = high;  // ThermalCameraHighRangeFlag toggles before the command, as the original
    rangeSwitching_ = true;
    emit changed();
    const std::uint64_t generation = session_->generation();
    QTimer::singleShot(pool == 1 ? kPool1RangeReadyMs : kRangeReadyMs, Qt::PreciseTimer, this, [this, high, generation, epoch = epoch_] {
        if (epoch != epoch_) return;  // reset since: a later operation's flags are not this one's to clear
        rangeSwitching_ = false;
        if (session_->isOpen() && session_->generation() == generation) {
            session_->setRangeFlag(high ? 2 : 1);
            log_->writeLine("Thermal Camera Temperature Range Was Changed", StatusType::Normal);
            emit changed();
            calibrate();
            return;
        }
        emit changed();
    });
}

void CalibrationController::setAutoPeriod(double seconds) {
    autoPeriod_ = std::clamp(seconds, 5.0, 600.0);
    emit changed();
}

void CalibrationController::setDriftSetPoint(double value) {
    driftSetPoint_ = std::clamp(value, 0.05, 1000.0);
    emit changed();
}

void CalibrationController::toggleAutoShutter() {
    if (!autoShutter_ && !connected()) return;
    autoShutter_ = !autoShutter_;
    if (autoShutter_) {
        autoTimer_.start(autoIntervalMs());
        log_->writeLine("Automatic Shutter Calibration Is Enabled", StatusType::Success);
    } else {
        autoTimer_.stop();
    }
    emit changed();
}

void CalibrationController::toggleDriftCalibration() {
    if (!drift_ && !connected()) return;
    drift_ = !drift_;
    if (drift_) {
        driftTimer_.start(driftIntervalMs());
        log_->writeLine("Temperature Drift Base Calibration Is Enabled", StatusType::Success);
    } else {
        driftTimer_.stop();
    }
    emit changed();
}

void CalibrationController::autoTick() {
    if (autoShutter_) calibrateNow(true);  // RMH_IRThermalCamera_AutoShutterCalTimerCallbackHandler
}

void CalibrationController::driftTick() {
    if (!drift_) return;
    const double scale = session_->settings().unitScale;  // SensorTemperatureCalDrift * TemperatureUnitScaleFactor
    if (std::abs(session_->sensorDrift() * scale) >= driftSetPoint_) calibrateNow(true);
}

void CalibrationController::readInternalTemperatures() {
    LivePipeline* pipe = session_->pipeline();
    if (!session_->isOpen() || !pipe) return;
    const auto* cam = pipe->camera();
    const float scale = session_->settings().unitScale, offset = session_->settings().unitOffset;
    const QString unit = session_->unit();
    auto text = [&](const char* label, double value) {
        const float v = float(value) * scale + offset;  // float, as the original's locals
        return QString::fromLatin1(label) + QString::number(double(v), 'f', 3) + unit;
    };
    detector_ = text("Camera Detector: ", cam->temp_fpa);
    core_ = text("Camera Core: ", cam->temp_core);
    shutter_ = text("Camera Shutter: ", cam->temp_shutter);
    emit changed();
}

}  // namespace ircam::app

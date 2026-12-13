// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "camera_config_model.h"

#include <algorithm>
#include <cmath>

#include <QString>

#include "ircam/emissivity.h"
#include "ircam/live_pipeline.h"
#include "status_log.h"

namespace ircam::app {
namespace {

// RMH_Application_ThermalViewer.h.
constexpr double kCorrectionMin = -1000.0, kCorrectionMax = 1000.0;  // _TempCorrectionUpDown_Default*
constexpr double kTempMin = -20.0, kTempMax = 85.0;                  // _AmbientTempUpDown_Default*, _ReflectedTempUpDown_*
constexpr double kDistanceMin = 1.0, kDistanceMax = 100.0;          // _DistanceUpDown_Default*
constexpr double kEmissivityMin = 0.005, kEmissivityMax = 1.0;      // EmissivityUpDown's designer range
constexpr double kHumidityMin = 0.0, kHumidityMax = 1.0;            // HumidityUpDown's designer range

double decimalOf(float f) { return QString::number(double(f), 'g', 7).toDouble(); }  // (System::Decimal)float

bool poolReportsDefaults(const LiveSession& s) {  // RMH_IRThermalCamera_ReadCameraConfigParameters: pools 2, 4, 5
    LiveSession& session = const_cast<LiveSession&>(s);
    if (!session.pipeline()) return true;
    const unsigned pool = session.pipeline()->camera()->ThermalCameraSupportPool;
    return pool == 2 || pool == 4 || pool == 5;
}

}  // namespace

CameraConfigModel::CameraConfigModel(LiveSession* session, StatusLog* log, QObject* parent)
    : QObject(parent), session_(session), log_(log) {
    scale_ = session_->settings().unitScale;
    offset_ = session_->settings().unitOffset;
    show(session_->cameraConfig());
    // Connecting (RMH_IRThermalCamera_ThermalCameraInitialConnectionEvents_Pool4) or opening a recording: the boxes
    // show the camera's configuration (the P2: the defaults; a RAW file: its metadata).
    connect(session_, &LiveSession::pipelineChanged, this, [this] { show(session_->cameraConfig()); });
    connect(session_, &LiveSession::cameraConfigChanged, this, &CameraConfigModel::changed);
    connect(session_, &LiveSession::stateChanged, this, [this] {
        const float scale = session_->settings().unitScale, offset = session_->settings().unitOffset;
        if (scale != scale_ || offset != offset_) {
            // TempUnitCButton_Click: the ranges follow the unit and the boxes show the camera's ambient and reflected
            // temperatures in it (each in its own box: D35).
            scale_ = scale;
            offset_ = offset;
            const CameraConfig c = session_->cameraConfig();
            ambient_ = std::clamp(toUnit(decimalOf(c.ambientC)), temperatureMin(), temperatureMax());
            reflected_ = std::clamp(toUnit(decimalOf(c.reflectedC)), temperatureMin(), temperatureMax());
        }
        emit changed();  // the open state, the unit
    });
}

bool CameraConfigModel::enabled() const { return session_->isOpen(); }

double CameraConfigModel::toUnit(double celsius) const { return celsius * double(scale_) + double(offset_); }

double CameraConfigModel::toCelsius(double v) const {  // RMH_ThermalViewer_SetCameraConfigParameters
    if (offset_ == 32.0f) return 0.55556 * (v - 32.0);  // °F
    if (offset_ > 273.0f) return v - 273.15;            // K
    return v;
}

double CameraConfigModel::temperatureMin() const { return toUnit(kTempMin); }
double CameraConfigModel::temperatureMax() const { return toUnit(kTempMax); }
QString CameraConfigModel::unit() const { return session_->unit(); }

void CameraConfigModel::setCorrection(double v) {
    correction_ = std::clamp(v, kCorrectionMin, kCorrectionMax);
    emit changed();
}
void CameraConfigModel::setAmbient(double v) {
    ambient_ = std::clamp(v, temperatureMin(), temperatureMax());
    emit changed();
}
void CameraConfigModel::setReflected(double v) {
    reflected_ = std::clamp(v, temperatureMin(), temperatureMax());
    emit changed();
}
void CameraConfigModel::setHumidity(double v) {
    humidity_ = std::clamp(v, kHumidityMin, kHumidityMax);
    emit changed();
}
void CameraConfigModel::setEmissivity(double v) {
    emissivity_ = std::clamp(v, kEmissivityMin, kEmissivityMax);
    emit changed();
}
void CameraConfigModel::setDistance(double v) {
    distance_ = std::clamp(v, kDistanceMin, kDistanceMax);
    emit changed();
}

// RMH_Winforms_NumericUpDown_ChangeNumber: (System::Decimal)float keeps the float's 7 significant digits (25.1f
// is 25.1); the box shows its decimals but keeps the value, so SET gives back exactly what was shown.
void CameraConfigModel::show(const CameraConfig& c) {
    correction_ = decimalOf(c.correction);
    ambient_ = toUnit(decimalOf(c.ambientC));
    reflected_ = toUnit(decimalOf(c.reflectedC));
    humidity_ = decimalOf(c.humidity);
    emissivity_ = decimalOf(c.emissivity);
    distance_ = decimalOf(c.distance);
    emit changed();
}

QVariantList CameraConfigModel::materials() const {
    QVariantList out;
    for (int i = 0; i < emissivityCount(); i++) {
        const EmissivityEntry e = ircam::emissivity(i);
        out << QVariantMap{{QStringLiteral("name"), QString::fromUtf8(e.material.data(), qsizetype(e.material.size()))},
                           {QStringLiteral("value"), e.dialogValue()}};
    }
    return out;
}

void CameraConfigModel::set() {
    CameraConfig c;
    c.correction = float(correction_);
    c.ambientC = float(toCelsius(ambient_));
    c.reflectedC = float(toCelsius(reflected_));
    c.humidity = float(humidity_);
    c.emissivity = float(emissivity_);
    c.distance = float(distance_);
    session_->applyCameraConfig(c);  // without a camera the original still wrote IRCamera and its message
    if (log_) log_->writeLine("New Thermal Camera Configuration Has Been Set.", StatusType::Success);
}

void CameraConfigModel::read() {
    if (!session_->isOpen()) return;  // IRCamera.ConnectedFlag
    // Pools 2, 4 and 5 (the P2) report the defaults; the others (and a RAW file) their stored configuration.
    const CameraConfig c = poolReportsDefaults(*session_) ? CameraConfig{} : session_->cameraConfig();
    show(c);
    // Out of a box's range: the default, with the original's message, each named for its own box (D35).
    const CameraConfig d{};
    const auto check = [&](double& box, double value, double lo, double hi, double fallback, const char* message) {
        if (value >= lo && value <= hi) return;
        box = fallback;
        if (log_) log_->writeLine(message, StatusType::Error);
    };
    check(ambient_, ambient_, temperatureMin(), temperatureMax(), toUnit(d.ambientC),
          "Ambient Temperature Setting Was Out Of Range - Using Default Value.");
    check(reflected_, reflected_, temperatureMin(), temperatureMax(), toUnit(d.reflectedC),
          "Reflected Temperature Setting Was Out Of Range - Using Default Value.");
    check(humidity_, humidity_, kHumidityMin, kHumidityMax, d.humidity, "Humidity Setting Was Out Of Range - Using Default Value.");
    check(emissivity_, emissivity_, kEmissivityMin, kEmissivityMax, d.emissivity, "Emissivity Setting Was Out Of Range - Using Default Value.");
    check(distance_, distance_, kDistanceMin, kDistanceMax, d.distance, "Distance Setting Was Out Of Range - Using Default Value.");
    emit changed();
}

void CameraConfigModel::recoverDefaults() { show(CameraConfig{}); }

void CameraConfigModel::loadMaterial(int row) {
    if (row < 0 || row >= emissivityCount()) return;
    const EmissivityEntry e = ircam::emissivity(row);
    setEmissivity(e.dialogValue());
    set();
    if (!log_) return;
    const QString name = QString::fromUtf8(e.material.data(), qsizetype(e.material.size()));
    log_->writeLine(QStringLiteral("Material Sellected: %1").arg(name).toStdString(), StatusType::Normal);
    log_->writeLine(QStringLiteral("Material Emissivity: %1").arg(double(e.value), 0, 'f', 2).toStdString(), StatusType::Normal);
    log_->writeLine("New Emissivity Value Has Been Set!", StatusType::Success);
}

}  // namespace ircam::app

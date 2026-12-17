// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "reference_check.h"

#include <cmath>
#include <utility>

#include <QSettings>

#include "ircam/live_pipeline.h"
#include "ircam/temperature.h"
#include "live_session.h"
#include "status_log.h"

namespace ircam::app {
namespace {

constexpr int kFrames = 25;  // a second of the P2: its noise (0.05 deg C a pixel) averages out
constexpr int kHalf = 2;     // 5 x 5 pixels in the middle
constexpr std::size_t kMostPoints = 8;
// One value, a line per point. Not a QSettings array: removed and written again, the Windows registry lost it.
const QString kPointsKey = QStringLiteral("reference/points");

}  // namespace

ReferenceCheck::ReferenceCheck(LiveSession* session, StatusLog* log, QObject* parent) : QObject(parent), session_(session), log_(log) {
    QSettings s;
    enabled_ = s.value(QStringLiteral("reference/enabled"), true).toBool();
    for (const QString& line : s.value(kPointsKey).toStringList()) {
        const QStringList v = line.split(QLatin1Char(' '));
        if (v.size() != 4 || points_.size() >= kMostPoints) continue;
        points_.push_back({{v[0].toDouble(), v[1].toDouble()}, v[2].toDouble(), v[3].toDouble()});
    }
    if (!apply()) points_.clear();  // a damaged settings file: no correction
    connect(session_, &LiveSession::frameProcessed, this, &ReferenceCheck::onFrame);
    connect(session_, &LiveSession::stateChanged, this, [this] {
        if (measuring() && !session_->isOpen()) wanted_ = 0;  // the camera went while measuring
        emit changed();  // the unit, the model or the camera
    });
}

ReferenceCheck::~ReferenceCheck() { setApparentCorrection({}); }

bool ReferenceCheck::available() const {
    LivePipeline* pipe = session_->isOpen() ? session_->pipeline() : nullptr;
    return pipe && isRadiometric(*pipe->camera()) && session_->lastFrame();
}

double ReferenceCheck::shown(double celsius) const { return celsius * session_->settings().unitScale + session_->settings().unitOffset; }

void ReferenceCheck::setEnabled(bool on) {
    if (on == enabled_) return;
    enabled_ = on;
    apply();
    save();
    emit changed();
}

QVariantList ReferenceCheck::points() const {
    QVariantList out;
    const auto text = [this](double c) { return QString::number(shown(c), 'f', 1) + QLatin1Char(' ') + session_->unit(); };
    for (const Point& p : points_)
        out << QVariantMap{{QStringLiteral("camera"), text(p.cameraC)}, {QStringLiteral("thermometer"), text(p.thermometerC)}};
    return out;
}

QString ReferenceCheck::summary() const {
    if (points_.empty()) return QStringLiteral("Not checked yet: readings are the camera's own.");
    if (!enabled_) return QStringLiteral("Switched off: readings are the camera's own.");
    const auto by = [this](double c) {
        const double d = (fitted_.gain * c + fitted_.offset - c) * session_->settings().unitScale;
        return QStringLiteral("%1%2").arg(d < 0 ? QStringLiteral("−") : QStringLiteral("+")).arg(std::fabs(d), 0, 'f', 1);
    };
    if (fitted_.gain == 1.0) return QStringLiteral("Readings corrected by about %1 %2.").arg(by(points_.front().reference.apparentC), session_->unit());
    return QStringLiteral("Readings corrected by about %1 at %2 and %3 at %4 %5.")
        .arg(by(20.0)).arg(shown(20.0), 0, 'f', 0).arg(by(80.0)).arg(shown(80.0), 0, 'f', 0).arg(session_->unit());
}

void ReferenceCheck::add(double thermometer) {
    if (!available()) {
        log_->writeLine("Connect A Camera And Use The Physical Temperature Model First.", StatusType::Warning);
        return;
    }
    if (measuring()) return;
    if (points_.size() >= kMostPoints) {
        log_->writeLine("No More Thermometer Points: Remove One First.", StatusType::Warning);
        return;
    }
    const double scale = session_->settings().unitScale;
    thermometerC_ = (thermometer - session_->settings().unitOffset) / (scale != 0 ? scale : 1.0);
    sum_ = 0;
    taken_ = 0;
    wanted_ = session_->running() ? kFrames : 1;  // stopped: the frame shown
    if (session_->running()) emit changed();
    else onFrame();
}

void ReferenceCheck::onFrame() {
    if (!measuring()) return;
    const LiveFrame* f = session_->lastFrame();
    if (!f || f->width < 2 * kHalf + 1 || f->height < 2 * kHalf + 1) return;
    const std::uint32_t cx = f->width / 2, cy = f->height / 2;
    double raw = 0;
    for (std::uint32_t y = cy - kHalf; y <= cy + kHalf; y++)
        for (std::uint32_t x = cx - kHalf; x <= cx + kHalf; x++) raw += f->thermal[std::size_t(y) * f->width + x];
    sum_ += raw / ((2 * kHalf + 1) * (2 * kHalf + 1));
    if (++taken_ >= wanted_) finish();
}

void ReferenceCheck::finish() {
    wanted_ = 0;
    const auto& camera = *session_->pipeline()->camera();
    radiometry::Scene scene;
    scene.emissivity = camera.EmissivitySetting;
    scene.reflectedC = camera.ReflectedTemperatureSetting;
    scene.ambientC = camera.AmbientTemperatureSetting;
    scene.humidity = camera.HumiditySetting;
    scene.distanceMetres = camera.DistanceSetting;
    const auto& band = radiometry::defaultBand();
    const double apparentK = sum_ / taken_ / 64.0;  // pools 2, 4 and 5: kelvin x 64
    Point p;
    p.reference.apparentC = apparentK - 273.15;
    // The temperature correction box is added to every reading after the model: not the camera's error.
    p.reference.shouldBeC = radiometry::firmwareKelvin(band, scene, thermometerC_ - camera.TemperatureCorrectionSetting + 273.15) - 273.15;
    p.cameraC = radiometry::objectKelvin(band, scene, apparentK) - 273.15 + camera.TemperatureCorrectionSetting;
    p.thermometerC = thermometerC_;
    points_.push_back(p);
    const bool was = std::exchange(enabled_, true);
    if (!apply()) {
        points_.pop_back();
        enabled_ = was;
        apply();
        log_->writeLine("The Camera And The Thermometer Are Too Far Apart: Check The Emissivity, The Aim And The Distance.", StatusType::Error);
    } else {
        save();
        log_->writeLine("The Camera Has Been Checked Against The Thermometer.", StatusType::Success);
    }
    emit changed();
}

bool ReferenceCheck::apply() {
    std::vector<radiometry::ReferencePoint> references;
    for (const Point& p : points_) references.push_back(p.reference);
    const auto fitted = radiometry::fitCorrection(references);
    if (!fitted) return false;
    fitted_ = *fitted;
    setApparentCorrection(enabled_ ? fitted_ : radiometry::ApparentCorrection{});
    session_->readingsChanged();
    return true;
}

void ReferenceCheck::removeLast() {
    if (points_.empty()) return;
    points_.pop_back();
    if (!apply()) points_.clear(), apply();
    save();
    emit changed();
}

void ReferenceCheck::clear() {
    points_.clear();
    apply();
    save();
    emit changed();
}

void ReferenceCheck::save() const {
    QSettings s;
    s.setValue(QStringLiteral("reference/enabled"), enabled_);
    QStringList lines;
    for (const Point& p : points_) {
        QStringList v;
        for (double d : {p.reference.apparentC, p.reference.shouldBeC, p.cameraC, p.thermometerC}) v << QString::number(d, 'g', 17);
        lines << v.join(QLatin1Char(' '));
    }
    s.setValue(kPointsKey, lines);
}

}  // namespace ircam::app

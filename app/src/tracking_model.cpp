// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "tracking_model.h"

#include <QPointF>
#include <QRectF>
#include <QSettings>

#include "live_session.h"
#include "live_view.h"
#include "measurement_model.h"

namespace ircam::app {
namespace {
constexpr int kUnseenAfter = 2;  // frames without its object before a target counts as unseen (a detector's blink does not)
}

TrackingModel::TrackingModel(LiveSession* session, QObject* parent) : QObject(parent), session_(session) {
    custom_ = warmPresets()[kCustomPreset];
    QSettings settings;
    custom_.warmth = settings.value(QStringLiteral("tracking/custom/warmth"), custom_.warmth).toDouble();
    custom_.minArea = settings.value(QStringLiteral("tracking/custom/minArea"), custom_.minArea).toInt();
    custom_.maxArea = settings.value(QStringLiteral("tracking/custom/maxArea"), custom_.maxArea).toInt();
    custom_.minTemp = settings.value(QStringLiteral("tracking/custom/minTemp"), custom_.minTemp).toDouble();
    custom_.maxTemp = settings.value(QStringLiteral("tracking/custom/maxTemp"), custom_.maxTemp).toDouble();
    tracker_.setSingle(mode_ == Hottest);
    connect(session_, &LiveSession::frameProcessed, this, [this] {
        if (enabled_) update();
    });
    connect(session_, &LiveSession::pipelineChanged, this, &TrackingModel::clear);  // a new camera starts fresh
    connect(session_, &LiveSession::cameraError, this, &TrackingModel::clear);      // unplugged: no frozen tiles
    connect(session_, &LiveSession::stateChanged, this, [this] {
        if (!session_->isOpen() && !tracks_.isEmpty()) clear();
    });
}

WarmPreset TrackingModel::currentPreset() const {
    return preset_ == kCustomPreset ? custom_ : warmPresets()[std::size_t(std::clamp(preset_, 0, kCustomPreset))];
}

QStringList TrackingModel::presetNames() const {
    QStringList out;
    for (const WarmPreset& p : warmPresets()) out << QString::fromLatin1(p.name);
    return out;
}

void TrackingModel::setEnabled(bool on) {
    if (enabled_ == on) return;
    enabled_ = on;
    if (!on) clear();
    emit settingsChanged();
}

void TrackingModel::setMode(int mode) {
    mode = std::clamp(mode, int(Hottest), int(Moving));
    if (mode == mode_) return;  // re-selecting the lit mode keeps a chosen lock
    mode_ = mode;
    tracker_.setSingle(mode_ == Hottest);
    publish();
    emit settingsChanged();
}

void TrackingModel::setPreset(int index) {
    preset_ = std::clamp(index, 0, kCustomPreset);
    sensitivity_ = 0.0;  // the preset's own warmth until the slider moves
    tracker_.reset();
    detector_.reset();
    camera_.reset();
    publish();
    emit settingsChanged();
}

void TrackingModel::setSensitivity(double celsius) {
    if (preset_ == kCustomPreset && celsius > 0.0) {  // Custom's warmth is the slider, remembered
        setCustom(celsius, custom_.minArea, custom_.maxArea, custom_.minTemp, custom_.maxTemp);
        sensitivity_ = 0.0;
        emit settingsChanged();
        return;
    }
    sensitivity_ = celsius;
    emit settingsChanged();
}

void TrackingModel::setCustom(double warmth, int minArea, int maxArea, double minTemp, double maxTemp) {
    custom_.warmth = warmth;
    custom_.minArea = minArea;
    custom_.maxArea = std::max(minArea, maxArea);
    custom_.minTemp = minTemp;
    custom_.maxTemp = std::max(minTemp, maxTemp);
    QSettings settings;
    settings.setValue(QStringLiteral("tracking/custom/warmth"), custom_.warmth);
    settings.setValue(QStringLiteral("tracking/custom/minArea"), custom_.minArea);
    settings.setValue(QStringLiteral("tracking/custom/maxArea"), custom_.maxArea);
    settings.setValue(QStringLiteral("tracking/custom/minTemp"), custom_.minTemp);
    settings.setValue(QStringLiteral("tracking/custom/maxTemp"), custom_.maxTemp);
    emit settingsChanged();
}

void TrackingModel::pin(int id) {
    for (const WarmTrack& t : tracker_.tracks())
        if (t.id == id) {
            tracker_.pin(id, !t.pinned);
            break;
        }
    publish();
}

void TrackingModel::dismiss(int id) {
    tracker_.dismiss(id);
    publish();
}

bool TrackingModel::lockTrack(int id) {
    if (testing_) {  // tests: the candidate becomes the shown target, the shown one a candidate
        for (int i = 0; i < candidates_.size(); i++) {
            const QVariantMap c = candidates_[i].toMap();
            if (c.value(QStringLiteral("id")).toInt() != id || tracks_.isEmpty()) continue;
            QVariantMap shown = tracks_.first().toMap();
            candidates_[i] = QVariantMap{{QStringLiteral("id"), shown.value(QStringLiteral("id"))}, {QStringLiteral("box"), shown.value(QStringLiteral("box"))}};
            shown.insert(QStringLiteral("id"), id);
            shown.insert(QStringLiteral("box"), c.value(QStringLiteral("box")));
            shown.insert(QStringLiteral("centre"), c.value(QStringLiteral("box")).toRectF().center());
            shown.insert(QStringLiteral("core"), c.value(QStringLiteral("box")));  // not the old target's core
            tracks_[0] = shown;
            emit tracksChanged();
            return true;
        }
        return false;
    }
    const bool locked = tracker_.lock(id);
    publish();
    return locked;
}

bool TrackingModel::lockAt(double x, double y) {
    const bool locked = tracker_.lockAt(x, y);
    publish();
    return locked;
}

void TrackingModel::clear() {
    tracker_.reset();
    detector_.reset();
    camera_.reset();
    testing_ = false;
    if (!tracks_.isEmpty() || !candidates_.isEmpty()) {
        tracks_.clear();
        candidates_.clear();
        emit tracksChanged();
    }
}

void TrackingModel::update() {
    if (testing_) return;
    LivePipeline* pipe = session_->pipeline();
    const LiveFrame* f = session_->lastFrame();
    if (!pipe || !f) return;
    const std::span<const float> celsius = pipe->temperatureFieldCelsius();
    const WarmPreset p = currentPreset();
    const bool moving = mode_ == Moving;
    const FrameMotion motion = camera_.update(celsius, f->width, f->height);
    const auto objects = detector_.detect(celsius, f->width, f->height, p, sensitivity_, moving, motion);
    tracker_.update(objects, moving, detector_.movementPaused(), f->width, f->height, motion);
    publish();
}

void TrackingModel::publish() {
    if (testing_) return;
    const LiveViewSettings& s = session_->settings();
    QVariantList out;
    for (const WarmTrack& t : tracker_.shown()) {
        const double peak = t.peak * s.unitScale + s.unitOffset;
        out << QVariantMap{{QStringLiteral("id"), t.id},
                           {QStringLiteral("slot"), t.slot},
                           {QStringLiteral("colour"), MeasurementModel::distinctColour(t.slot)},
                           {QStringLiteral("box"), QRectF(t.x, t.y, t.w, t.h)},
                           {QStringLiteral("centre"), QPointF(t.ax, t.ay)},  // the aim: the hot core's middle
                           {QStringLiteral("core"), QRectF(t.kx, t.ky, t.kw, t.kh)},
                           {QStringLiteral("peak"), peak},
                           {QStringLiteral("label"), LiveView::temperatureLabel("Max", peak, session_->unit())},
                           {QStringLiteral("pinned"), t.pinned},
                           {QStringLiteral("lost"), t.lost},
                           {QStringLiteral("seen"), t.misses <= kUnseenAfter},
                           {QStringLiteral("locked"), tracker_.single() && t.id == tracker_.lockedId()}};
    }
    tracks_ = out;
    candidates_.clear();
    for (const WarmTrack& t : tracker_.candidates())
        candidates_ << QVariantMap{{QStringLiteral("id"), t.id}, {QStringLiteral("box"), QRectF(t.x, t.y, t.w, t.h)}};
    emit tracksChanged();
}

// Tests only: shows these tracks as they are (tracking pauses until it is turned off or the camera changes).

void TrackingModel::setTestTracks(const QVariantList& tracks, const QVariantList& candidates) {
    testing_ = true;
    tracks_ = tracks;
    candidates_ = candidates;
    emit tracksChanged();
}

}  // namespace ircam::app

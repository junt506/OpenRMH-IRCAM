// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "playback_model.h"

#include <cmath>

#include "ircam/camera/replay_backend.h"
#include "ircam/live_pipeline.h"
#include "live_session.h"

namespace ircam::app {
namespace {

// .NET Framework Single.ToString() (RMH_Conversion_FloatToSystemString): "G7".
QString dotNetFloat(float v) { return QString::number(double(v), 'g', 7); }

}  // namespace

PlaybackModel::PlaybackModel(LiveSession* session, QObject* parent) : QObject(parent), session_(session) {
    connect(session_, &LiveSession::frameProcessed, this, &PlaybackModel::refresh);
    connect(session_, &LiveSession::stateChanged, this, [this] {
        if (session_->unit() != unit_) {  // the information labels follow the unit, as the original's
            unit_ = session_->unit();
            emit changed();
        }
        refresh();
    });
    connect(session_, &LiveSession::pipelineChanged, this, &PlaybackModel::refresh);
}

cam::ReplayBackend* PlaybackModel::replay() const {
    auto* r = dynamic_cast<cam::ReplayBackend*>(session_->backend());
    return r && r->isOpen() && r->frameCount() > 1 ? r : nullptr;  // a snapshot (one frame) has no playback
}

void PlaybackModel::refresh() {
    const bool isActive = active();
    // Paused, the frame asked for (a step or a seek shows at once, as the original's labels did); playing, the frame
    // delivered.
    const int pos = isActive ? int(replay()->paused() ? replay()->target() : replay()->position()) : 0;
    if (isActive == wasActive_ && pos == position_) return;
    wasActive_ = isActive;
    position_ = pos;
    emit changed();
}

bool PlaybackModel::playing() const {
    const auto* r = replay();
    return r && !r->paused();
}

int PlaybackModel::frameCount() const {
    const auto* r = replay();
    return r ? int(r->frameCount()) : 0;
}

double PlaybackModel::fps() const {
    const auto* r = replay();
    return r ? r->format().fps : 0.0;
}

double PlaybackModel::durationSeconds() const {  // RAWVideoFileInfo::DurationTime = frames / fps
    return fps() > 0 ? frameCount() / fps() : 0.0;
}

// FormatUpdataAndDisplayElapsedAndRemainingTimeLabels: elapsed = frame period x current frame, remaining = the rest.
QString PlaybackModel::elapsedText() const {
    if (frameCount() == 0) return formatTime(0);
    return formatTime(std::floor(durationSeconds() / frameCount() * 1000.0 * position_));
}

QString PlaybackModel::remainingText() const {
    if (frameCount() == 0) return formatTime(0);
    const double elapsed = std::floor(durationSeconds() / frameCount() * 1000.0 * position_);
    return formatTime(std::floor(durationSeconds() * 1000.0 - elapsed));
}

QString PlaybackModel::formatTime(double milliseconds) {
    const auto ms = static_cast<unsigned long>(std::max(0.0, milliseconds));
    return QStringLiteral("%1:%2:%3:%4")
        .arg((ms / 3600000) % 720, 3, 10, QLatin1Char('0'))
        .arg((ms / 60000) % 60, 2, 10, QLatin1Char('0'))
        .arg((ms / 1000) % 60, 2, 10, QLatin1Char('0'))
        .arg(ms % 1000, 3, 10, QLatin1Char('0'));
}

// The original's labels (VideoPlayBackTools constructor and the unit handler): IRCamera's settings, which hold the
// recording's (LiveSession applies its metadata); ambient and reflected in the selected unit.
QVariantMap PlaybackModel::info() const {
    const auto* r = replay();
    LivePipeline* pipe = session_->pipeline();
    if (!r || !pipe) return {};
    const auto& cam = *pipe->camera();
    const QString unit = session_->unit();
    const LiveViewSettings& s = session_->settings();
    auto inUnit = [&](float c) { return dotNetFloat(c * s.unitScale + s.unitOffset) + QStringLiteral(" ") + unit; };
    const auto& f = r->format();
    return {
        {QStringLiteral("correction"), dotNetFloat(cam.TemperatureCorrectionSetting) + QStringLiteral(" ") + unit},
        {QStringLiteral("ambient"), inUnit(cam.AmbientTemperatureSetting)},
        {QStringLiteral("reflected"), inUnit(cam.ReflectedTemperatureSetting)},
        {QStringLiteral("humidity"), dotNetFloat(cam.HumiditySetting) + QStringLiteral(" %RH")},
        {QStringLiteral("emissivity"), dotNetFloat(cam.EmissivitySetting)},
        {QStringLiteral("distance"), QString::number(static_cast<unsigned int>(cam.DistanceSetting)) + QStringLiteral(" Meter")},
        {QStringLiteral("duration"), dotNetFloat(float(durationSeconds())) + QStringLiteral(" Sec")},
        {QStringLiteral("frames"), QString::number(frameCount()) + QStringLiteral(" Frames")},
        {QStringLiteral("frameRate"), QString::number(static_cast<unsigned int>(fps())) + QStringLiteral(" FPS")},  // truncated, as the original
        {QStringLiteral("frameWidth"), QString::number(f.width) + QStringLiteral(" Pixels")},
        {QStringLiteral("frameHeight"), QString::number(int(f.height) - int(cam.FrameMetadataSize)) + QStringLiteral(" Pixels")},
    };
}

void PlaybackModel::setKeepShown(bool on) {
    keepShown_ = on;
    emit changed();
}

void PlaybackModel::playStop() {
    auto* r = replay();
    if (!r) return;
    r->setPaused(!r->paused());
    emit changed();
}

// Steps count from the frame asked for, so two quick clicks are two frames.
void PlaybackModel::stepForward() {
    auto* r = replay();
    if (!r) return;
    const auto from = r->paused() ? r->target() : r->position(), n = r->frameCount();
    seek(int(from + 1 >= n ? 0 : from + 1));
}

void PlaybackModel::stepBackward() {
    auto* r = replay();
    if (!r) return;
    const auto from = r->paused() ? r->target() : r->position();
    seek(int(from == 0 ? r->frameCount() - 1 : from - 1));
}

void PlaybackModel::seek(int frame) {
    auto* r = replay();
    if (!r) return;
    r->seek(std::uint64_t(std::max(0, frame)));
    if (LivePipeline* pipe = session_->pipeline()) pipe->resetClearView();  // no blend of the old frames into the new one
    emit session_->jumped();  // nor any other average (Steady Surface)
    refresh();
}

}  // namespace ircam::app

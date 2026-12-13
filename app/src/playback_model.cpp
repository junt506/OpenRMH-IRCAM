// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "playback_model.h"

#include <cmath>

#include "ircam/camera/replay_backend.h"
#include "live_session.h"

namespace ircam::app {
namespace {

// .NET Framework Single.ToString() (RMH_Conversion_FloatToSystemString): "G7".
QString dotNetFloat(float v) { return QString::number(double(v), 'g', 7); }

}  // namespace

PlaybackModel::PlaybackModel(LiveSession* session, QObject* parent) : QObject(parent), session_(session) {
    connect(session_, &LiveSession::frameProcessed, this, &PlaybackModel::refresh);
    connect(session_, &LiveSession::stateChanged, this, &PlaybackModel::refresh);
    connect(session_, &LiveSession::pipelineChanged, this, &PlaybackModel::refresh);
}

cam::ReplayBackend* PlaybackModel::replay() const {
    auto* r = dynamic_cast<cam::ReplayBackend*>(session_->backend());
    return r && r->isOpen() && r->frameCount() > 1 ? r : nullptr;  // a snapshot (one frame) has no playback
}

void PlaybackModel::refresh() {
    const bool isActive = active();
    const int pos = isActive ? int(replay()->position()) : 0;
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

// The original's labels (VideoPlayBackTools constructor), from the recording's metadata row.
QVariantMap PlaybackModel::info() const {
    const auto* r = replay();
    if (!r) return {};
    const RAWFileIDFormat& m = r->metadata();
    const QString unit = session_->unit();
    const auto& f = r->format();
    return {
        {QStringLiteral("correction"), dotNetFloat(m.RecordingTempCorrectionSetting) + QStringLiteral(" ") + unit},
        {QStringLiteral("ambient"), dotNetFloat(m.RecordingAmbientTempSetting) + QStringLiteral(" ") + unit},
        {QStringLiteral("reflected"), dotNetFloat(m.RecordingReflectedTempSetting) + QStringLiteral(" ") + unit},
        {QStringLiteral("humidity"), dotNetFloat(m.RecordingHumiditySetting) + QStringLiteral(" %RH")},
        {QStringLiteral("emissivity"), dotNetFloat(m.RecordingEmissivitySetting)},
        {QStringLiteral("distance"), QString::number(m.RecordingDistanceSetting) + QStringLiteral(" Meter")},
        {QStringLiteral("duration"), dotNetFloat(float(durationSeconds())) + QStringLiteral(" Sec")},
        {QStringLiteral("frames"), QString::number(frameCount()) + QStringLiteral(" Frames")},
        {QStringLiteral("frameRate"), QString::number(int(std::lround(fps()))) + QStringLiteral(" FPS")},
        {QStringLiteral("frameWidth"), QString::number(f.width) + QStringLiteral(" Pixels")},
        {QStringLiteral("frameHeight"), QString::number(int(f.height) - int(m.FileMetaDataSizeID)) + QStringLiteral(" Pixels")},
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

void PlaybackModel::stepForward() {
    auto* r = replay();
    if (!r) return;
    const auto n = r->frameCount();
    r->seek(r->position() + 1 >= n ? 0 : r->position() + 1);
}

void PlaybackModel::stepBackward() {
    auto* r = replay();
    if (!r) return;
    r->seek(r->position() == 0 ? r->frameCount() - 1 : r->position() - 1);
}

void PlaybackModel::seek(int frame) {
    auto* r = replay();
    if (r) r->seek(std::uint64_t(std::max(0, frame)));
}

}  // namespace ircam::app

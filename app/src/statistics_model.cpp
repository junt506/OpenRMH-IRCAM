// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "statistics_model.h"

#include "ircam/live_pipeline.h"
#include "ircam/text_format.h"
#include "live_session.h"
#include "status_log.h"

namespace ircam::app {
namespace {

QString net(double v, int decimals) { return QString::fromStdString(formatDotNetFixed(v, decimals)); }
QString netSingle(float v, int decimals) { return QString::fromStdString(formatDotNetSingleFixed(v, decimals)); }
QVariantMap row(const char* label, const QString& value) {
    return {{QStringLiteral("label"), QString::fromUtf8(label)}, {QStringLiteral("value"), value}};
}

}  // namespace

StatisticsModel::StatisticsModel(LiveSession* session, StatusLog* log, QObject* parent)
    : QObject(parent), session_(session), log_(log) {
    scale_ = session_->settings().unitScale;
    offset_ = session_->settings().unitOffset;
    connect(session_, &LiveSession::frameProcessed, this, &StatisticsModel::frame);
    connect(session_, &LiveSession::stateChanged, this, [this] {
        const float scale = session_->settings().unitScale, offset = session_->settings().unitOffset;
        if (scale != scale_ || offset != offset_) {  // the unit change resets the peaks
            scale_ = scale;
            offset_ = offset;
            maxPeak_ = 0.0;
            minPeak_ = 2000.0;
            compute();  // the original recomputes from the (frozen) frame in the new unit on its next loop
        }
        emit changed();
    });
    connect(session_, &LiveSession::pipelineChanged, this, &StatisticsModel::changed);
}

void StatisticsModel::open() {
    if (shown_) {
        if (log_) log_->writeLine("Live View Statistics Window Is Already Open!", StatusType::Normal);
        return;
    }
    setShown(true);
}

void StatisticsModel::setShown(bool on) {
    if (on == shown_) return;
    shown_ = on;
    if (!shown_) front_ = false;  // the original builds a new window (the box unchecked) each time
    emit shownChanged();
    if (shown_) compute();  // opened while stopped: the frozen frame
}

void StatisticsModel::setAlwaysInFront(bool on) {
    front_ = on;
    emit shownChanged();
}

void StatisticsModel::resetMaxPeak() {
    maxPeak_ = 0.0;
    emit changed();
}

void StatisticsModel::resetMinPeak() {
    minPeak_ = 2000.0;
    emit changed();
}

void StatisticsModel::frame() {
    if (!shown_) return;
    LivePipeline* pipe = session_->pipeline();
    const unsigned every = pipe && pipe->camera()->FrameRate > 0 ? unsigned(pipe->camera()->FrameRate) : 25u;
    if (++rateCounter_ >= every) {  // the label refreshes every FrameRate frames
        rateCounter_ = 0;
        frameRate_ = session_->fps();
        haveFrameRate_ = true;
    }
    compute();
}

// RMH_ThermalViewer_CalLiveViewStatisticsData.
void StatisticsModel::compute() {
    if (!shown_) return;
    const LiveFrame* f = session_->lastFrame();
    LivePipeline* pipe = session_->pipeline();
    if (!f || !pipe) return;
    const auto* cam = pipe->camera();
    drift_ = session_->calibrationDetectorTemperature() - cam->temp_fpa;  // SensorTemperatureCalDrift
    span_ = f->maximum - f->minimum;
    average_ = f->average;
    rangeUsage_ = double(cam->Tmax_Tmp_Raw) / 16383.0 * 100.0;
    driftError_ = drift_ / (f->minimum - f->maximum) * 100.0;
    if (f->maximum > maxPeak_) maxPeak_ = f->maximum;
    if (f->minimum < minPeak_) minPeak_ = f->minimum;
    computed_ = true;
    emit changed();
}

QVariantList StatisticsModel::rows() const {
    LivePipeline* pipe = session_->isOpen() ? const_cast<LiveSession*>(session_)->pipeline() : nullptr;
    const auto* cam = pipe ? pipe->camera() : nullptr;
    const QString unit = session_->unit();
    const auto temperature = [&](double v) { return computed_ ? net(v, 3) + QLatin1Char(' ') + unit : QString(); };  // "F3"
    QVariantList out;
    out << row("Thermal Camera Name:", cam ? QString::fromStdString(session_->device().name) : QString());
    // x UltraResolutionScaleFactor while Ultra Resolution is on (StatisticsWindow), as the original.
    const int k = session_->ultraResolution() ? int(kUltraResolutionScale) : 1;
    out << row("Camera Resolution, Width:", cam ? QStringLiteral("%1 Pixels").arg(int(cam->FrameWidth) * k) : QString());
    out << row("Camera Resolution, Height:",
               cam ? QStringLiteral("%1 Pixels").arg((int(cam->FrameHeight) - int(cam->FrameMetadataSize)) * k) : QString());
    const float cal[6] = {cam ? cam->CalValue0 : 0.0f, cam ? cam->CalValue1 : 0.0f, cam ? cam->CalValue2 : 0.0f,
                          cam ? cam->CalValue3 : 0.0f, cam ? cam->CalValue4 : 0.0f, cam ? cam->CalValue5 : 0.0f};
    const int decimals[6] = {1, 6, 6, 8, 6, 6};
    const char* calLabels[6] = {"Sensor Calibration Value 0:", "Sensor Calibration Value 1:", "Sensor Calibration Value 2:",
                                "Sensor Calibration Value 3:", "Sensor Calibration Value 4:", "Sensor Calibration Value 5:"};
    for (int i = 0; i < 6; i++) out << row(calLabels[i], cam ? netSingle(cal[i], decimals[i]) : QString());
    out << row("Live View Frame Rate:", haveFrameRate_ ? net(frameRate_, 2) + QStringLiteral(" FPS") : QString());
    out << row("Number Of Captured Frames:", cam ? QString::number(session_->framesArrived()) : QString());
    out << row("Live View Temperature, Span:", temperature(span_));
    out << row("Live View Temperature, Average:", temperature(average_));
    out << row("Live View Temperature, Range Usage:", computed_ ? net(rangeUsage_, 2) + QLatin1Char('%') : QString());
    out << row("Live View Temperature, Drift:", computed_ ? net(drift_ * double(scale_), 5) + QLatin1Char(' ') + unit : QString());
    out << row("Live View Temperature, Drift Error", computed_ ? net(driftError_, 5) + QLatin1Char('%') : QString());
    out << row("Live View Temperature, Max Peak:", temperature(maxPeak_));
    out << row("Live View Temperature, Min Peak:", temperature(minPeak_));
    return out;
}

}  // namespace ircam::app

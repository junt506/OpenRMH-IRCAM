// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "histogram_model.h"

#include <algorithm>
#include <cmath>

#include <QPainter>

#include <RMH_ThermalCameraSupport_Core.h>

#include "ircam/line_analysis.h"
#include "live_session.h"
#include "measurement_model.h"

namespace ircam::app {
namespace {

constexpr int kRoiTag0 = 10;  // _MaxNumberOfMovableRectangles - _NumberOfNonMainLiveViewROIs
bool validTag(int t) { return (t >= 0 && t <= 6) || (t >= kRoiTag0 && t < kRoiTag0 + 10); }

}  // namespace

HistogramModel::HistogramModel(LiveSession* session, MeasurementModel* measurements, QObject* parent)
    : QObject(parent), session_(session), measurements_(measurements) {
    connect(session_, &LiveSession::frameProcessed, this, &HistogramModel::frame);
    // While stopped, the original still re-bins the frozen frame every loop: a unit change, an element moved or
    // removed, another source or bin count shows at once.
    connect(session_, &LiveSession::stateChanged, this, &HistogramModel::refresh);
    if (measurements_) connect(measurements_, &MeasurementModel::changed, this, &HistogramModel::refresh);
}

void HistogramModel::refresh() {
    if (session_->running()) return;  // the next processed frame does it
    compute();
}

QVariantList HistogramModel::sources() {  // histogramSourceToolStripMenuItem's order
    QVariantList out;
    for (int i = 0; i < 5; i++) out << QVariantMap{{QStringLiteral("tag"), i}, {QStringLiteral("name"), QStringLiteral("Line %1 Spectrum").arg(i + 1)}};
    for (int i = 0; i < 10; i++)
        out << QVariantMap{{QStringLiteral("tag"), kRoiTag0 + i}, {QStringLiteral("name"), QStringLiteral("ROI %1 Area").arg(i + 1)}};
    out << QVariantMap{{QStringLiteral("tag"), 6}, {QStringLiteral("name"), QStringLiteral("Zoom Window")}};
    out << QVariantMap{{QStringLiteral("tag"), 5}, {QStringLiteral("name"), QStringLiteral("Live View Spectrum")}};
    return out;
}

void HistogramModel::setEnabled(bool on) {
    enabled_ = on;
    if (!on) {
        counts_.clear();
        highest_ = 0;
    }
    emit changed();
    compute();
    emit updated();
}

void HistogramModel::setSource(int tag) {
    if (!validTag(tag)) return;
    source_ = tag;
    emit changed();
    compute();
}

void HistogramModel::setBins(int bins) {
    if (!binChoices().contains(bins)) return;
    bins_ = bins;
    emit changed();
    compute();
}

void HistogramModel::setRanged(bool on) {
    ranged_ = on;
    emit changed();
    emit updated();
}

void HistogramModel::setDual(bool on) {
    dual_ = on;
    emit changed();
    emit updated();
}

std::vector<unsigned short> HistogramModel::areaPixels(QRectF rect) const {
    const LiveFrame* f = session_->lastFrame();
    LivePipeline* pipe = session_->pipeline();
    std::vector<unsigned short> out;
    if (!f || !pipe || rect.isEmpty()) return out;
    // As roiStatistics: the rectangle rounded as drawn and clipped to the frame.
    const double rx = std::round(rect.x()), ry = std::round(rect.y());
    const double left = std::max(0.0, rx), top = std::max(0.0, ry);
    const double right = std::min(double(f->width), rx + std::round(rect.width()));
    const double bottom = std::min(double(f->height), ry + std::round(rect.height()));
    if (!(right > left) || !(bottom > top)) return out;
    const auto aw = unsigned(right - left), ah = unsigned(bottom - top);
    out.resize(std::size_t(aw) * ah);
    RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea(pipe->camera(), const_cast<unsigned short*>(f->thermal.data()), f->width,
                                                           unsigned(left), unsigned(top), aw, ah, true, out.data(),
                                                           pipe->camera()->ThermalCameraSupportPool);
    return out;
}

// The "Histogram" step: the source binned over the colour bar's range per mode.
void HistogramModel::frame() { compute(); }

void HistogramModel::compute() {
    if (!enabled_) return;
    const LiveFrame* f = session_->lastFrame();
    LivePipeline* pipe = session_->pipeline();
    if (!f || !pipe) return;
    auto* cam = pipe->camera();
    const LiveViewSettings& s = session_->settings();
    const float scale = s.unitScale, offset = s.unitOffset;
    const auto& r = s.range;
    const int mode = (r.manual && !r.manualHigh && !r.manualLow) ? 1 : (!r.manual && r.manualHigh && !r.manualLow) ? 2
                   : (!r.manual && !r.manualHigh && r.manualLow) ? 3 : 0;
    const ColorBarModel& bar = pipe->colorBar();  // ManualTempRangeSetValues (RMH_OpenGL_ReadColorBarRangeMaxMinValues)
    float maxT = 0, minT = 0;
    if (mode == 1) { maxT = bar.maxRange(); minT = bar.minRange(); }
    if (mode == 2) { maxT = bar.maxRange(); minT = float(f->minimum); }
    if (mode == 3) { maxT = float(f->maximum); minT = bar.minRange(); }
    const auto rawTemp = [&](unsigned short raw) {
        return float(RMH_IRThermalCamera_ReadPixelTemperature(cam, raw, cam->ThermalCameraSupportPool) * scale + offset);
    };
    unsigned short* raw = const_cast<unsigned short*>(f->thermal.data());
    const unsigned pixels = f->width * f->height;
    const unsigned binCount = unsigned(bins_);
    Histogram h;
    std::vector<unsigned short> area;
    bool counted = true;
    if (source_ == 5 || source_ == 6 || source_ >= kRoiTag0) {
        const unsigned short* data = raw;
        unsigned count = pixels;
        if (source_ != 5) {
            QRectF rect;
            if (source_ == 6) {
                if (session_->splitView()) rect = session_->zoomBox();  // ZoomROIxAreaRawPixelValues (split view only)
            } else if (measurements_) {
                const QVariantMap roi = measurements_->roi(source_ - kRoiTag0);
                if (roi.value(QStringLiteral("active")).toBool()) rect = roi.value(QStringLiteral("rect")).toRectF();
            }
            area = areaPixels(rect);
            data = area.data();
            count = unsigned(area.size());
            counted = count > 0;
        }
        if (counted)
            h = mode == 0 ? histogramRaw(data, count, cam->Tmax_Tmp_Raw, cam->Tmin_Tmp_Raw, binCount)
                          : histogramTemperature(cam, data, count, maxT, minT, scale, offset, cam->ThermalCameraSupportPool, binCount);
    } else {  // a line
        const QVariantMap line = measurements_ ? measurements_->line(source_) : QVariantMap();
        counted = line.value(QStringLiteral("active")).toBool();
        if (counted) {
            const QPointF p0 = line.value(QStringLiteral("p0")).toPointF(), p1 = line.value(QStringLiteral("p1")).toPointF();
            const LineSpecs spec = linePixelCoordinates(float(p0.x()), float(p0.y()), float(p1.x()), float(p1.y()));
            if (mode == 0) { maxT = rawTemp(cam->Tmax_Tmp_Raw); minT = rawTemp(cam->Tmin_Tmp_Raw); }
            h = histogramLine(cam, raw, spec, maxT, minT, scale, offset, binCount);
        }
    }
    if (counted) {
        counts_ = std::move(h.bins);
        highest_ = h.highest;
    } else {
        counts_.assign(binCount, 0u);
        highest_ = 0;
    }
    emit updated();
}

const PaletteTable* HistogramModel::table() const {
    const LiveFrame* f = session_->lastFrame();
    const LiveViewSettings& s = session_->settings();
    if (ranged_ && f) {
        const PaletteTable* t = dual_ ? f->dualPalette : f->livePalette;  // FormattedDualLiveViewPalette / FormattedLiveViewPalette
        if (t) return t;
    }
    const int index = dual_ ? s.dualPalette : s.livePalette;  // DualColorPalettePtr / ColorPalettePtr
    if (index != fullIndex_) {
        full_ = paletteTable(index);
        fullIndex_ = index;
    }
    return full_.get();
}

void HistogramModel::paint(QPainter& p, QSizeF size) const {
    const double w = size.width(), h = size.height();
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(QRectF(0, 0, w, h), QColor(35, 35, 35));
    const double x0 = w - kRightOffset, y0 = kMargin, y1 = h - kMargin;
    p.setPen(QPen(Qt::black, 1));
    p.drawLine(QPointF(x0, y0), QPointF(x0, y1));
    const PaletteTable* pal = table();
    const unsigned n = unsigned(counts_.size());
    if (n > 0 && highest_ > 0 && pal && y1 > y0) {  // a panel shorter than its two margins draws no bars
        const LiveViewSettings& s = session_->settings();
        const bool invert = dual_ ? s.invertDual : s.invertLive;  // RMH_ColorPalette_UpdateHistogramColorPaletteInvertionState
        const double binHeight = (y1 - y0) / n;
        const float fit = float(x0) / float(highest_);  // HistBinDataFitScaleFactor
        const float step = 16384.0f / float(n);
        const auto to8 = [](unsigned v) { return int((v * 255 + 32767) / 65535); };
        for (unsigned i = 0; i < n; i++) {
            float length = float(counts_[n - 1 - i]) * fit;
            if (length <= 1) length = 1;
            const unsigned idx = unsigned(step * (float(i) + 1.0f) - 1.0f);
            const unsigned at = invert ? idx : 16383 - idx;
            p.fillRect(QRectF(x0 - length, y0 + binHeight * i, length, binHeight),
                       QColor(to8(pal->rgb[0][at]), to8(pal->rgb[1][at]), to8(pal->rgb[2][at])));
        }
    }
    p.restore();
}

}  // namespace ircam::app

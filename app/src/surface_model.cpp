// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "surface_model.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "ircam/live_pipeline.h"
#include "live_session.h"

namespace ircam::app {

namespace {
constexpr float kSteadyKeep = 0.75f;  // Steady Surface: each frame moves the heights a quarter of the way (about 0.15 s at 25 fps)
}

SurfaceModel::SurfaceModel(LiveSession* session, QObject* parent) : QObject(parent), session_(session) {
    connect(session_, &LiveSession::frameProcessed, this, &SurfaceModel::frame);
    connect(session_, &LiveSession::pipelineChanged, this, [this] { steadyState_.reset(); });  // another camera
    connect(session_, &LiveSession::jumped, this, [this] {  // a seek: the average starts over, from the frame shown
        steadyState_.reset();
        frame();
    });
    lastUnit_ = session_->unit();
    connect(session_, &LiveSession::stateChanged, this, [this] {
        if (session_->unit() == lastUnit_) return;
        lastUnit_ = session_->unit();
        if (hold_) setHoldRange(false);  // the held numbers were in the old unit (it reads the frame again)
        else frame();                    // the shown frame's temperatures in the new unit, paused too
    });
}

void SurfaceModel::setActive(bool on) {
    if (on == active_) return;
    active_ = on;
    steadyState_.reset();  // what it averaged before is old
    emit changed();
    if (on) frame();
}

void SurfaceModel::setPolygonMode(int mode) {
    if (mode < 0 || mode > 2) return;
    mode_ = mode;
    emit changed();
    emit updated();
}

void SurfaceModel::setPointSize(int size) {
    if (size < 1 || size > 5) return;
    pointSize_ = size;
    emit changed();
    emit updated();
}

void SurfaceModel::setLineSize(int size) {
    if (size < 1 || size > 5) return;
    lineSize_ = size;
    emit changed();
    emit updated();
}

void SurfaceModel::setZScaleIndex(int index) {
    if (index < 0 || index >= surfaceZScaleCount()) return;
    zIndex_ = index;
    emit changed();
    emit updated();
}

void SurfaceModel::setSmooth(bool on) {
    if (on == smooth_) return;
    smooth_ = on;
    emit changed();
    emit updated();
}

void SurfaceModel::setHoldRange(bool on) {
    if (on == hold_) return;
    if (on) {
        low_ = frameLow_;
        high_ = std::max(frameHigh_, frameLow_ + 0.1);
    }
    hold_ = on;
    steadyState_.reset();  // other height values: the average starts over
    emit changed();
    emit heldRangeChanged();
    emit rangeChanged();
    frame();
}

void SurfaceModel::setHeightRange(double low, double high) {
    if (!std::isfinite(low) || !std::isfinite(high)) return;
    low_ = std::min(low, high);
    high_ = std::max({low, high, low_ + 0.1});
    const bool was = hold_;
    hold_ = true;
    steadyState_.reset();
    if (!was) emit changed();
    emit heldRangeChanged();
    emit rangeChanged();
    frame();
}

QString SurfaceModel::unit() const { return session_->unit(); }

QByteArray SurfaceModel::stl() const {
    constexpr float kPixelMm = 0.5f, kBaseMm = 2.0f;
    const unsigned w = data_.width, h = data_.height;
    if (w < 2 || h < 2 || data_.raw.size() < std::size_t(w) * h) return {};
    const float panelMm = float(h) * kPixelMm;  // the mesh's panel height, in millimetres
    std::vector<float> heights(std::size_t(w) * h);
    // Each pixel's drawn height (the classic quad's corner or the smoothed value), from the raw values alone.
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++)
            heights[std::size_t(y) * w + x] =
                -surfacePixelHeight(data_.raw.data(), w, h, x, y, data_.rawMax, data_.rawMin, panelMm, maxZHeight(), smooth_);
    const std::string out = surfaceStl(heights, w, h, kPixelMm, kBaseMm);
    return QByteArray(out.data(), qsizetype(out.size()));
}

void SurfaceModel::setSteady(bool on) {
    if (on == steady_) return;
    steady_ = on;
    steadyState_.reset();
    emit changed();
    frame();
}

void SurfaceModel::setShowMarkers(bool on) {
    if (on == markers_) return;
    markers_ = on;
    emit changed();
}

QPointF SurfaceModel::screenPoint(int x, int y, double itemWidth, double itemHeight) const {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    if (x < 0 || y < 0 || data_.raw.empty()) return QPointF(nan, nan);
    const auto mvp = surfaceMvp(float(itemWidth), float(itemHeight), view_);
    const auto p = surfacePixelOnScreen(mvp, float(itemWidth), float(itemHeight), data_.raw.data(), data_.width, data_.height, unsigned(x),
                                        unsigned(y), data_.rawMax, data_.rawMin, maxZHeight(), smooth_);
    return p ? QPointF((*p)[0], (*p)[1]) : QPointF(nan, nan);
}

double SurfaceModel::temperatureAt(int x, int y) const {
    if (x < 0 || y < 0 || std::uint32_t(x) >= data_.width || std::uint32_t(y) >= data_.height || data_.temps.empty())
        return std::numeric_limits<double>::quiet_NaN();
    return data_.temps[std::size_t(y) * data_.width + std::size_t(x)];
}

QString SurfaceModel::readout(int x, int y) const {
    const double t = temperatureAt(x, y);
    if (std::isnan(t)) return {};
    return QStringLiteral("%1 %2  at  %3, %4").arg(t, 0, 'f', 2).arg(unit()).arg(x).arg(y);
}

QStringList SurfaceModel::zScaleLabels() const {
    QStringList out;
    for (int i = 0; i < surfaceZScaleCount(); i++) out << QString::fromStdString(surfaceZScaleLabel(i));
    return out;
}

void SurfaceModel::setPanelSize(double width, double height) {
    if (width > 0) panelW_ = width;
    if (height > 0) panelH_ = height;
}

float SurfaceModel::mapX(double x) const {
    const double w = data_.width ? data_.width : 256.0;  // ImageDataPixelWidth
    return float(std::round(std::clamp(x * w / panelW_, 0.0, w)));
}

float SurfaceModel::mapY(double y) const {
    const double h = data_.height ? data_.height : 192.0;
    return float(std::round(std::clamp(y * h / panelH_, 0.0, h)));
}

void SurfaceModel::press(int button, double x, double y) {
    button_ = button;
    const float mx = mapX(x), my = mapY(y);
    if (button == Qt::RightButton) grabX_ = mx - view_.yxAngle;  // SurfacePlotYXTranstaledPosClickOffset
    if (button == Qt::MiddleButton) {
        grabX_ = mx - view_.x;
        grabY_ = my - view_.y;
    }
    if (button == Qt::LeftButton) {
        grabX_ = mx - view_.xAngle;
        grabY_ = my - view_.yAngle;
    }
}

void SurfaceModel::move(double x, double y) {
    if (button_ == 0) return;  // OverlayPanelIsClick
    const float mx = mapX(x), my = mapY(y);
    if (button_ == Qt::RightButton) view_.yxAngle = mx - grabX_;
    if (button_ == Qt::MiddleButton) {
        view_.x = mx - grabX_;
        view_.y = my - grabY_;
    }
    if (button_ == Qt::LeftButton) {
        view_.xAngle = mx - grabX_;
        view_.yAngle = my - grabY_;
    }
    emit updated();
}

void SurfaceModel::release() { button_ = 0; }

// TexturePanel_MouseWheel: 25 nearer or further per notch (120); parts of a notch add up first, as a touchpad sends
// many small steps where a WinForms wheel sent one.
void SurfaceModel::wheel(int delta) {
    if (delta == 0) return;
    if (wheelRest_ != 0 && (delta < 0) != (wheelRest_ < 0)) wheelRest_ = 0;
    wheelRest_ += delta;
    bool moved = false;
    while (std::abs(wheelRest_) >= 120) {
        view_.z += wheelRest_ < 0 ? -25.0f : 25.0f;
        wheelRest_ += wheelRest_ < 0 ? 120 : -120;
        moved = true;
    }
    if (moved) emit updated();
}

void SurfaceModel::reset() {
    view_ = SurfaceViewState{};
    emit updated();
}

// RMH_ThermalViewer_UpdateSurfacePlotMenuScreen's data: the processed image and the raw frame.
void SurfaceModel::frame() {
    if (!active_) return;
    const LiveFrame* f = session_->lastFrame();
    LivePipeline* pipe = session_->pipeline();
    if (!f || !pipe) return;
    const QRectF box = session_->dualBox();
    data_.rgb = pipe->mapCpu(unsigned(std::lround(box.x())), unsigned(std::lround(box.y())), unsigned(std::lround(box.width())),
                             unsigned(std::lround(box.height())));
    const std::size_t n = std::size_t(f->width) * f->height;
    data_.width = f->width;
    data_.height = f->height;
    data_.temps.resize(n);
    for (std::uint32_t y = 0; y < f->height; y++)
        for (std::uint32_t x = 0; x < f->width; x++) data_.temps[std::size_t(y) * f->width + x] = float(pipe->temperatureAt(x, y));
    frameLow_ = f->minimum;
    frameHigh_ = f->maximum;
    data_.maxX = f->maxX;
    data_.maxY = f->maxY;
    data_.minX = f->minX;
    data_.minY = f->minY;
    if (hold_) {
        // Heights follow the temperature between the held low and high, clamped (the mesh's 0..65535).
        data_.raw.resize(n);
        const double span = high_ - low_;
        for (std::size_t i = 0; i < n; i++) {
            const double v = (double(data_.temps[i]) - low_) / span;
            data_.raw[i] = std::uint16_t(std::lround(std::clamp(std::isnan(v) ? 0.0 : v, 0.0, 1.0) * 65535.0));
        }
        data_.rawMin = 0.0f;
        data_.rawMax = 65535.0f;
    } else {
        data_.raw.assign(f->thermal.begin(), f->thermal.begin() + std::ptrdiff_t(n));
        data_.rawMax = float(pipe->camera()->Tmax_Tmp_Raw);
        data_.rawMin = float(pipe->camera()->Tmin_Tmp_Raw);
    }
    if (steady_) {
        // The heights and their range averaged over consecutive frames (this frame's identity: the camera and its count).
        steadyLow_ = frameLow_;
        steadyHigh_ = frameHigh_;
        const std::uint64_t id = (session_->generation() << 40) + std::uint64_t(session_->framesProcessed());
        steadyState_.apply(data_.raw, data_.rawMin, data_.rawMax, steadyLow_, steadyHigh_, id, kSteadyKeep);
    }
    data_.serial++;
    emit rangeChanged();
    emit updated();
}

}  // namespace ircam::app

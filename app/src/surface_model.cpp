// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "surface_model.h"

#include <algorithm>
#include <cmath>

#include "ircam/live_pipeline.h"
#include "live_session.h"

namespace ircam::app {

SurfaceModel::SurfaceModel(LiveSession* session, QObject* parent) : QObject(parent), session_(session) {
    connect(session_, &LiveSession::frameProcessed, this, &SurfaceModel::frame);
}

void SurfaceModel::setActive(bool on) {
    if (on == active_) return;
    active_ = on;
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
    data_.raw.assign(f->thermal.begin(), f->thermal.begin() + std::ptrdiff_t(f->width) * f->height);
    data_.width = f->width;
    data_.height = f->height;
    data_.rawMax = float(pipe->camera()->Tmax_Tmp_Raw);
    data_.rawMin = float(pipe->camera()->Tmin_Tmp_Raw);
    data_.serial++;
    emit updated();
}

}  // namespace ircam::app

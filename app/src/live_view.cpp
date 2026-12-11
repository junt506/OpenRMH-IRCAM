// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "live_view.h"

#include <cmath>

#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QPainter>

#include "ircam/live_camera.h"
#include "ircam/text_format.h"

namespace ircam::app {

LiveView::LiveView(QWidget* parent) : QOpenGLWidget(parent) {
    timer_.setInterval(5);  // well under the camera's 40 ms; each tick takes at most the newest frame
    connect(&timer_, &QTimer::timeout, this, [this] {
        if (processPendingFrame()) update();
    });
}

LiveView::~LiveView() {
    closeCamera();
    makeCurrent();
    renderer_.release();
    doneCurrent();
}

QString LiveView::temperatureLabel(const char* name, double value, const QString& unit) {
    return QString::fromLatin1(name) + QStringLiteral(": ") + QString::fromStdString(formatDotNetFixed(value, 3)) + QStringLiteral(" ") + unit;
}

bool LiveView::openCamera(std::unique_ptr<cam::ICameraBackend> backend, const cam::DeviceInfo& device, QString* error, int cameraIndex) {
    closeCamera();
    std::string message;
    if (!backend || !backend->open(device, &message)) {
        if (error) *error = QString::fromStdString(message.empty() ? "could not open the camera" : message);
        return false;
    }
    const cam::FrameFormat f = backend->format();
    const int index = cameraIndex >= 0 ? cameraIndex : (device.models.empty() ? -1 : device.models.front());
    auto setup = setupLiveCamera(index, f.width, f.height, &message);
    if (!setup) {
        backend->close();
        if (error) *error = QString::fromStdString(message);
        return false;
    }
    camera_ = std::move(*setup);
    pipeline_ = std::make_unique<LivePipeline>(*camera_);
    emit pipelineChanged(pipeline_.get());
    backend_ = std::move(backend);
    lutPending_ = true;  // the legacy connect runs the calibrate sequence on the first frame
    haveFrame_ = false;
    processed_ = 0;
    if (!backend_->start([this](const cam::Frame& frame) {
            buffer_.back() = frame;
            buffer_.publish();
        },
                         &message)) {
        closeCamera();
        if (error) *error = QString::fromStdString(message);
        return false;
    }
    running_ = true;
    timer_.start();
    return true;
}

void LiveView::closeCamera() {
    timer_.stop();
    if (backend_) {
        backend_->stop();
        backend_->close();
    }
    backend_.reset();
    running_ = false;
}

void LiveView::setRunning(bool run) {
    running_ = run;
    singleTrigger_ = false;
}

void LiveView::triggerSingleFrame() {
    running_ = false;
    singleTrigger_ = true;
}

void LiveView::setFixedAspect(bool fixed) {
    fixedAspect_ = fixed;
    update();
}

QRect LiveView::imageRect(QSize fb) const {
    const LiveFrame* f = lastFrame();
    if (!fixedAspect_ || !f || f->width == 0 || f->height == 0) return {QPoint(0, 0), fb};
    // CurrentPanelWidth/HeightFixedAspect: pillarbox when the panel is wider than the image, else letterbox.
    const double w = f->width, h = f->height;
    const double fitWidth = w * fb.height() / h;
    if (fitWidth <= fb.width()) {
        const int iw = int(std::lround(fitWidth));
        return {(fb.width() - iw) / 2, 0, iw, fb.height()};
    }
    const int ih = int(std::lround(h * fb.width() / w));
    return {0, (fb.height() - ih) / 2, fb.width(), ih};
}

QPointF LiveView::imageToWidget(double x, double y) const {
    const LiveFrame* f = lastFrame();
    if (!f || f->width == 0 || f->height == 0) return {x, y};
    const QRectF r = imageRect(size());
    return {r.x() + x * r.width() / f->width, r.y() + y * r.height() / f->height};
}

QPointF LiveView::fixedUnit() const {
    const LiveFrame* f = lastFrame();
    if (!f || f->width == 0 || f->height == 0) return {1.0, 1.0};
    constexpr double kInitialWidth = 1033.0, kInitialHeight = 795.0, kResolutionScale = 4.0;  // RMHOpenGLWF(panel, 4)
    return {kInitialWidth * kResolutionScale / f->width, kInitialHeight * kResolutionScale / f->height};
}

void LiveView::drawTracking(QPainter& p, const LiveFrame& f) {
    if (!tracking_.maximum && !tracking_.minimum && !tracking_.centre) return;
    // RMH_OpenGL_Winforms sizes against a 384 x 288 reference frame (RefFrameWidth/HeightToCurrentRatio).
    const float w = static_cast<float>(f.width), h = static_cast<float>(f.height);
    const float rw = w / 384.0f, rh = h / 288.0f;
    const float crosshair = 2.0f * ((rw + rh) * 0.5f);
    const QPointF unit = fixedUnit();
    QFont font(QStringLiteral("Arial"));
    font.setPixelSize(12);
    font.setBold(true);
    p.setFont(font);

    auto background = [&](QPointF at, double dx, double dy, double bw, double bh) {
        if (!labelBackground) return;
        p.fillRect(QRectF(at.x() - dx * unit.x(), at.y() - dy * unit.y(), bw * unit.x(), bh * unit.y()), QColor(35, 35, 35, 180));
    };
    auto cross = [&](QPointF c, const QColor& colour) {
        p.setPen(QPen(colour, 2.0, Qt::SolidLine, Qt::FlatCap));
        const double hx = crosshair * 0.5 * unit.x(), hy = crosshair * 0.5 * unit.y();
        p.drawLine(QPointF(c.x(), c.y() - hy), QPointF(c.x(), c.y() + hy));
        p.drawLine(QPointF(c.x() - hx, c.y()), QPointF(c.x() + hx, c.y()));
    };
    // RMH_OpenGL_RenderCrossHairWithLabel at rotation 0: the label goes towards the image centre, by quadrant (the
    // checks run in order, so on a border the later quadrant wins).
    auto withLabel = [&](float x, float y, const QString& label, const QColor& colour) {
        float qx = 0.0f, qy = 0.0f;
        if (x >= w * 0.5f && y <= h * 0.5f) { qx = -10.0f * rw; qy = 3.0f * rh; }
        if (x <= w * 0.5f && y <= h * 0.5f) { qx = 2.0f * rw; qy = 3.0f * rh; }
        if (x <= w * 0.5f && y >= h * 0.5f) { qx = 2.0f * rw; qy = -2.0f * rh; }
        if (x >= w * 0.5f && y >= h * 0.5f) { qx = -10.0f * rw; qy = -2.0f * rh; }
        const QPointF c = imageToWidget(x, y);
        const QPointF at(c.x() + qx * unit.x(), c.y() + qy * unit.y());
        background(at, 0.2, 1.1, 8.5, 1.5);
        p.setPen(Qt::white);  // CommonLabelColor
        p.drawText(at, label);
        cross(c, colour);
    };
    if (tracking_.maximum) withLabel(f.maxX, f.maxY, temperatureLabel("Max", f.maximum, unit_), maxCrosshairColour);
    if (tracking_.minimum) withLabel(f.minX, f.minY, temperatureLabel("Min", f.minimum, unit_), minCrosshairColour);
    if (tracking_.centre) {
        // RMH_OpenGL_RenderCrossHairCenterLabel at the frame centre, label above-left.
        const QPointF c = imageToWidget(w * 0.5, h * 0.5);
        const QPointF at(c.x() + (-4.0f * rw) * unit.x(), c.y() + (2.8f * rh) * unit.y());
        background(at, 0.3, 1.1, 9.8, 1.5);
        p.setPen(Qt::white);
        p.drawText(at, temperatureLabel("Center", f.centre, unit_));
        cross(c, centreCrosshairColour);
    }
}

void LiveView::setUnit(const QString& unit, float scale, float offset) {
    unit_ = unit;
    settings_.unitScale = scale;
    settings_.unitOffset = offset;
}

void LiveView::setUpscale(render::Upscale upscale) {
    upscale_ = upscale;
    update();
}

bool LiveView::processPendingFrame() {
    if (!pipeline_ || !buffer_.update()) return false;
    if (!running_ && !singleTrigger_) return false;  // Stop: the newest frame is taken and dropped
    singleTrigger_ = false;
    const cam::Frame& frame = buffer_.front();
    if (lutPending_) {
        pipeline_->regenerateLookUpTable(frame.data);
        lutPending_ = false;
    }
    const LiveFrame& f = pipeline_->process(frame.data, settings_);
    haveFrame_ = true;
    uploadPending_ = true;
    processed_++;
    emit frameProcessed(f.maximum, f.minimum, f.centre);
    return true;
}

void LiveView::initializeGL() {
    std::string error;
    if (!renderer_.initialize(&error)) emit cameraError(QStringLiteral("OpenGL: ") + QString::fromStdString(error));
}

void LiveView::paintGL() {
    const LiveFrame* frame = lastFrame();
    QPainter p(this);
    // Raw GL inside native painting: QPainter saves its state first and restores it after (otherwise its glyph cache
    // and the renderer's textures and program trip over each other, and the labels come out garbled).
    p.beginNativePainting();
    auto* f = context()->functions();
    f->glClearColor(0.1f, 0.1f, 0.1f, 1.0f);  // RMH_OpenGL_Winforms: the area around a fixed-aspect image
    f->glClear(GL_COLOR_BUFFER_BIT);
    const bool draw = frame && renderer_.initialized();
    if (draw) {
        if (uploadPending_) {
            renderer_.uploadGray(frame->agc.data(), frame->width, frame->height);
            if (frame->livePalette) renderer_.setPaletteTable(frame->livePalette->rgb);
            if (frame->dualPalette) renderer_.setDualPalette(frame->dualPalette->rgb);
            uploadPending_ = false;
        }
        // Cover the whole framebuffer. Qt sizes it as QSize * devicePixelRatio (rounded: 512 * 1.15 -> 589) but sets
        // the paintGL viewport with truncation (588), so on fractionally scaled displays its viewport is one pixel short.
        const QSize fb = size() * devicePixelRatioF();
        const QRect r = imageRect(fb);
        renderer_.draw(r.x(), fb.height() - r.y() - r.height(), r.width(), r.height(), frame->invertLive, upscale_);
    }
    p.endNativePainting();
    if (draw) drawTracking(p, *frame);
}

}  // namespace ircam::app

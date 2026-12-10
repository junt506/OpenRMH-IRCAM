// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "live_view.h"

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

void LiveView::setRunning(bool run) { running_ = run; }

void LiveView::setUpscale(render::Upscale upscale) {
    upscale_ = upscale;
    update();
}

bool LiveView::processPendingFrame() {
    if (!pipeline_ || !buffer_.update()) return false;
    if (!running_) return false;  // Stop: the newest frame is taken and dropped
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
    auto* f = context()->functions();
    f->glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    f->glClear(GL_COLOR_BUFFER_BIT);
    const LiveFrame* frame = lastFrame();
    if (!frame || !renderer_.initialized()) return;
    if (uploadPending_) {
        renderer_.uploadGray(frame->agc.data(), frame->width, frame->height);
        if (frame->livePalette) renderer_.setPaletteTable(frame->livePalette->rgb);
        if (frame->dualPalette) renderer_.setDualPalette(frame->dualPalette->rgb);
        uploadPending_ = false;
    }
    // Cover the whole framebuffer. Qt sizes it as QSize * devicePixelRatio (rounded: 512 * 1.15 -> 589) but sets the
    // paintGL viewport with truncation (588), so on fractionally scaled displays its viewport is one pixel short.
    const QSize fb = size() * devicePixelRatioF();
    renderer_.draw(fb.width(), fb.height(), frame->invertLive, upscale_);

    QPainter p(this);
    p.setPen(Qt::white);
    const QString unit = QStringLiteral("°C");
    p.drawText(QPointF(8, 18), temperatureLabel("Max", frame->maximum, unit));
    p.drawText(QPointF(8, 36), temperatureLabel("Min", frame->minimum, unit));
    p.drawText(QPointF(8, 54), temperatureLabel("Center", frame->centre, unit));
}

}  // namespace ircam::app

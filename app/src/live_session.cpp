// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "live_session.h"

#include "ircam/live_camera.h"

namespace ircam::app {

LiveSession::LiveSession(QObject* parent) : QObject(parent) {
    timer_.setInterval(5);  // well under the camera's 40 ms; each tick takes at most the newest frame
    connect(&timer_, &QTimer::timeout, this, &LiveSession::tick);
}

LiveSession::~LiveSession() { close(); }

bool LiveSession::open(std::unique_ptr<cam::ICameraBackend> backend, const cam::DeviceInfo& device, QString* error, int cameraIndex) {
    close();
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
    device_ = device;
    lutPending_ = true;  // the legacy connect runs the calibrate sequence on the first frame
    haveFrame_ = false;
    processed_ = 0;
    arrived_ = 0;
    arrivedSeen_ = 0;
    lostReported_ = false;
    sinceArrival_.start();
    if (!backend_->start([this](const cam::Frame& frame) {
            buffer_.back() = frame;
            buffer_.publish();
            arrived_.fetch_add(1, std::memory_order_relaxed);
        },
                         &message)) {
        close();
        if (error) *error = QString::fromStdString(message);
        return false;
    }
    running_ = true;
    singleTrigger_ = false;
    timer_.start();
    emit stateChanged();
    return true;
}

void LiveSession::close() {
    timer_.stop();
    if (backend_) {
        backend_->stop();
        backend_->close();
    }
    backend_.reset();
    const bool wasRunning = running_;
    running_ = false;
    singleTrigger_ = false;
    if (wasRunning) emit stateChanged();
}

void LiveSession::setRunning(bool run) {
    running_ = run;
    singleTrigger_ = false;
    emit stateChanged();
}

void LiveSession::triggerSingleFrame() {
    running_ = false;
    singleTrigger_ = true;
    emit stateChanged();
}

void LiveSession::setUnit(const QString& unit, float scale, float offset) {
    unit_ = unit;
    settings_.unitScale = scale;
    settings_.unitOffset = offset;
    emit stateChanged();
}

void LiveSession::setUpscale(render::Upscale upscale) {
    upscale_ = upscale;
    emit stateChanged();
}

void LiveSession::setFixedAspect(bool fixed) {
    fixedAspect_ = fixed;
    emit stateChanged();
}

void LiveSession::tick() {
    // Lost-camera watchdog: the backend has stopped delivering (unplugged, or a replay ran out).
    const std::uint64_t arrived = arrived_.load(std::memory_order_relaxed);
    if (arrived != arrivedSeen_) {
        arrivedSeen_ = arrived;
        sinceArrival_.restart();
        lostReported_ = false;
    } else if (!lostReported_ && sinceArrival_.elapsed() > kLostAfterMs) {
        lostReported_ = true;
        emit cameraError(QStringLiteral("Connection To The Thermal Camera Was Lost!"));
    }
    if (processPendingFrame()) emit frameProcessed();
}

bool LiveSession::processPendingFrame() {
    if (!pipeline_ || !buffer_.update()) return false;
    if (!running_ && !singleTrigger_) return false;  // Stop: the newest frame is taken and dropped
    const bool single = singleTrigger_;
    singleTrigger_ = false;
    const cam::Frame& frame = buffer_.front();
    if (lutPending_) {
        pipeline_->regenerateLookUpTable(frame.data);
        lutPending_ = false;
    }
    pipeline_->process(frame.data, settings_);
    haveFrame_ = true;
    processed_++;
    if (single) emit stateChanged();
    return true;
}

}  // namespace ircam::app

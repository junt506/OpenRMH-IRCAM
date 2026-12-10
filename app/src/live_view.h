// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The live view (LiveViewStream's thermal image): frames from an ICameraBackend arrive on its capture thread and are
// handed over through a TripleBuffer; the GUI thread takes the newest, runs LivePipeline (the legacy per-frame
// sequence) and draws it with ThermalRenderer, with the max/min/centre labels on top.
#pragma once

#include <memory>

#include <QOpenGLWidget>
#include <QString>
#include <QTimer>

#include "ircam/camera/backend.h"
#include "ircam/camera/triple_buffer.h"
#include "ircam/live_pipeline.h"
#include "ircam/render/thermal_renderer.h"

namespace ircam::app {

class LiveView : public QOpenGLWidget {
    Q_OBJECT
public:
    explicit LiveView(QWidget* parent = nullptr);
    ~LiveView() override;

    // Opens and starts the device (Run). The camera table entry comes from the device; cameraIndex overrides it.
    bool openCamera(std::unique_ptr<cam::ICameraBackend> backend, const cam::DeviceInfo& device, QString* error = nullptr,
                    int cameraIndex = -1);
    void closeCamera();
    bool isOpen() const { return backend_ != nullptr; }

    bool running() const { return running_; }
    void setRunning(bool run);  // Run/Stop: when stopped, frames are dropped and the last one stays on screen

    LiveViewSettings& settings() { return settings_; }
    void setUpscale(render::Upscale upscale);

    // Takes the newest frame, if any, through the pipeline; true if a new frame was processed. Driven by a timer;
    // public so that tests can step it.
    bool processPendingFrame();
    const LiveFrame* lastFrame() const { return haveFrame_ ? &pipeline_->frame() : nullptr; }
    LivePipeline* pipeline() { return pipeline_.get(); }
    std::uint64_t framesProcessed() const { return processed_; }

    // "Max: 30.123 °C" as the legacy labels (TemperaturePrecision "F3").
    static QString temperatureLabel(const char* name, double value, const QString& unit);

signals:
    void frameProcessed(double maximum, double minimum, double centre);
    void cameraError(const QString& message);
    void pipelineChanged(ircam::LivePipeline* pipeline);  // a camera was opened: the colour bar drives its model

protected:
    void initializeGL() override;
    void paintGL() override;

private:
    std::unique_ptr<cam::ICameraBackend> backend_;
    std::unique_ptr<ThermalCameraDevice::IRCameraDeviceFormat> camera_;
    std::unique_ptr<LivePipeline> pipeline_;
    cam::TripleBuffer<cam::Frame> buffer_;
    render::ThermalRenderer renderer_;
    render::Upscale upscale_ = render::Upscale::Nearest;
    LiveViewSettings settings_;
    QTimer timer_;
    bool running_ = false, haveFrame_ = false, uploadPending_ = false, lutPending_ = false;
    std::uint64_t processed_ = 0;
};

}  // namespace ircam::app

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The live view (LiveViewStream's thermal image): frames from an ICameraBackend arrive on its capture thread and are
// handed over through a TripleBuffer; the GUI thread takes the newest, runs LivePipeline (the legacy per-frame
// sequence) and draws it with ThermalRenderer, with the max/min/centre labels on top.
#pragma once

#include <memory>

#include <QOpenGLWidget>
#include <QColor>
#include <QPointF>
#include <QRect>
#include <QString>

#include "ircam/camera/backend.h"
#include "ircam/live_pipeline.h"
#include "ircam/render/thermal_renderer.h"
#include "live_session.h"

class QPainter;

namespace ircam::app {

// FixedLiveViewAspectRatio: the image's rectangle in an area, centred with its aspect kept (pillarbox or letterbox,
// as CurrentPanelWidth/HeightFixedAspect), or the whole area when not fixed.
// coveredRight: the right part of the area something stands over (the colour bar); the image keeps clear of it as far as
// its side margins allow (it moves left, it never shrinks).
QRect fitImage(QSize area, QSize image, bool fixedAspect, int coveredRight = 0);

class LiveView : public QOpenGLWidget {
    Q_OBJECT
public:
    explicit LiveView(QWidget* parent = nullptr);
    ~LiveView() override;

    // The camera session this view shows (LiveSession owns the backend, pipeline, run state, unit and tracking).
    LiveSession* session() { return &session_; }

    // Forwarders kept for the Widgets UI and its tests.
    bool openCamera(std::unique_ptr<cam::ICameraBackend> backend, const cam::DeviceInfo& device, QString* error = nullptr,
                    int cameraIndex = -1) { return session_.open(std::move(backend), device, error, cameraIndex); }
    void closeCamera() { session_.close(); }
    bool isOpen() const { return session_.isOpen(); }
    bool running() const { return session_.running(); }
    void setRunning(bool run) { session_.setRunning(run); }
    void triggerSingleFrame() { session_.triggerSingleFrame(); }
    bool singleFramePending() const { return session_.singleFramePending(); }

    // FixedLiveViewAspectRatio (default on): the image keeps its aspect ratio, centred, as RMH_OpenGL_Winforms.
    bool fixedAspect() const { return session_.fixedAspect(); }
    void setFixedAspect(bool fixed) { session_.setFixedAspect(fixed); }
    // The image's rectangle in a framebuffer of the given size (top-left origin).
    QRect imageRect(QSize framebuffer) const;

    // Max/Min/Center temperature tracking (buttons 1, 2, 3): a crosshair with its label on the image, drawn as
    // RMH_OpenGL_RenderCrossHairWithLabel / ...CenterLabel. The flags live in the session.
    using Tracking = LiveSession::Tracking;
    Tracking& tracking() { return session_.tracking(); }
    bool labelBackground = true;                                  // EnableLabelBackgroundFlag
    QColor maxCrosshairColour{255, 0, 0}, minCrosshairColour{0, 127, 255}, centreCrosshairColour{255, 255, 255};

    // The overlay geometry of RMH_OpenGL_Winforms. Image pixel (x, y) on the widget, inside imageRect; and the size in
    // widget pixels of one image unit added *after* that scaling (label offsets, crosshair size): the GL window was
    // created at 4x the LiveViewStreamPanel's designer size (1033 x 795) and spans the frame, so those stay fixed.
    QPointF imageToWidget(double x, double y) const;
    QPointF fixedUnit() const;

    // Temperature unit (TemperatureUnitScaleFactor / OffsetFactor, DefaultTempUnitString).
    void setUnit(const QString& unit, float scale, float offset) { session_.setUnit(unit, scale, offset); }
    const QString& unit() const { return session_.unit(); }

    LiveViewSettings& settings() { return session_.settings(); }
    void setUpscale(render::Upscale upscale) { session_.setUpscale(upscale); }
    render::Upscale upscale() const { return session_.upscale(); }

    // Takes the newest frame, if any, through the pipeline; true if a new frame was processed. Driven by a timer;
    // public so that tests can step it.
    bool processPendingFrame();
    const LiveFrame* lastFrame() const { return session_.lastFrame(); }
    LivePipeline* pipeline() { return session_.pipeline(); }
    std::uint64_t framesProcessed() const { return session_.framesProcessed(); }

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
    void drawTracking(QPainter& p, const LiveFrame& f);

    void onFrame();

    LiveSession session_;
    render::ThermalRenderer renderer_;
    bool uploadPending_ = false;
};

}  // namespace ircam::app

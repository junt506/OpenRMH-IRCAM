// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The live camera session, without any drawing: an ICameraBackend delivers frames on its capture thread into a
// TripleBuffer; on the GUI thread the newest is taken through LivePipeline (the legacy per-frame sequence). Run/Stop
// and the single trigger (LiveViewRunStopFlag, LiveViewSingleFrameTriggerFlag), the temperature unit and the
// Max/Min/Center tracking flags live here, so the Widgets live view and the Qt Quick viewfinder share one behaviour.
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>

#include <QElapsedTimer>
#include <QObject>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTimer>

#include "ircam/camera/backend.h"
#include "ircam/camera/triple_buffer.h"
#include "ircam/live_pipeline.h"
#include "ircam/render/thermal_renderer.h"

namespace ircam::app {

// The Thermal Camera Configuration (CameraConfigNumericUpDowns, IRCamera's settings): temperatures in °C.
// Defaults: _IRThermalCameraDefault_* (RMH_SupportedIRCameras_Resources.h).
struct CameraConfig {
    float correction = 0.0f;
    float ambientC = 25.1f;
    float reflectedC = 25.1f;
    float humidity = 0.45f;
    float emissivity = 0.98f;
    float distance = 1.0f;
};

class LiveSession : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString statusText READ statusText NOTIFY statsChanged)
    Q_PROPERTY(bool open READ isOpen NOTIFY stateChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(bool ultraResolution READ ultraResolution WRITE setUltraResolution NOTIFY stateChanged)
    Q_PROPERTY(QString unit READ unit NOTIFY stateChanged)
    Q_PROPERTY(int livePalette READ livePalette WRITE setLivePalette NOTIFY stateChanged)
    Q_PROPERTY(int dualPalette READ dualPalette WRITE setDualPalette NOTIFY stateChanged)
    Q_PROPERTY(int backgroundPalette READ backgroundPalette WRITE setBackgroundPalette NOTIFY stateChanged)
    Q_PROPERTY(QStringList paletteNames READ paletteNames CONSTANT)
    // Clear view (design 2026-12-12 Part C), on by default; noiseReduction is its earlier name.
    Q_PROPERTY(bool clearView READ clearView WRITE setClearView NOTIFY stateChanged)
    Q_PROPERTY(bool noiseReduction READ noiseReduction WRITE setNoiseReduction NOTIFY stateChanged)
    // While held (B): the original processing, Clear view skipped; the setting itself stays.
    Q_PROPERTY(bool compareOriginal READ compareOriginal WRITE setCompareOriginal NOTIFY stateChanged)
    // ADR-045: emissivity and the rest applied in the radiance domain (on, the viewer's default) or with the original's
    // formula (off). Process-wide (ircam::setTemperatureModel; the library starts with Original, the viewfinder's
    // SessionStore::load selects the physical model unless a saved choice says otherwise); a stopped frame is read
    // again at once.
    Q_PROPERTY(bool radiometricModel READ radiometricModel WRITE setRadiometricModel NOTIFY stateChanged)
    // "Invert Color Palette": the live, dual and colour-bar background palettes.
    Q_PROPERTY(bool invertLive READ invertLive WRITE setInvertLive NOTIFY stateChanged)
    Q_PROPERTY(bool invertDual READ invertDual WRITE setInvertDual NOTIFY stateChanged)
    Q_PROPERTY(bool invertBackground READ invertBackground WRITE setInvertBackground NOTIFY stateChanged)
    Q_PROPERTY(bool dualPaletteEnabled READ dualPaletteEnabled WRITE setDualPaletteEnabled NOTIFY stateChanged)
    Q_PROPERTY(QRectF dualBox READ dualBox WRITE setDualBox NOTIFY stateChanged)
    // The view (none of it persisted, as the original): LiveViewRotationDegrees 0/90/180/270 (90 = the image's top
    // edge on the left), mouse-wheel rotation (off by default), the split view and its aspect-locked zoom box.
    Q_PROPERTY(int rotation READ rotation NOTIFY stateChanged)
    Q_PROPERTY(bool wheelRotation READ wheelRotation WRITE setWheelRotation NOTIFY stateChanged)
    Q_PROPERTY(bool splitView READ splitView WRITE setSplitView NOTIFY stateChanged)
    Q_PROPERTY(QRectF zoomBox READ zoomBox NOTIFY stateChanged)
    // "Fit"/"Linked": the zoom box fitted around the dual-palette box, following it while linked.
    Q_PROPERTY(bool zoomLinked READ zoomLinked WRITE setZoomLinked NOTIFY stateChanged)
    Q_PROPERTY(int smoothUpscaleMode READ smoothUpscaleMode WRITE setSmoothUpscaleMode NOTIFY stateChanged)
public:
    explicit LiveSession(QObject* parent = nullptr);
    ~LiveSession() override;

    // Opens and starts the device (Run). The camera table entry comes from the device; cameraIndex overrides it.
    bool open(std::unique_ptr<cam::ICameraBackend> backend, const cam::DeviceInfo& device, QString* error = nullptr,
              int cameraIndex = -1);
    void close();
    bool isOpen() const { return backend_ != nullptr; }
    const cam::DeviceInfo& device() const { return device_; }

    bool running() const { return running_; }
    void setRunning(bool run);  // Run/Stop: when stopped, frames are dropped and the last one stays
    void triggerSingleFrame();  // RMH_ThermalViewer_TriggerLiveViewSingleFrameCapture: stop after the next frame
    bool singleFramePending() const { return singleTrigger_; }

    // The camera's configuration (defaults without a camera), and SET (RMH_ThermalViewer_SetCameraConfigParameters):
    // the settings, then the thermographic look-up table regenerated with the next frame. False without a camera.
    CameraConfig cameraConfig() const;
    bool applyCameraConfig(const CameraConfig& config);

    LiveViewSettings& settings() { return settings_; }
    const LiveViewSettings& settings() const { return settings_; }

    // Display preferences both UIs follow: EnhancedResEnableFlag (GL_LINEAR, on by default) and
    // FixedLiveViewAspectRatio (on by default).
    render::Upscale upscale() const { return upscale_; }
    void setUpscale(render::Upscale upscale);
    bool fixedAspect() const { return fixedAspect_; }
    // UltraResolutionEnableFlag (on by default): the view shows the 2x interpolated image, recordings are 2x.
    bool ultraResolution() const { return ultra_; }
    void setUltraResolution(bool on);
    // The last frame's Ultra Resolution image (2x, ultraResolutionGray), made once per frame and shared by every view
    // that shows it (the live view, the zoom window, the tracking tiles). Empty without a frame. Called from the scene
    // graph's synchronisation, the GUI thread waiting (the lock keeps two windows' render threads apart: each
    // synchronises its own window). Made again for a new frame, a new camera or the frozen frame processed again.
    std::vector<std::uint16_t> ultraGray();
    std::uint64_t ultraImagesMade() const { return ultraMade_; }
    void setFixedAspect(bool fixed);
    // The method enhanced resolution uses (bilinear, as the original's GL_LINEAR, unless chosen otherwise).
    render::Upscale smoothUpscale() const { return smooth_; }
    void setSmoothUpscale(render::Upscale upscale);
    int smoothUpscaleMode() const { return static_cast<int>(smooth_); }
    void setSmoothUpscaleMode(int mode) { setSmoothUpscale(static_cast<render::Upscale>(mode)); }
    // The dual-palette box (DualColorPaletteEnableFlag, the original's rectangle id 1 "Palette"), in image pixels.
    // It starts where the original's rectangles start and keeps inside the frame at the original's minimum size.
    bool dualPaletteEnabled() const { return settings_.dualPaletteEnabled; }
    void setDualPaletteEnabled(bool on);
    QRectF dualBox() const { return dualBox_; }
    int rotation() const { return rotation_; }
    Q_INVOKABLE void rotateCw();   // RMH_OpenGL_RotateLiveViewCW: -90, 0 -> 270
    Q_INVOKABLE void rotateCcw();  // RMH_OpenGL_RotateLiveViewCCW: +90, 270 -> 0
    bool wheelRotation() const { return wheelRotation_; }
    void setWheelRotation(bool on);
    bool splitView() const { return splitView_; }
    void setSplitView(bool on);
    QRectF zoomBox() const { return zoomBox_; }
    // The zoom box keeps the frame's aspect: sized from the width, or from the height (an edge drag at the top or
    // bottom), at least the minimum, inside the frame; a moved left or top side keeps the opposite side in place.
    Q_INVOKABLE void setZoomBox(QRectF box, bool fromHeight = false, bool leftMoved = false, bool topMoved = false);
    void restoreBoxes(QRectF dualBox, QRectF zoomBox);
    Q_INVOKABLE void fitZoomToDualBox();  // fit and link
    bool zoomLinked() const { return zoomLinked_; }
    void setZoomLinked(bool on);  // on: fit now  // undo: both boxes back, clamped to the frame
    void setDualBox(QRectF box);

    // Clear view: display-only grain reduction of the drawn image (new; off by default). Never touches measurements.
    bool clearView() const { return settings_.clearView; }
    void setClearView(bool on);
    bool noiseReduction() const { return clearView(); }
    bool compareOriginal() const { return compare_; }
    void setCompareOriginal(bool on);
    bool radiometricModel() const;
    void setRadiometricModel(bool on);
    void readingsChanged() { reprocessStoppedFrame(); }  // the temperature of a raw value changed: a stopped frame again
    LiveViewSettings effectiveSettings() const;  // what the pipeline runs with (the original's while comparing)
    void setNoiseReduction(bool on);
    bool invertLive() const { return settings_.invertLive; }
    bool invertDual() const { return settings_.invertDual; }
    bool invertBackground() const { return settings_.invertBackground; }
    void setInvertLive(bool on);
    void setInvertDual(bool on);
    void setInvertBackground(bool on);

    // The live, dual and colour-bar background palettes (the three LiveViewTools boxes), and the 52 names in order.
    int livePalette() const { return settings_.livePalette; }
    int dualPalette() const { return settings_.dualPalette; }
    int backgroundPalette() const { return settings_.backgroundPalette; }
    void setLivePalette(int index);
    void setDualPalette(int index);
    void setBackgroundPalette(int index);
    static QStringList paletteNames();

    // Temperature unit (TemperatureUnitScaleFactor / OffsetFactor, DefaultTempUnitString).
    void setUnit(const QString& unit, float scale, float offset);
    const QString& unit() const { return unit_; }

    // Max/Min/Center temperature tracking (MaxTempTrackingEnableFlag, ...; buttons 1, 2, 3). Off by default.
    struct Tracking {
        bool maximum = false, minimum = false, centre = false;
    };
    Tracking& tracking() { return tracking_; }
    const Tracking& tracking() const { return tracking_; }

    // Takes the newest frame, if any, through the pipeline; true if a new frame was processed. Driven by a timer;
    // public so that tests can step it.
    bool processPendingFrame();
    const LiveFrame* lastFrame() const { return haveFrame_ ? &pipeline_->frame() : nullptr; }
    // The processed frames' size (the P2's 256 x 192 before the first). A frame of a new size re-clamps the dual box
    // and emits frameSizeChanged before frameProcessed; processPendingFrame calls this, tests may too.
    QSize frameSize() const { return frameSize_.isValid() ? frameSize_ : QSize(256, 192); }
    void noteFrameSize(QSize size);
    LivePipeline* pipeline() { return pipeline_.get(); }
    cam::ICameraBackend* backend() const { return backend_.get(); }  // the open source (e.g. a replay, for playback)
    // The last processed camera frame's bytes, as the backend delivered them (the RAW snapshot / recording source).
    const std::vector<std::uint8_t>& lastCameraFrame() const { return lastCameraFrame_; }
    std::uint64_t framesProcessed() const { return processed_; }
    std::uint64_t generation() const { return generation_; }  // counts open() calls: tells sessions apart

    // The camera's delivery rate over the last half second, and the frames it reported lost since opening.
    double fps() const { return fps_; }
    std::uint64_t framesArrived() const { return arrived_.load(std::memory_order_relaxed); }  // IRCamera.NumbOfCapturedFrames
    // CurrentCalDetectorTemperature: the detector temperature (temp_fpa) at the last calibration (table regeneration).
    double calibrationDetectorTemperature() const { return calDetector_; }
    // SensorTemperatureCalDrift = CurrentCalDetectorTemperature - IRCamera.temp_fpa (degC; 0 without a camera).
    double sensorDrift() const { return camera_ ? calDetector_ - camera_->temp_fpa : 0.0; }
    // The open camera's table index and pool (-1 / 0 when none), as the calibration and range buttons need them.
    int cameraIndex() const { return camera_ ? int(camera_->SellectedCameraIndex) : -1; }
    int pool() const { return camera_ ? int(camera_->ThermalCameraSupportPool) : 0; }
    // IRCamera.CurrentIRTempRangeFlag: 1 low, 2 high (the pool 1/3 temperature conversion uses it).
    int rangeFlag() const { return camera_ ? int(camera_->CurrentIRTempRangeFlag) : 1; }
    void setRangeFlag(int flag);
    // RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable after a calibration: from the next frame.
    void regenerateLookUpTable() { lutPending_ = true; }
    int tablesGenerated() const { return tables_; }  // look-up tables made since construction
    std::uint64_t lostFrames() const { return lost_.load(std::memory_order_relaxed); }
    // The viewfinder's status line: "<camera> · <USB port> · <fps> FPS · LOST <n>", or "NO CAMERA".
    QString statusText() const;

    // No frame from the backend for this long while open counts as a lost camera.
    // (5 s: the P2 pauses about 2.8 s after frame 0 of a stream for its shutter calibration, which is not a loss.)
    static constexpr int kLostAfterMs = 5000;

signals:
    void frameProcessed();
    void frameSizeChanged(QSize size);
    void jumped();  // the next frame does not follow the last (a seek in a recording): averages start over
    void pipelineChanged(ircam::LivePipeline* pipeline);  // a camera was opened: the colour bar drives its model
    void cameraError(const QString& message);             // "Connection To The Thermal Camera Was Lost!"
    void stateChanged();                                  // running, single trigger or unit changed
    void statsChanged();                                  // fps / lost updated (twice a second)
    void cameraConfigChanged();
    void opened();  // at the end of open(), the backend in place

private:
    void reprocessStoppedFrame();  // stopped with a frame: process it again with the current settings
    void tick();

    std::unique_ptr<cam::ICameraBackend> backend_;
    cam::DeviceInfo device_;
    std::unique_ptr<ThermalCameraDevice::IRCameraDeviceFormat> camera_;
    std::unique_ptr<LivePipeline> pipeline_;
    cam::TripleBuffer<cam::Frame> buffer_;
    std::atomic<std::uint64_t> arrived_{0};  // frames delivered by the backend (capture thread)
    std::uint64_t arrivedSeen_ = 0;
    std::atomic<std::uint64_t> lost_{0};
    double fps_ = 0.0;
    double calDetector_ = 0.0;
    int tables_ = 0;
    std::uint64_t windowStart_ = 0;
    QElapsedTimer window_;
    QString usbPort_;
    QElapsedTimer sinceArrival_;
    bool lostReported_ = false;
    LiveViewSettings settings_;
    QTimer timer_;
    bool running_ = false, haveFrame_ = false, lutPending_ = false, singleTrigger_ = false;
    Tracking tracking_;
    render::Upscale upscale_ = render::Upscale::Bilinear;
    render::Upscale smooth_ = render::Upscale::Bilinear;
    bool fixedAspect_ = true;
    bool ultra_ = true;
    std::vector<std::uint16_t> ultraGray_;
    std::mutex ultraMutex_;
    std::uint64_t ultraFor_ = ~std::uint64_t(0), ultraGen_ = ~std::uint64_t(0), ultraMade_ = 0;
    std::uint64_t reprocessed_ = 0, ultraRe_ = 0;  // stopped re-processing of the same frame (compare)
    QRectF dualBox_{10, 10, 32, 24};
    QSize frameSize_;
    bool compare_ = false;
    std::vector<std::uint8_t> lastCameraFrame_;  // the last processed camera frame (re-processed when comparing while stopped)
    int rotation_ = 0;
    bool wheelRotation_ = false, splitView_ = false, zoomBoxMoved_ = false, zoomLinked_ = false;
    QRectF zoomBox_{10, 10, 32, 24};  // InitialRectWidth on the P2's 256 x 192
    QString unit_ = QStringLiteral("°C");
    std::uint64_t processed_ = 0;
    std::uint64_t generation_ = 0;
};

}  // namespace ircam::app

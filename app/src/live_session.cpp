// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "live_session.h"

#include <RMH_AnalysisMode_Core.h>

#include "ircam/camera/replay_backend.h"

#include "element_geometry.h"

#include <algorithm>

#include "ircam/camera/usb_path.h"
#include "ircam/live_camera.h"
#include "ircam/palettes.h"
#include "ircam/temperature.h"

namespace ircam::app {

LiveSession::LiveSession(QObject* parent) : QObject(parent) {
    ircam::setTemperatureModel(ircam::TemperatureModel::Radiometric);  // the viewer's default (ADR-045)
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
    // A RAW snapshot or recording: the camera set up from the file's metadata, as the original's Recording / Snapshot
    // Analysis does (RMH_IRThermalCamera_ConnectToThermalCameraOrAnalysisMode; ircam::openRawAnalysis): the readings use
    // the emissivity, ambient, reflected temperature, humidity, distance and correction the file was saved with.
    if (auto* replay = dynamic_cast<cam::ReplayBackend*>(backend.get())) {
        RAWFileIDFormat m = replay->metadata();
        if (RMH_AnalysisMode_IsRAWMetaDataValid(&m, camera_->FrameWidth, camera_->FrameHeight)) {
            camera_->FrameMetadataSize = m.FileMetaDataSizeID;
            camera_->FrameWidthPixelOffset = m.FileFrameWidthPixelOffsetID;
            camera_->FrameHeightPixelOffset = m.FileFrameHeightPixelOffsetID;
            camera_->ThermalCameraSupportPool = m.CameraPoolID;
            camera_->TemperatureCorrectionSetting = m.RecordingTempCorrectionSetting;
            camera_->AmbientTemperatureSetting = m.RecordingAmbientTempSetting;
            camera_->ReflectedTemperatureSetting = m.RecordingReflectedTempSetting;
            camera_->HumiditySetting = m.RecordingHumiditySetting;
            camera_->EmissivitySetting = m.RecordingEmissivitySetting;
            camera_->DistanceSetting = static_cast<float>(m.RecordingDistanceSetting);
        }
    }
    pipeline_ = std::make_unique<LivePipeline>(*camera_);
    emit pipelineChanged(pipeline_.get());
    backend_ = std::move(backend);
    device_ = device;
    lutPending_ = true;  // the legacy connect runs the calibrate sequence on the first frame
    generation_++;
    haveFrame_ = false;
    processed_ = 0;
    arrived_ = 0;
    arrivedSeen_ = 0;
    lost_ = 0;
    fps_ = 0.0;
    windowStart_ = 0;
    window_.start();
    usbPort_.clear();
    if (device.backend == "v4l2")
        if (const auto port = cam::usbPortOf(device.id)) usbPort_ = QString::fromStdString(*port);
    lostReported_ = false;
    sinceArrival_.start();
    if (!backend_->start([this](const cam::Frame& frame) {
            buffer_.back() = frame;
            buffer_.publish();
            lost_.fetch_add(frame.lost, std::memory_order_relaxed);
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
    emit statsChanged();
    emit opened();  // everything in place (the backend too): a camera or a RAW file is open
    return true;
}

void LiveSession::close() {
    timer_.stop();
    if (backend_) {
        backend_->stop();  // no callback runs after this returns
        backend_->close();
    }
    backend_.reset();
    // Drop a frame the old source delivered after the last tick, so the next source does not show it (or calibrate
    // its look-up table from it).
    buffer_.update();
    const bool wasOpen = device_.backend.size() > 0;
    running_ = false;
    singleTrigger_ = false;
    device_ = {};
    fps_ = 0.0;
    if (wasOpen) {
        emit stateChanged();
        emit statsChanged();
    }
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

void LiveSession::setRangeFlag(int flag) {
    if (camera_) camera_->CurrentIRTempRangeFlag = static_cast<decltype(camera_->CurrentIRTempRangeFlag)>(flag);
}

void LiveSession::setUnit(const QString& unit, float scale, float offset) {
    unit_ = unit;
    settings_.unitScale = scale;
    settings_.unitOffset = offset;
    emit stateChanged();
}

void LiveSession::setLivePalette(int index) {
    if (index < 0 || index >= kPaletteCount || index == settings_.livePalette) return;
    settings_.livePalette = index;
    emit stateChanged();
}

void LiveSession::setDualPalette(int index) {
    if (index < 0 || index >= kPaletteCount || index == settings_.dualPalette) return;
    settings_.dualPalette = index;
    emit stateChanged();
}

void LiveSession::setBackgroundPalette(int index) {
    if (index < 0 || index >= kPaletteCount || index == settings_.backgroundPalette) return;
    settings_.backgroundPalette = index;
    emit stateChanged();
}

QStringList LiveSession::paletteNames() {
    QStringList names;
    for (int i = 0; i < kPaletteCount; i++) names << QString::fromLatin1(palette(i).name.data(), int(palette(i).name.size()));
    return names;
}

void LiveSession::setUpscale(render::Upscale upscale) {
    upscale_ = upscale;
    emit stateChanged();
}

void LiveSession::setSmoothUpscale(render::Upscale upscale) {
    if (upscale == render::Upscale::Nearest) return;  // "smooth" means one of the interpolating methods
    smooth_ = upscale;
    if (upscale_ != render::Upscale::Nearest) upscale_ = upscale;
    emit stateChanged();
}

void LiveSession::setDualPaletteEnabled(bool on) {
    settings_.dualPaletteEnabled = on;
    emit stateChanged();
}

void LiveSession::setDualBox(QRectF box) {
    dualBox_ = keepRectInFrame(box, frameSize());
    if (zoomLinked_) zoomBox_ = dualBox_;
    emit stateChanged();
}

void LiveSession::fitZoomToDualBox() {
    // Exactly the palette box, whatever its shape (owner, 2026-12-12: a 4:3 box around a tall palette box was far
    // larger than it); the zoom window shows it unstretched. Dragging the zoom box locks it to the frame's aspect again.
    zoomBox_ = dualBox_;
    zoomBoxMoved_ = true;
    zoomLinked_ = true;
    emit stateChanged();
}

void LiveSession::setZoomLinked(bool on) {
    if (on) {
        fitZoomToDualBox();
        return;
    }
    zoomLinked_ = false;
    emit stateChanged();
}

void LiveSession::rotateCw() {
    rotation_ = rotation_ == 0 ? 270 : rotation_ - 90;
    emit stateChanged();
}

void LiveSession::rotateCcw() {
    rotation_ = rotation_ == 270 ? 0 : rotation_ + 90;
    emit stateChanged();
}

void LiveSession::setWheelRotation(bool on) {
    wheelRotation_ = on;
    emit stateChanged();
}

void LiveSession::setSplitView(bool on) {
    splitView_ = on;
    emit stateChanged();
}

void LiveSession::setZoomBox(QRectF box, bool fromHeight, bool leftMoved, bool topMoved) {
    zoomBox_ = keepAspectBoxInFrame(box, frameSize(), fromHeight, leftMoved, topMoved);
    zoomBoxMoved_ = true;
    zoomLinked_ = false;  // moved by the user: no longer following the palette box
    emit stateChanged();
}

void LiveSession::restoreBoxes(QRectF dualBox, QRectF zoomBox) {
    dualBox_ = keepRectInFrame(dualBox, frameSize());
    const bool fitted = zoomBox == dualBox;  // a fitted zoom box has the palette box's own shape
    zoomBox_ = fitted ? dualBox_ : keepAspectBoxInFrame(zoomBox, frameSize(), false);
    zoomLinked_ = zoomLinked_ && fitted;  // an undone fit unlinks
    emit stateChanged();
}

void LiveSession::noteFrameSize(QSize size) {
    if (size == frameSize_) return;
    frameSize_ = size;
    // A box never touched starts where the original starts it on this frame; a moved one is kept, inside the frame.
    zoomBox_ = keepAspectBoxInFrame(zoomBoxMoved_ ? zoomBox_ : QRectF(QPointF(10, 10), initialRectSize(size)), size, false);
    setDualBox(dualBox_);  // a smaller camera: keep the box on the image
    emit frameSizeChanged(size);
}

void LiveSession::setInvertLive(bool on) {
    settings_.invertLive = on;
    emit stateChanged();
}

void LiveSession::setInvertDual(bool on) {
    settings_.invertDual = on;
    emit stateChanged();
}

void LiveSession::setInvertBackground(bool on) {
    settings_.invertBackground = on;
    emit stateChanged();
}

void LiveSession::setClearView(bool on) {
    settings_.clearView = on;
    emit stateChanged();
}

void LiveSession::setNoiseReduction(bool on) { setClearView(on); }

LiveViewSettings LiveSession::effectiveSettings() const {
    LiveViewSettings s = settings_;
    if (compare_) s.clearView = false;  // the original processing: no Clear view
    return s;
}

void LiveSession::setCompareOriginal(bool on) {
    if (compare_ == on) return;
    compare_ = on;
    // Stopped: process the frozen frame again, so the comparison shows at once (the same frame: the same readings).
    reprocessStoppedFrame();
    emit stateChanged();
}

bool LiveSession::radiometricModel() const { return ircam::temperatureModel() == ircam::TemperatureModel::Radiometric; }

void LiveSession::setRadiometricModel(bool on) {
    if (radiometricModel() == on) return;
    ircam::setTemperatureModel(on ? ircam::TemperatureModel::Radiometric : ircam::TemperatureModel::Original);
    reprocessStoppedFrame();  // stopped: the frozen frame's readings in the new model at once
    emit stateChanged();
}

void LiveSession::reprocessStoppedFrame() {
    if (running_ || !pipeline_ || lastCameraFrame_.empty()) return;
    pipeline_->process(lastCameraFrame_, effectiveSettings());
    reprocessed_++;  // the same frame, processed again: a new Ultra Resolution image
    emit frameProcessed();
}

std::vector<std::uint16_t> LiveSession::ultraGray() {
    std::lock_guard lock(ultraMutex_);
    const LiveFrame* f = lastFrame();
    if (!f) return {};
    if (ultraFor_ != std::uint64_t(processed_) || ultraGen_ != std::uint64_t(generation_) || ultraRe_ != reprocessed_) {
        ultraGray_ = ultraResolutionGray(f->agc, f->width, f->height);
        ultraFor_ = std::uint64_t(processed_);
        ultraGen_ = std::uint64_t(generation_);
        ultraRe_ = reprocessed_;
        ultraMade_++;
    }
    return ultraGray_;
}

void LiveSession::setUltraResolution(bool on) {
    if (on == ultra_) return;
    ultra_ = on;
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
    if (window_.elapsed() >= 500) {
        fps_ = double(arrived - windowStart_) * 1000.0 / double(window_.restart());
        windowStart_ = arrived;
        emit statsChanged();
    }
    if (processPendingFrame()) emit frameProcessed();
}

CameraConfig LiveSession::cameraConfig() const {
    if (!camera_) return {};
    return CameraConfig{camera_->TemperatureCorrectionSetting, camera_->AmbientTemperatureSetting, camera_->ReflectedTemperatureSetting,
                        camera_->HumiditySetting,              camera_->EmissivitySetting,         camera_->DistanceSetting};
}

bool LiveSession::applyCameraConfig(const CameraConfig& c) {
    if (!camera_ || !pipeline_) return false;
    camera_->TemperatureCorrectionSetting = c.correction;
    camera_->AmbientTemperatureSetting = c.ambientC;
    camera_->ReflectedTemperatureSetting = c.reflectedC;
    camera_->HumiditySetting = c.humidity;
    camera_->EmissivitySetting = c.emissivity;
    camera_->DistanceSetting = c.distance;
    // RMH_IRThermalCamera_SaveConfigParametersToCamera writes nothing for pools 2 and 4 (the P2); then
    // RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable, here with the next frame (its calibration metadata).
    lutPending_ = true;
    emit cameraConfigChanged();
    return true;
}

QString LiveSession::statusText() const {
    if (!isOpen()) return QStringLiteral("NO CAMERA");
    QString text = QString::fromStdString(device_.name);
    if (!usbPort_.isEmpty()) text += QStringLiteral(" · ") + usbPort_;
    text += QStringLiteral(" · %1 FPS · LOST %2").arg(fps_, 0, 'f', 1).arg(lostFrames());
    return text;
}

bool LiveSession::processPendingFrame() {
    if (!pipeline_ || !buffer_.update()) return false;
    if (!running_ && !singleTrigger_) return false;  // Stop: the newest frame is taken and dropped
    const bool single = singleTrigger_;
    singleTrigger_ = false;
    const cam::Frame& frame = buffer_.front();
    if (lutPending_) {
        pipeline_->regenerateLookUpTable(frame.data);
        calDetector_ = camera_->temp_fpa;  // CurrentCalDetectorTemperature = IRCamera.temp_fpa
        lutPending_ = false;
        tables_++;
    }
    lastCameraFrame_.assign(frame.data.begin(), frame.data.end());
    pipeline_->process(frame.data, effectiveSettings());
    haveFrame_ = true;
    processed_++;
    noteFrameSize(QSize(int(pipeline_->frame().width), int(pipeline_->frame().height)));
    if (single) emit stateChanged();
    return true;
}

}  // namespace ircam::app

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "capture_controller.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTimer>
#include <QPainter>
#include <QImageWriter>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>

#include <RMH_AnalysisMode_Core.h>

#include "ircam/camera/p3_protocol.h"
#include "ircam/csv.h"
#include "ircam/live_pipeline.h"
#include "ircam/snapshot.h"
#include "ircam/text_format.h"
#include "live_session.h"
#include "status_log.h"

namespace ircam::app {
namespace {

constexpr int kJpegQuality = 98;              // MJPG frames: no visible loss, about three times the size of the usual 90
constexpr std::size_t kMostEncoding = 8;      // frames compressed or waiting for it

constexpr int kNormal = int(StatusType::Normal), kSuccess = int(StatusType::Success), kWarning = int(StatusType::Warning),
              kError = int(StatusType::Error);

LocalTime toLocal(const QDateTime& t) {
    const QDate d = t.date();
    const QTime h = t.time();
    return {d.year(), d.month(), d.day(), h.hour(), h.minute(), h.second(), h.msec()};
}

std::tm toTm(const QDateTime& t) {
    std::tm tm{};
    tm.tm_year = t.date().year() - 1900;
    tm.tm_mon = t.date().month() - 1;
    tm.tm_mday = t.date().day();
    tm.tm_hour = t.time().hour();
    tm.tm_min = t.time().minute();
    tm.tm_sec = t.time().second();
    return tm;
}

// The screen recorders the capture-tool button can open: the original's two Windows Store apps
// (RMH_Winforms_OpenWindowsMicrosoftStoreApp through "CMD.exe /c explorer.exe shell:AppsFolder\<PFN>!App"), and on Linux
// the usual recorders when installed.
struct Recorder {
    const char* name;
    const char* program;
    QStringList arguments;
};

const std::vector<Recorder>& knownRecorders() {
#ifdef Q_OS_WIN
    static const std::vector<Recorder> list = {
        // explorer.exe directly: no console window (the original hid its CMD.exe window).
        {"Snipping Tool", "explorer.exe", {QStringLiteral("shell:AppsFolder\\Microsoft.ScreenSketch_8wekyb3d8bbwe!App")}},
        {"Screen Recorder for Windows 11", "explorer.exe",
         {QStringLiteral("shell:AppsFolder\\45907smallapp.ScreenRecorderforWindows11_z9hw59krvrfng!App")}},
    };
#else
    static const std::vector<Recorder> list = {
        {"Kooha", "kooha", {}},
        {"Spectacle", "spectacle", {QStringLiteral("--record"), QStringLiteral("region")}},
        {"OBS Studio", "obs", {}},
    };
#endif
    return list;
}

const Recorder* recorderNamed(const QString& name) {
    for (const Recorder& r : knownRecorders())
        if (name == QLatin1String(r.name)) return &r;
    return nullptr;
}

// A file system path from a QString: UTF-16 on Windows (a std::string path is read in the ANSI code page there).
std::filesystem::path toPath(const QString& s) {
#ifdef Q_OS_WIN
    return std::filesystem::path(s.toStdWString());
#else
    return std::filesystem::path(s.toStdString());
#endif
}

bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    return f.write(bytes) == bytes.size() && f.flush();
}

}  // namespace

CaptureController::CaptureController(LiveSession* session, StatusLog* log, QObject* parent)
    : QObject(parent), session_(session), log_(log) {
    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    QSettings s;
    snapshotFolder_ = s.value(QStringLiteral("captures/snapshotFolder"), desktop).toString();
    recordingFolder_ = s.value(QStringLiteral("captures/recordingFolder"), desktop).toString();
    includeColourBar_ = s.value(QStringLiteral("captures/includeColourBar"), true).toBool();
    rawSnapshot_ = s.value(QStringLiteral("captures/rawSnapshot"), true).toBool();
    rawRecording_ = s.value(QStringLiteral("captures/rawRecording"), true).toBool();
    recordingFps_ = std::clamp(s.value(QStringLiteral("captures/recordingFps"), 25).toInt(), 1, 25);
    csvDelimiter_ = std::clamp(s.value(QStringLiteral("captures/csvDelimiter"), 0).toInt(), 0, 4);
    recordedView_ = std::clamp(s.value(QStringLiteral("captures/recordedView"), int(Clean)).toInt(), int(Clean), int(AsSeen));
    for (const Recorder& r : knownRecorders()) {
#ifndef Q_OS_WIN
        if (QStandardPaths::findExecutable(QLatin1String(r.program)).isEmpty()) continue;
#endif
        recorders_ << QLatin1String(r.name);
    }
    screenRecorderName_ = s.value(QStringLiteral("captures/screenRecorderName")).toString();  // by name: the list depends on what is installed
    screenRecorder_ = std::max(0, int(recorders_.indexOf(screenRecorderName_)));
    launcher_ = [](const QString& program, const QStringList& arguments) { return QProcess::startDetached(program, arguments); };
    connect(session_, &LiveSession::frameProcessed, this, &CaptureController::onFrame);
    // The recording ends (its files closed and playable) when the camera is lost, changed or closed.
    connect(session_, &LiveSession::cameraError, this, &CaptureController::stopRecording);
    connect(session_, &LiveSession::pipelineChanged, this, &CaptureController::stopRecording);
    connect(session_, &LiveSession::stateChanged, this, [this] {
        if (!session_->isOpen()) temperaturesPending_ = false;  // asked of a camera that has gone
        if (recording_ && !session_->isOpen()) stopRecording();
    });
    connect(session_, &LiveSession::cameraError, this, [this] { temperaturesPending_ = false; });
    connect(session_, &LiveSession::pipelineChanged, this, [this] { temperaturesPending_ = false; });
    // The REC time keeps counting while no frame arrives (live view stopped).
    encoders_.setMaxThreadCount(2);
    clockTimer_.setInterval(500);
    connect(&clockTimer_, &QTimer::timeout, this, &CaptureController::recordingProgress);
}

CaptureController::~CaptureController() {
    writeEncoded(true);  // closed while recording: the frames still being compressed too
    if (video_) video_->close();
    if (raw_) raw_->close();
}

void CaptureController::save() const {
    QSettings s;
    s.setValue(QStringLiteral("captures/snapshotFolder"), snapshotFolder_);
    s.setValue(QStringLiteral("captures/recordingFolder"), recordingFolder_);
    s.setValue(QStringLiteral("captures/includeColourBar"), includeColourBar_);
    s.setValue(QStringLiteral("captures/rawSnapshot"), rawSnapshot_);
    s.setValue(QStringLiteral("captures/rawRecording"), rawRecording_);
    s.setValue(QStringLiteral("captures/recordingFps"), recordingFps_);
    s.setValue(QStringLiteral("captures/csvDelimiter"), csvDelimiter_);
    s.setValue(QStringLiteral("captures/recordedView"), recordedView_);
    s.setValue(QStringLiteral("captures/screenRecorderName"), screenRecorderName_);
}

void CaptureController::writeLine(const QString& text, int type) {
    if (log_) log_->writeLine(text.toStdString(), static_cast<StatusType>(type));
}

void CaptureController::setIncludeColourBar(bool on) {
    includeColourBar_ = on;
    save();
    emit settingsChanged();
}

void CaptureController::setRawSnapshot(bool on) {
    rawSnapshot_ = on;
    save();
    emit settingsChanged();
}

void CaptureController::setRawRecording(bool on) {
    if (recording_) return;
    rawRecording_ = on;
    save();
    emit settingsChanged();
}

void CaptureController::setRecordingFps(int fps) {
    recordingFps_ = std::clamp(fps, 1, 25);
    save();
    emit settingsChanged();
}

void CaptureController::setCsvDelimiter(int index) {
    if (!ircam::csvDelimiter(index)) return;  // the original keeps the old one for an unknown index
    csvDelimiter_ = index;
    save();
    emit settingsChanged();
}

QStringList CaptureController::csvDelimiterNames() const {
    QStringList out;
    for (std::string_view n : ircam::csvDelimiterNames()) out << QString::fromLatin1(n.data(), qsizetype(n.size()));
    return out;
}

void CaptureController::setRecordedView(int view) {
    recordedView_ = std::clamp(view, int(Clean), int(AsSeen));
    save();
    emit settingsChanged();
}

void CaptureController::setScreenRecorder(int index) {
    screenRecorder_ = std::clamp(index, 0, std::max(0, int(recorders_.size()) - 1));
    screenRecorderName_ = recorders_.value(screenRecorder_);
    save();
    emit settingsChanged();
}

void CaptureController::setScreenRecordersForTesting(const QStringList& found) {
    recorders_ = found;
    screenRecorder_ = std::max(0, int(recorders_.indexOf(screenRecorderName_)));
}

// RMH_ThermalViewer_UpdateSnapshotDefaultSaveFilePath / _UpdateVideoRecordingDefaultSaveFilePath.
void CaptureController::chooseSnapshotFolder(const QString& folder) {
    if (folder.isEmpty()) {
        writeLine(QStringLiteral("No New Default Snapshot File Path Was Choosen!"), kWarning);
        return;
    }
    snapshotFolder_ = folder;
    save();
    writeLine(QStringLiteral("New Default Snapshot File Path Was Choosen."), kSuccess);
    emit settingsChanged();
}

void CaptureController::chooseRecordingFolder(const QString& folder) {
    if (folder.isEmpty()) {
        writeLine(QStringLiteral("No New Default Video Recording File Path Was Choosen!"), kWarning);
        return;
    }
    recordingFolder_ = folder;
    save();
    writeLine(QStringLiteral("New Default Video Recording File Path Was Choosen."), kSuccess);
    emit settingsChanged();
}

// The legacy frame buffer (IRCameraFrameData) of the last camera frame: the camera's bytes (the P3's with its padding),
// zero-padded to FrameWidth x (FrameHeight + 1) x 3, the ID / metadata row stamped as the original stamps it.
std::vector<std::uint8_t> CaptureController::legacyFrameBuffer() const {
    LivePipeline* pipe = session_->pipeline();
    if (!pipe || session_->lastCameraFrame().empty()) return {};
    auto& cam = *pipe->camera();
    std::vector<std::uint8_t> bytes = session_->lastCameraFrame();
    if (cam.ThermalCameraSupportPool == 5) cam::p3::appendPool5Padding(bytes);
    std::vector<std::uint8_t> buf(std::size_t(cam.FrameWidth) * (cam.FrameHeight + 1) * 3, 0);
    std::copy_n(bytes.begin(), std::min(bytes.size(), buf.size()), buf.begin());
    RMH_AnalysisMode_AddIDAndMetaDataToFrameArray(cam.FrameWidth, cam.FrameHeight, buf.data(), cam.ThermalCameraSupportPool,
                                                  cam.FrameMetadataSize, cam.FrameWidthPixelOffset, cam.FrameHeightPixelOffset,
                                                  cam.TemperatureCorrectionSetting, cam.AmbientTemperatureSetting,
                                                  cam.ReflectedTemperatureSetting, cam.HumiditySetting, cam.EmissivitySetting,
                                                  static_cast<unsigned int>(cam.DistanceSetting));
    return buf;
}

// RMH_ThermalViewer_SaveLiveViewSnapshot: the panel PNG ("SnapShot_HHmmssfffddMMyyyy.png", with the colour bar when
// included), then the RAW snapshot when on, each with its message.
void CaptureController::snapshot() {
    const QDateTime now = QDateTime::currentDateTime();
    const QString folder = snapshotFolder_;
    // The RAW snapshot is of the frame on screen now, not of the one that is there when the panel's picture arrives.
    const auto frameBuffer = rawSnapshot_ ? legacyFrameBuffer() : std::vector<std::uint8_t>();
    auto savePanel = [this, now, folder, raw = rawSnapshot_, frameBuffer](const QImage& grabbed) {
        // Off the live screen (an alarm or a periodic trigger while Settings is open) there is no panel to grab: the
        // clean picture is saved instead, as the original's snapshot never depended on what the window showed.
        const QImage image = grabbed.isNull() ? cleanPicture() : grabbed;
        const QString path = QDir(folder).filePath(QStringLiteral("SnapShot_%1.png").arg(QString::fromStdString(formatFileTimestamp(toLocal(now)))));
        const bool ok = !image.isNull() && image.save(path, "PNG");
        writeLine(ok ? QStringLiteral("Snapshot Has Been Saved To Path Location.") : QStringLiteral("Could Not Save The Snapshot To Path Location!"),
                  ok ? kSuccess : kError);
        if (ok) emit captured();
        if (raw) saveRawSnapshot(frameBuffer, now);
    };
    if (grabber_) grabber_(Panel, includeColourBar_, savePanel);
    else savePanel(QImage());
}

void CaptureController::saveSnapshotImage(const QImage& image) {
    const QDateTime now = QDateTime::currentDateTime();
    const QString path = QDir(snapshotFolder_).filePath(QStringLiteral("SnapShot_%1.png").arg(QString::fromStdString(formatFileTimestamp(toLocal(now)))));
    const bool ok = !image.isNull() && image.save(path, "PNG");
    writeLine(ok ? QStringLiteral("Snapshot Has Been Saved To Path Location.") : QStringLiteral("Could Not Save The Snapshot To Path Location!"),
              ok ? kSuccess : kError);
    if (ok) emit captured();
}

void CaptureController::saveSurfaceStl(const QByteArray& stl) {
    const QDateTime now = QDateTime::currentDateTime();
    const QString path = QDir(snapshotFolder_).filePath(QStringLiteral("Surface_%1.stl").arg(QString::fromStdString(formatFileTimestamp(toLocal(now)))));
    const bool ok = !stl.isEmpty() && writeFile(path, stl);
    writeLine(ok ? QStringLiteral("3D Surface Has Been Saved To Path Location.") : QStringLiteral("Could Not Save The 3D Surface To Path Location!"),
              ok ? kSuccess : kError);
    if (ok) emit captured();
}

void CaptureController::saveRawSnapshot(const std::vector<std::uint8_t>& buffer, const QDateTime& now) {
    bool ok = false;
    LivePipeline* pipe = session_->pipeline();
    if (pipe && !buffer.empty()) {
        const RgbImage image = makeRawSnapshot(*pipe->camera(), buffer);
        const auto png = encodeRgbPng(image);
        const QString path = QDir(snapshotFolder_).filePath(QString::fromStdString(rawSnapshotFileName(toTm(now), now.time().msec())));
        ok = !png.empty() && writeFile(path, QByteArray(reinterpret_cast<const char*>(png.data()), qsizetype(png.size())));
    }
    writeLine(ok ? QStringLiteral("RAW Snapshot Has Been Saved To Path Location.") : QStringLiteral("Could Not Save The RAW Snapshot To Path Location!"),
              ok ? kSuccess : kError);
    if (ok) emit captured();
}

// RMH_ThermalViewer_SaveFullFrameTemperatureDataToCSVFile: a single-frame trigger, the frame's temperatures in the
// selected unit to "FrameTempData_HHmmssfffddMMyyyy.txt" in the snapshot folder, then the live view runs again.
void CaptureController::saveTemperatures() {
    if (!session_->pipeline()) return;
    if (session_->running()) {
        temperaturesPending_ = true;
        session_->triggerSingleFrame();
        return;
    }
    writeTemperatures();
}

void CaptureController::writeTemperatures() {
    temperaturesPending_ = false;
    LivePipeline* pipe = session_->pipeline();
    const LiveFrame* f = session_->lastFrame();
    if (!pipe || !f || f->width == 0 || f->height == 0) return;
    std::vector<double> values(std::size_t(f->width) * f->height);
    for (std::uint32_t y = 0; y < f->height; y++)
        for (std::uint32_t x = 0; x < f->width; x++) values[std::size_t(y) * f->width + x] = pipe->temperatureAt(x, y);
    const QDateTime now = QDateTime::currentDateTime();
    const std::string text = csvMatrix(values.data(), f->width, f->height, *ircam::csvDelimiter(csvDelimiter_), toLocal(now));
    const QString path = QDir(snapshotFolder_).filePath(QStringLiteral("FrameTempData_%1.txt").arg(QString::fromStdString(formatFileTimestamp(toLocal(now)))));
    if (appendTextFile(toPath(path), text)) {
        writeLine(QStringLiteral("Full Frame Temperature Data CSV, Has Been Saved To Path."), kSuccess);
        emit captured();
    } else writeLine(QStringLiteral("Could Not Save The Full Frame Temperature Data CSV To Path Location!"), kError);
    session_->setRunning(true);  // "Restart the live view stream", as the original
}

void CaptureController::onFrame() {
    if (temperaturesPending_) writeTemperatures();
    if (!recording_) return;
    // RMH_ThermalViewer_WriteDataToVideoRecordingFilesSequence: the counter is unsigned, the set point double
    // (IRCamera.FrameRate / RecordingFrameRateSetValue): every ceil(25 / rate)-th frame.
    LivePipeline* pipe = session_->pipeline();
    if (!pipe) return;
    if (double(++frameCounter_) < double(pipe->camera()->FrameRate) / double(recFps_)) return;
    frameCounter_ = 0;
    if (raw_ && raw_->isOpen() && !raw_->write(legacyFrameBuffer())) {
        failRecording();
        return;
    }
    if (recView_ == AsSeen) {
        // After every other frameProcessed slot (the image and the tape repaint on it), so the grab shows this frame's
        // picture with this frame's markers. At most one at a time: a slow grab repeats the last frame, never queues.
        if (grabInFlight_) {
            if (!lastGood_.isNull()) writeVideoFrame(lastGood_);
            return;
        }
        grabInFlight_ = true;
        QTimer::singleShot(0, this, [this, of = recordingNumber_] {
            if (of != recordingNumber_ || !recording_) return;
            if (!grabber_) {
                grabInFlight_ = false;
                return;
            }
            grabber_(Screen, recBar_, [this, of](const QImage& image) {
                if (of != recordingNumber_ || !recording_) return;  // a late picture of a recording that has ended
                grabInFlight_ = false;
                if (!image.isNull()) {
                    lastGood_ = image;
                    writeVideoFrame(image);
                    return;
                }
                if (!asSeenWarned_) {  // the live screen is not showing (another screen is open)
                    asSeenWarned_ = true;
                    writeLine(lastGood_.isNull() ? QStringLiteral("As Seen Recording Needs The Live Screen: Recording The Clean Picture Instead.")
                                                 : QStringLiteral("As Seen Recording Paused While The Live Screen Is Hidden."),
                              kWarning);
                }
                if (lastGood_.isNull()) recView_ = Clean;  // nothing as seen yet: this recording is the clean picture
                else writeVideoFrame(lastGood_);           // keep the timing: the last frame again
            });
        });
        return;
    }
    const QImage image = cleanPicture(recUltra_);  // PrecessedUltraResolutionImage while on (as at the start)
    if (!image.isNull()) writeVideoFrame(image);
}

// The original's ProcessedThermalImage (its CPU palette lookup, the dual box included) at the sensor size.
QImage CaptureController::cleanPicture(bool ultra) const {
    LivePipeline* pipe = session_->pipeline();
    if (!pipe) return {};
    const LiveFrame& f = pipe->frame();
    const QRectF box = session_->dualBox();
    const auto rgb = toEightBit(pipe->mapCpu(unsigned(std::lround(box.x())), unsigned(std::lround(box.y())), unsigned(std::lround(box.width())),
                                             unsigned(std::lround(box.height())), ultra));
    const int k = ultra ? int(kUltraResolutionScale) : 1;
    const int w = int(f.width) * k, h = int(f.height) * k;
    if (f.width == 0 || rgb.size() != std::size_t(w) * std::size_t(h) * 3) return {};
    return QImage(rgb.data(), w, h, w * 3, QImage::Format_RGB888).copy();
}

// RMH_ThermalViewer_StartStopVideoRecording (RecordingButton): start opens "Recording_HHmmssddMMyyyy.avi" (MJPG)
// and, when on, "RAWRecording_HHmmssddMMyyyy.avi"; stop closes them. The frame rate, the recorded view and the colour
// bar are read at the start, as the original read RecordingFrameRateSetValue.
void CaptureController::toggleRecording() {
    if (recording_) stopRecording();
    else startRecording();
}

void CaptureController::startRecording() {
    LivePipeline* pipe = session_->pipeline();
    if (!pipe) return;
    const QDateTime now = QDateTime::currentDateTime();
    const LocalTime t = toLocal(now);
    const std::string stamp = formatFileTimestamp(t);  // HHmmssfffddMMyyyy; the recordings drop the milliseconds
    const QString name = QString::fromStdString(stamp.substr(0, 6) + stamp.substr(9));
    videoPath_ = QDir(recordingFolder_).filePath(QStringLiteral("Recording_%1.avi").arg(name));
    videoSize_ = QSize();
    video_.reset();
    raw_.reset();
    const QFileInfo folder(recordingFolder_);
    const bool canWrite = folder.isDir() && folder.isWritable() && QImageWriter::supportedImageFormats().contains("jpeg");
    if (canWrite && rawRecording_) {
        auto& cam = *pipe->camera();
        raw_ = std::make_unique<RawRecordingWriter>();
        const auto rawPath = toPath(recordingFolder_) / rawRecordingFileName(t);
        if (!raw_->open(rawPath, cam.FrameWidth, cam.FrameHeight, std::uint32_t(recordingFps_))) raw_.reset();
    }
    if (!canWrite || (rawRecording_ && !raw_)) {
        raw_.reset();
        writeLine(QStringLiteral("Could Not Start The Video Recording In The Recording Path Location!"), kError);
        return;
    }
    recording_ = true;
    recFps_ = recordingFps_;
    recView_ = recordedView_;
    recUltra_ = session_->ultraResolution();  // the video's size is fixed at the start
    recBar_ = includeColourBar_;
    rawOpen_ = raw_ != nullptr;
    frameCounter_ = 0;
    recordedFrames_ = 0;
    grabInFlight_ = false;
    recordingNumber_++;
    asSeenWarned_ = false;
    lastGood_ = QImage();
    clock_.start();
    clockTimer_.start();
    writeLine(QStringLiteral("Video Recording Has Started."), kSuccess);
    emit recordingChanged();
    emit recordingProgress();
}

void CaptureController::stopRecording() {
    if (!recording_) return;
    writeEncoded(true);       // the frames still being compressed
    if (!recording_) return;  // the last of them could not be written: stopped already, saying so
    recording_ = false;
    clockTimer_.stop();
    if (video_) video_->close();
    if (raw_) raw_->close();
    video_.reset();
    raw_.reset();
    rawOpen_ = false;
    lastGood_ = QImage();
    writeLine(QStringLiteral("Video Recording Has Stopped."), kWarning);
    emit recordingChanged();
    emit recordingProgress();
    emit captured();
}

// A write failed (disk full, the file's index full): the recording stops, saying so.
void CaptureController::failRecording() {
    writeLine(QStringLiteral("Could Not Write The Video Recording To The Recording Path Location!"), kError);
    stopRecording();
}

// One MJPG frame (kJpegQuality, compressed in the background), at the first frame's size (rounded down to even) for the whole file: a grab one
// pixel larger is cropped, another size letterboxed into it (an AVI has one frame size).
void CaptureController::writeVideoFrame(const QImage& image) {
    if (!video_) {
        videoSize_ = QSize(image.width() & ~1, image.height() & ~1);  // even sizes, as video players like
        if (videoSize_.isEmpty()) return;
        avi::VideoFormat fmt;
        fmt.width = std::uint32_t(videoSize_.width());
        fmt.height = std::uint32_t(videoSize_.height());
        fmt.rate = std::uint32_t(recFps_);
        fmt.handler = fmt.compression = avi::fourcc('M', 'J', 'P', 'G');
        fmt.bitCount = 24;
        fmt.frameBytes = fmt.width * fmt.height * 3;
        video_ = std::make_unique<avi::Writer>();
        avi::Writer::Options options;
        options.software = "IRCAM Thermal Viewer";
        if (!video_->open(toPath(videoPath_), fmt, options)) {
            video_.reset();
            failRecording();
            return;
        }
    }
    QImage frame;
    if (image.size() == videoSize_) {
        frame = image;
    } else if (image.width() >= videoSize_.width() && image.height() >= videoSize_.height() && image.width() - videoSize_.width() <= 1 &&
               image.height() - videoSize_.height() <= 1) {
        frame = image.copy(0, 0, videoSize_.width(), videoSize_.height());  // the odd pixel off, not resampled
    } else {
        frame = QImage(videoSize_, QImage::Format_RGB888);
        frame.fill(Qt::black);
        const QImage scaled = image.scaled(videoSize_, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QPainter p(&frame);
        p.drawImage((videoSize_.width() - scaled.width()) / 2, (videoSize_.height() - scaled.height()) / 2, scaled);
    }
    // Compressed off the interface's thread, two at a time, and written in order as they are done. A machine that cannot
    // keep up waits here rather than losing frames or filling the memory.
    if (encoding_.size() >= kMostEncoding) encoding_.front().wait();
    auto job = std::make_shared<std::packaged_task<QByteArray()>>([frame] {
        QByteArray jpeg;
        QBuffer buffer(&jpeg);
        buffer.open(QIODevice::WriteOnly);
        if (!frame.convertToFormat(QImage::Format_RGB888).save(&buffer, "JPG", kJpegQuality)) jpeg.clear();
        return jpeg;
    });
    encoding_.push_back(job->get_future());
    encoders_.start([job] { (*job)(); });
    writeEncoded(false);
}

// Writes the compressed frames that are ready, in order; all of them, waiting for each, when the recording ends.
void CaptureController::writeEncoded(bool all) {
    bool wrote = false;
    while (video_ && !encoding_.empty() && (all || encoding_.front().wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
        const QByteArray jpeg = encoding_.front().get();
        encoding_.pop_front();
        if (jpeg.isEmpty() ||
            !video_->writeFrame(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(jpeg.constData()), std::size_t(jpeg.size())))) {
            encoding_.clear();  // nothing more goes into this file
            failRecording();
            return;
        }
        recordedFrames_++;
        wrote = true;
    }
    if (wrote) emit recordingProgress();
}

// RMH_ThermalViewer_OpenDefaultVideoCapturingApp (RecordButton, V).
void CaptureController::openScreenRecorder() {
    const Recorder* r = screenRecorder_ < recorders_.size() ? recorderNamed(recorders_[screenRecorder_]) : nullptr;
    if (!r) {  // none installed: the desktop's own recorder
        writeLine(QStringLiteral("No Screen Recorder Was Found: Use The Desktop's Own (GNOME: Ctrl+Shift+Alt+R, KDE: Meta+Shift+R)."), kWarning);
        return;
    }
    const bool ok = launcher_ && launcher_(QLatin1String(r->program), r->arguments);
    writeLine(ok ? QStringLiteral("Opening Video Capturing Program...") : QStringLiteral("Could Not Open The Selected Capturing Program!"),
              ok ? kNormal : kError);
}

}  // namespace ircam::app

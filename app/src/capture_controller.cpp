// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "capture_controller.h"

#include <algorithm>
#include <ctime>

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFile>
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
    connect(session_, &LiveSession::frameProcessed, this, &CaptureController::onFrame);
}

CaptureController::~CaptureController() = default;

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
    s.setValue(QStringLiteral("captures/screenRecorder"), screenRecorder_);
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
    save();
    emit settingsChanged();
}

void CaptureController::setScreenRecordersForTesting(const QStringList& found) {
    recorders_ = found;
    screenRecorder_ = 0;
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
    auto savePanel = [this, now, folder](const QImage& image) {
        const QString path = QDir(folder).filePath(QStringLiteral("SnapShot_%1.png").arg(QString::fromStdString(formatFileTimestamp(toLocal(now)))));
        const bool ok = !image.isNull() && image.save(path, "PNG");
        writeLine(ok ? QStringLiteral("Snapshot Has Been Saved To Path Location.") : QStringLiteral("Could Not Save The Snapshot To Path Location!"),
                  ok ? kSuccess : kError);
        if (rawSnapshot_) saveRawSnapshot();
    };
    if (grabber_) grabber_(includeColourBar_, savePanel);
    else savePanel(QImage());
}

void CaptureController::saveRawSnapshot() {
    const QDateTime now = QDateTime::currentDateTime();
    bool ok = false;
    LivePipeline* pipe = session_->pipeline();
    const auto buffer = legacyFrameBuffer();
    if (pipe && !buffer.empty()) {
        const RgbImage image = makeRawSnapshot(*pipe->camera(), buffer);
        const auto png = encodeRgbPng(image);
        const QString path = QDir(snapshotFolder_).filePath(QString::fromStdString(rawSnapshotFileName(toTm(now), now.time().msec())));
        ok = !png.empty() && writeFile(path, QByteArray(reinterpret_cast<const char*>(png.data()), qsizetype(png.size())));
    }
    writeLine(ok ? QStringLiteral("RAW Snapshot Has Been Saved To Path Location.") : QStringLiteral("Could Not Save The RAW Snapshot To Path Location!"),
              ok ? kSuccess : kError);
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
    if (appendTextFile(path.toStdString(), text)) writeLine(QStringLiteral("Full Frame Temperature Data CSV, Has Been Saved To Path."), kSuccess);
    else writeLine(QStringLiteral("Could Not Save The Full Frame Temperature Data CSV To Path Location!"), kError);
    session_->setRunning(true);  // "Restart the live view stream", as the original
}

void CaptureController::onFrame() {
    if (temperaturesPending_) writeTemperatures();
}

void CaptureController::toggleRecording() {}
void CaptureController::startRecording() {}
void CaptureController::stopRecording() {}
void CaptureController::writeVideoFrame(const QImage&) {}
void CaptureController::openScreenRecorder() {}

}  // namespace ircam::app

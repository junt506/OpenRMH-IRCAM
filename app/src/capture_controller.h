// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The original's snapshot, full-frame temperature file, recording and screen-capture tool for the viewfinder
// (captures design 2026-12-12; RMH_ThermalViewer_SaveLiveViewSnapshot, _SaveFullFrameTemperatureDataToCSVFile,
// _StartStopVideoRecording, _OpenDefaultVideoCapturingApp and the ThermalCameraGUI snapshot / recording settings).
// UI-neutral: the viewfinder supplies grabs of its live area (setGrabber); everything else is here. File names,
// formats, defaults and status messages are the original's. New: the recorded view, Clean (the original's video,
// the picture only) or As seen (the live area as shown, markers and boxes included).
#pragma once

#include <deque>
#include <functional>
#include <future>
#include <memory>

#include <QElapsedTimer>
#include <QThreadPool>
#include <QTimer>
#include <QImage>
#include <QObject>
#include <QSize>
#include <QStringList>
#include <QUrl>

#include "ircam/avi.h"
#include "ircam/raw_recording.h"

namespace ircam::app {

class LiveSession;
class StatusLog;

class CaptureController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString snapshotFolder READ snapshotFolder NOTIFY settingsChanged)
    Q_PROPERTY(QString recordingFolder READ recordingFolder NOTIFY settingsChanged)
    Q_PROPERTY(bool includeColourBar READ includeColourBar WRITE setIncludeColourBar NOTIFY settingsChanged)
    Q_PROPERTY(bool rawSnapshot READ rawSnapshot WRITE setRawSnapshot NOTIFY settingsChanged)
    Q_PROPERTY(bool rawRecording READ rawRecording WRITE setRawRecording NOTIFY settingsChanged)
    Q_PROPERTY(int recordingFps READ recordingFps WRITE setRecordingFps NOTIFY settingsChanged)
    Q_PROPERTY(int csvDelimiter READ csvDelimiter WRITE setCsvDelimiter NOTIFY settingsChanged)
    Q_PROPERTY(QStringList csvDelimiterNames READ csvDelimiterNames CONSTANT)
    Q_PROPERTY(int recordedView READ recordedView WRITE setRecordedView NOTIFY settingsChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(int recordedFrames READ recordedFrames NOTIFY recordingProgress)
    Q_PROPERTY(double recordingSeconds READ recordingSeconds NOTIFY recordingProgress)
    Q_PROPERTY(QStringList screenRecorders READ screenRecorders CONSTANT)
    Q_PROPERTY(int screenRecorder READ screenRecorder WRITE setScreenRecorder NOTIFY settingsChanged)
public:
    // What a grab covers: the live view panel (the snapshot, as the original's panel snapshot), or the whole live
    // screen as shown (As seen recording: the live view with the zoom window or tracking panel beside it).
    enum GrabArea { Panel = 0, Screen = 1 };
    // A grab as shown (with the colour bar when asked, without transient pop-ups); `done` may be called later. A null
    // image means the grab failed (e.g. the live screen is not showing).
    using Grabber = std::function<void(GrabArea area, bool withColourBar, std::function<void(const QImage&)> done)>;
    using Launcher = std::function<bool(const QString& program, const QStringList& arguments)>;
    enum RecordedView { Clean = 0, AsSeen = 1 };

    CaptureController(LiveSession* session, StatusLog* log, QObject* parent = nullptr);
    ~CaptureController() override;

    void setGrabber(Grabber grabber) { grabber_ = std::move(grabber); }

    QString snapshotFolder() const { return snapshotFolder_; }
    QString recordingFolder() const { return recordingFolder_; }
    bool includeColourBar() const { return includeColourBar_; }
    void setIncludeColourBar(bool on);
    bool rawSnapshot() const { return rawSnapshot_; }
    void setRawSnapshot(bool on);
    bool rawRecording() const { return rawRecording_; }
    void setRawRecording(bool on);  // ignored while recording (the original disables its button)
    int recordingFps() const { return recordingFps_; }
    void setRecordingFps(int fps);  // 1..25
    int csvDelimiter() const { return csvDelimiter_; }
    void setCsvDelimiter(int index);
    QStringList csvDelimiterNames() const;
    int recordedView() const { return recordedView_; }
    void setRecordedView(int view);
    bool recording() const { return recording_; }
    int recordedFrames() const { return int(recordedFrames_); }
    double recordingSeconds() const { return recording_ ? clock_.elapsed() / 1000.0 : 0.0; }
    QStringList screenRecorders() const { return recorders_; }
    int screenRecorder() const { return screenRecorder_; }
    void setScreenRecorder(int index);

    Q_INVOKABLE void snapshot();          // S: the panel PNG and, when on, the RAW snapshot
    // RMH_ThermalViewer_SaveSurfacePlotSnapshot: an image (the 3D surface panel) as "SnapShot_….png", with the messages.
    Q_INVOKABLE void saveSnapshotImage(const QImage& image);
    // Save Surface As STL (an addition): the 3D surface's STL to "Surface_<time>.stl" in the snapshot folder.
    Q_INVOKABLE void saveSurfaceStl(const QByteArray& stl);
    Q_INVOKABLE void saveTemperatures();  // the full-frame temperature file, from the next frame
    Q_INVOKABLE void toggleRecording();
    Q_INVOKABLE void chooseSnapshotFolder(const QString& folder);   // empty: the dialog was closed
    Q_INVOKABLE void chooseRecordingFolder(const QString& folder);
    Q_INVOKABLE void openScreenRecorder();  // V
    // For the folder dialogs: a folder path as a URL and back (local paths on every platform).
    Q_INVOKABLE static QUrl folderUrl(const QString& path) { return QUrl::fromLocalFile(path); }
    Q_INVOKABLE static QString localPath(const QUrl& url) { return url.toLocalFile(); }

    // Tests: the programs found (instead of searching PATH) and how they are started.
    void setScreenRecordersForTesting(const QStringList& found);
    void setLauncherForTesting(Launcher launcher) { launcher_ = std::move(launcher); }

signals:
    void settingsChanged();
    void recordingChanged();
    void recordingProgress();
    void captured();  // a file was saved (a snapshot, a RAW snapshot, a temperature file, or a recording that stopped)

private:
    void save() const;
    void writeLine(const QString& text, int type);
    void saveRawSnapshot(const std::vector<std::uint8_t>& buffer, const QDateTime& now);
    // The clean picture at the sensor size (ultra: 2x, the Ultra Resolution image); null without a frame.
    QImage cleanPicture(bool ultra = false) const;
    void writeTemperatures();
    void startRecording();
    void stopRecording();
    void onFrame();
    void writeVideoFrame(const QImage& image);
    void writeEncoded(bool all);
    void failRecording();
    std::vector<std::uint8_t> legacyFrameBuffer() const;

    LiveSession* session_;
    StatusLog* log_;
    Grabber grabber_;
    Launcher launcher_;
    QString snapshotFolder_, recordingFolder_;
    bool includeColourBar_ = true, rawSnapshot_ = true, rawRecording_ = true;
    int recordingFps_ = 25, csvDelimiter_ = 0, recordedView_ = Clean, screenRecorder_ = 0;
    QStringList recorders_;
    QString screenRecorderName_;

    bool temperaturesPending_ = false;
    bool recording_ = false, rawOpen_ = false, grabInFlight_ = false;
    int frameCounter_ = 0;
    std::uint64_t recordingNumber_ = 0;  // which recording a picture on its way belongs to
    std::uint64_t recordedFrames_ = 0;
    QElapsedTimer clock_;
    QTimer clockTimer_;
    int recFps_ = 25, recView_ = Clean;  // read at the start of a recording
    bool recUltra_ = true;
    bool recBar_ = true, asSeenWarned_ = false;
    QImage lastGood_;  // the last As seen grab, repeated while the live screen is hidden
    QString videoPath_;
    QSize videoSize_;
    std::unique_ptr<avi::Writer> video_;
    QThreadPool encoders_;
    std::deque<std::future<QByteArray>> encoding_;  // MJPG frames being compressed, in order
    std::unique_ptr<RawRecordingWriter> raw_;
};

}  // namespace ircam::app

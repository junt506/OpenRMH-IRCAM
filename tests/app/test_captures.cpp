// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Snapshots, full-frame temperatures and recording (captures design 2026-12-12): CaptureController on the synthetic P2.
#include <memory>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include "capture_controller.h"
#include "captures_model.h"
#include "ircam/avi.h"
#include "ircam/camera/synthetic_backend.h"
#include "ircam/raw_recording.h"
#include "ircam/snapshot.h"
#include "live_session.h"
#include "tool_controller.h"
#include "status_log.h"

using ircam::app::CaptureController;
using ircam::app::CapturesModel;
using ircam::app::LiveSession;
using ircam::app::StatusLog;

namespace {

bool openSynthetic(LiveSession& session) {
    ircam::cam::SyntheticP2Backend::Options o;
    o.realtime = true;
    auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
    const auto device = backend->enumerate().front();
    return session.open(std::move(backend), device);
}

QStringList filesLike(const QString& folder, const QString& pattern) {
    return QDir(folder).entryList({pattern}, QDir::Files, QDir::Name);
}

QStringList texts(const StatusLog& log) {
    QStringList out;
    for (const auto& l : log.lines()) out << l.text;
    return out;
}

// A grabber standing in for the viewfinder's live area: a 20 x 10 image (wider with the colour bar).
CaptureController::Grabber fakeGrabber(int* calls = nullptr, bool* lastWithBar = nullptr) {
    return [calls, lastWithBar](CaptureController::GrabArea, bool withBar, std::function<void(const QImage&)> done) {
        if (calls) ++*calls;
        if (lastWithBar) *lastWithBar = withBar;
        QImage img(withBar ? 30 : 20, 10, QImage::Format_RGB888);
        img.fill(Qt::red);
        done(img);
    };
}

struct VideoInfo {
    std::uint64_t frames = 0;
    std::uint32_t compression = 0;
    QSize firstSize, lastSize;
};

VideoInfo readVideo(const QString& path) {
    VideoInfo v;
    ircam::avi::Reader r;
    if (!r.open(path.toStdString())) return v;
    v.frames = r.frameCount();
    v.compression = r.format().compression;
    std::vector<std::uint8_t> bytes;
    if (v.frames > 0 && r.readFrame(0, bytes)) v.firstSize = QImage::fromData(QByteArray(reinterpret_cast<const char*>(bytes.data()), qsizetype(bytes.size())), "JPG").size();
    if (v.frames > 0 && r.readFrame(v.frames - 1, bytes))
        v.lastSize = QImage::fromData(QByteArray(reinterpret_cast<const char*>(bytes.data()), qsizetype(bytes.size())), "JPG").size();
    return v;
}

}  // namespace

class TestCaptures : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("ircam-tests"));
        QCoreApplication::setApplicationName(QStringLiteral("captures"));
        QSettings().clear();
    }
    void init() { QSettings().clear(); }  // each test starts from the defaults, whatever a failed one left

    void defaultsAndRemembered() {
        LiveSession session;
        StatusLog log;
        {
            CaptureController c(&session, &log);
            const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
            QCOMPARE(c.snapshotFolder(), desktop);
            QCOMPARE(c.recordingFolder(), desktop);
            QVERIFY(c.includeColourBar());
            QVERIFY(c.rawSnapshot());
            QVERIFY(c.rawRecording());
            QCOMPARE(c.recordingFps(), 25);
            QCOMPARE(c.csvDelimiter(), 0);
            QCOMPARE(c.recordedView(), 0);  // Clean
            QCOMPARE(c.csvDelimiterNames().size(), 5);
            c.setIncludeColourBar(false);
            c.setRawSnapshot(false);
            c.setRawRecording(false);
            c.setRecordingFps(5);
            c.setCsvDelimiter(1);
            c.setRecordedView(1);
            c.setRecordingFps(40);  // clamped to 1..25
            QCOMPARE(c.recordingFps(), 25);
            c.setRecordingFps(5);
        }
        CaptureController again(&session, &log);
        QVERIFY(!again.includeColourBar());
        QVERIFY(!again.rawSnapshot());
        QVERIFY(!again.rawRecording());
        QCOMPARE(again.recordingFps(), 5);
        QCOMPARE(again.csvDelimiter(), 1);
        QCOMPARE(again.recordedView(), 1);
        QSettings().clear();
    }

    void chooseFolderMessages() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseSnapshotFolder(QString());  // the dialog was closed
        QCOMPARE(texts(log).last(), QStringLiteral("No New Default Snapshot File Path Was Choosen!"));
        c.chooseSnapshotFolder(dir.path());
        QCOMPARE(texts(log).last(), QStringLiteral("New Default Snapshot File Path Was Choosen."));
        QCOMPARE(c.snapshotFolder(), dir.path());
        c.chooseRecordingFolder(QString());
        QCOMPARE(texts(log).last(), QStringLiteral("No New Default Video Recording File Path Was Choosen!"));
        c.chooseRecordingFolder(dir.path());
        QCOMPARE(texts(log).last(), QStringLiteral("New Default Video Recording File Path Was Choosen."));
        QCOMPARE(c.recordingFolder(), dir.path());
        QSettings().clear();
    }

    void snapshotWritesPanelAndRaw() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseSnapshotFolder(dir.path());
        int calls = 0;
        bool withBar = false;
        c.setGrabber(fakeGrabber(&calls, &withBar));
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.snapshot();
        QTRY_COMPARE(filesLike(dir.path(), QStringLiteral("SnapShot_*.png")).size(), 1);
        QCOMPARE(calls, 1);
        QVERIFY(withBar);  // "Include colour bar" is on by default
        const QString panel = filesLike(dir.path(), QStringLiteral("SnapShot_*.png")).first();
        QVERIFY2(QRegularExpression(QStringLiteral("^SnapShot_\\d{17}\\.png$")).match(panel).hasMatch(), qPrintable(panel));
        QCOMPARE(QImage(dir.filePath(panel)).size(), QSize(30, 10));
        const QStringList raw = filesLike(dir.path(), QStringLiteral("SnapShotRAW_*.png"));
        QCOMPARE(raw.size(), 1);
        QVERIFY(ircam::openSnapshotFile(dir.filePath(raw.first()).toStdString()).has_value());  // opens for analysis
        QVERIFY(texts(log).contains(QStringLiteral("Snapshot Has Been Saved To Path Location.")));
        QVERIFY(texts(log).contains(QStringLiteral("RAW Snapshot Has Been Saved To Path Location.")));
        session.close();
        QSettings().clear();
    }

    void snapshotWithoutRawOrColourBar() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseSnapshotFolder(dir.path());
        c.setRawSnapshot(false);
        c.setIncludeColourBar(false);
        bool withBar = true;
        c.setGrabber(fakeGrabber(nullptr, &withBar));
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.snapshot();
        QTRY_COMPARE(filesLike(dir.path(), QStringLiteral("SnapShot_*.png")).size(), 1);
        QVERIFY(!withBar);
        QCOMPARE(QImage(dir.filePath(filesLike(dir.path(), QStringLiteral("SnapShot_*.png")).first())).size(), QSize(20, 10));
        QVERIFY(filesLike(dir.path(), QStringLiteral("SnapShotRAW_*.png")).isEmpty());
        QVERIFY(!texts(log).join('\n').contains(QStringLiteral("RAW Snapshot")));
        session.close();
        QSettings().clear();
    }

    void snapshotToMissingFolderFails() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        const QString gone = dir.filePath(QStringLiteral("gone"));
        QVERIFY(QDir().mkpath(gone));
        c.chooseSnapshotFolder(gone);
        QVERIFY(QDir(gone).removeRecursively());
        c.setGrabber(fakeGrabber());
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.snapshot();
        QTRY_VERIFY(texts(log).contains(QStringLiteral("Could Not Save The Snapshot To Path Location!")));
        QTRY_VERIFY(texts(log).contains(QStringLiteral("Could Not Save The RAW Snapshot To Path Location!")));
        session.close();
        QSettings().clear();
    }

    void temperaturesFile() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseSnapshotFolder(dir.path());
        c.setCsvDelimiter(1);  // ";"
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        QVERIFY(session.running());
        c.saveTemperatures();
        QTRY_COMPARE(filesLike(dir.path(), QStringLiteral("FrameTempData_*.txt")).size(), 1);
        const QString name = filesLike(dir.path(), QStringLiteral("FrameTempData_*.txt")).first();
        QVERIFY2(QRegularExpression(QStringLiteral("^FrameTempData_\\d{17}\\.txt$")).match(name).hasMatch(), qPrintable(name));
        QFile f(dir.filePath(name));
        QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
        const QStringList lines = QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts);
        QVERIFY(lines.first().startsWith(QStringLiteral("Time And Data For Captured Data: ")));
        QCOMPARE(lines.size(), 1 + 192);
        const QStringList row = lines[1 + 96].split(';', Qt::SkipEmptyParts);
        QCOMPARE(row.size(), 256);
        for (const QString& v : row) {
            bool ok = false;
            const double t = v.toDouble(&ok);
            QVERIFY(ok && t > -50 && t < 100);
        }
        QVERIFY(texts(log).contains(QStringLiteral("Full Frame Temperature Data CSV, Has Been Saved To Path.")));
        QTRY_VERIFY(session.running());  // the live view runs again afterwards, as the original's
        session.close();
        QSettings().clear();
    }
    // Ultra Resolution (ultra resolution design 2026-12-14).
    void recordingFollowsUltraResolution() {  // RMH_ThermalViewer_StartStopVideoRecording: the size, and the button
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        ircam::app::ToolController tools(&session, &log);
        tools.setCaptures(&c);
        QTemporaryDir dir;
        c.chooseRecordingFolder(dir.path());
        session.setUltraResolution(false);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        QVERIFY(tools.enabled(ircam::app::ToolController::UltraRes));
        c.toggleRecording();
        QVERIFY(!tools.enabled(ircam::app::ToolController::UltraRes));  // GlobalUltraResolutionButton->Enabled = false
        tools.press(ircam::app::ToolController::UltraRes);
        QVERIFY(!session.ultraResolution());  // ignored while recording
        tools.hotKey(QStringLiteral("u"));
        QVERIFY(!session.ultraResolution());
        QTest::qWait(600);
        c.toggleRecording();
        QVERIFY(tools.enabled(ircam::app::ToolController::UltraRes));
        const VideoInfo v = readVideo(dir.filePath(filesLike(dir.path(), QStringLiteral("Recording_*.avi")).first()));
        QCOMPARE(v.firstSize, QSize(256, 192));  // off: the sensor size
        session.close();
    }

    void recordingKeepsItsUltraResolution() {  // read at the start, as its size (polish 2026-12-14)
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseRecordingFolder(dir.path());
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        QVERIFY(session.ultraResolution());
        c.toggleRecording();
        session.setUltraResolution(false);  // through the session, not the (locked) tool: before the first frame
        QTest::qWait(600);
        c.toggleRecording();
        const VideoInfo v = readVideo(dir.filePath(filesLike(dir.path(), QStringLiteral("Recording_*.avi")).first()));
        QCOMPARE(v.firstSize, QSize(512, 384));
        session.close();
        QSettings().clear();
    }

    void recordingWritesBothFiles() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseRecordingFolder(dir.path());
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        QSignalSpy changed(&c, &CaptureController::recordingChanged);
        c.toggleRecording();
        QVERIFY(c.recording());
        QCOMPARE(changed.size(), 1);
        QVERIFY(texts(log).contains(QStringLiteral("Video Recording Has Started.")));
        QTest::qWait(2000);
        QVERIFY(c.recordedFrames() > 20);
        QVERIFY(c.recordingSeconds() > 1.5);
        c.toggleRecording();
        QVERIFY(!c.recording());
        QVERIFY(texts(log).contains(QStringLiteral("Video Recording Has Stopped.")));
        const QStringList videos = filesLike(dir.path(), QStringLiteral("Recording_*.avi"));
        QCOMPARE(videos.size(), 1);
        QVERIFY2(QRegularExpression(QStringLiteral("^Recording_\\d{14}\\.avi$")).match(videos.first()).hasMatch(), qPrintable(videos.first()));
        const VideoInfo v = readVideo(dir.filePath(videos.first()));
        QCOMPARE(v.compression, ircam::avi::fourcc('M', 'J', 'P', 'G'));
        QVERIFY2(v.frames >= 30 && v.frames <= 60, qPrintable(QString::number(v.frames)));
        QCOMPARE(v.firstSize, QSize(512, 384));  // the clean picture, Ultra Resolution (on by default): 2x
        const QStringList raws = filesLike(dir.path(), QStringLiteral("RAWRecording_*.avi"));
        QCOMPARE(raws.size(), 1);
        ircam::RawRecordingReader reader;
        const auto analysis = ircam::openRecordingFile(reader, dir.filePath(raws.first()).toStdString());
        QVERIFY(analysis.has_value());  // opens for analysis
        QCOMPARE(std::uint64_t(analysis->info.NumberOfFrames), v.frames);
        session.close();
        QSettings().clear();
    }

    void recordingDecimates() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseRecordingFolder(dir.path());
        c.setRecordingFps(5);  // every fifth frame of a 25 fps camera
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        const auto before = session.framesProcessed();
        c.toggleRecording();
        QTest::qWait(2000);
        c.toggleRecording();
        const auto seen = session.framesProcessed() - before;
        const VideoInfo v = readVideo(dir.filePath(filesLike(dir.path(), QStringLiteral("Recording_*.avi")).first()));
        QVERIFY2(std::abs(double(v.frames) - double(seen) / 5.0) <= 2.0, qPrintable(QStringLiteral("%1 of %2").arg(v.frames).arg(seen)));
        session.close();
        QSettings().clear();
    }

    void recordingWithoutRaw() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseRecordingFolder(dir.path());
        c.setRawRecording(false);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.toggleRecording();
        c.setRawRecording(true);  // ignored while recording
        QVERIFY(!c.rawRecording());
        QTest::qWait(300);
        c.toggleRecording();
        QCOMPARE(filesLike(dir.path(), QStringLiteral("Recording_*.avi")).size(), 1);
        QVERIFY(filesLike(dir.path(), QStringLiteral("RAWRecording_*.avi")).isEmpty());
        session.close();
        QSettings().clear();
    }

    // The frames are compressed in the background (2026-12-16): all of them are in the file, in order, and look as drawn.
    void everyRecordedFrameIsWrittenInOrder() {
        QTemporaryDir dir;
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        int drawn = 0;
        c.setGrabber([&drawn](CaptureController::GrabArea, bool, std::function<void(const QImage&)> done) {
            QImage image(640, 480, QImage::Format_RGB32);  // each brighter than the last, with a fine pattern
            image.fill(QColor(0, 0, 0));
            const int level = 10 + 4 * drawn++;
            for (int y = 0; y < 480; y++)
                for (int x = 0; x < 640; x++) image.setPixel(x, y, (x / 8 + y / 8) % 2 ? qRgb(level, level, level) : qRgb(level, 0, 0));
            done(image);
        });
        c.chooseRecordingFolder(dir.path());
        c.setRecordedView(CaptureController::AsSeen);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.toggleRecording();
        QTRY_VERIFY_WITH_TIMEOUT(drawn >= 20, 10000);
        c.toggleRecording();  // at once: the last ones are still being compressed
        const int written = c.recordedFrames();
        QVERIFY(written >= 20);
        ircam::avi::Reader r;
        QVERIFY(r.open(dir.filePath(QDir(dir.path()).entryList({QStringLiteral("Recording_*.avi")}).first()).toStdString()));
        QCOMPARE(int(r.frameCount()), written);
        int last = -1;
        for (std::uint64_t i = 0; i < r.frameCount(); i++) {
            std::vector<std::uint8_t> jpeg;
            QVERIFY(r.readFrame(i, jpeg));
            const QImage frame = QImage::fromData(jpeg.data(), int(jpeg.size()), "JPG");
            const int level = qGreen(frame.pixel(12, 4));
            QVERIFY2(std::abs(level - (10 + 4 * int(i))) <= 2, qPrintable(QStringLiteral("frame %1: %2").arg(i).arg(level)));
            QVERIFY(level > last);
            last = level;
        }
        session.close();
        QSettings().remove(QStringLiteral("captures"));
    }

    void asSeenUsesTheGrabberAtOneSize() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseRecordingFolder(dir.path());
        c.setRecordedView(CaptureController::AsSeen);
        int calls = 0;
        c.setGrabber([&calls](CaptureController::GrabArea area, bool, std::function<void(const QImage&)> done) {
            QVERIFY(area == CaptureController::Screen);  // As seen: the whole live screen (the window resized half way)
            QImage img(calls++ < 10 ? QSize(40, 30) : QSize(80, 64), QImage::Format_RGB888);
            img.fill(Qt::green);
            done(img);
        });
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.toggleRecording();
        QTest::qWait(1500);
        c.toggleRecording();
        QVERIFY(calls > 10);
        const VideoInfo v = readVideo(dir.filePath(filesLike(dir.path(), QStringLiteral("Recording_*.avi")).first()));
        QVERIFY(v.frames > 10);
        QCOMPARE(v.firstSize, QSize(40, 30));
        QCOMPARE(v.lastSize, QSize(40, 30));  // one frame size for the whole file
        session.close();
        QSettings().clear();
    }

    void cameraLossClosesTheFiles() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseRecordingFolder(dir.path());
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.toggleRecording();
        QTest::qWait(400);
        QVERIFY(QMetaObject::invokeMethod(&session, "cameraError", Q_ARG(QString, QStringLiteral("Connection To The Thermal Camera Was Lost!"))));
        QVERIFY(!c.recording());
        const VideoInfo v = readVideo(dir.filePath(filesLike(dir.path(), QStringLiteral("Recording_*.avi")).first()));
        QVERIFY(v.frames > 0);  // closed and readable
        c.toggleRecording();    // and a new recording can start
        QVERIFY(c.recording());
        c.toggleRecording();
        session.close();
        QSettings().clear();
    }
    void screenRecorderLaunches() {  // V: the original opened a Windows screen recorder
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QString program;
        QStringList arguments;
        bool result = true;
        c.setLauncherForTesting([&](const QString& p, const QStringList& a) {
            program = p;
            arguments = a;
            return result;
        });
#ifdef Q_OS_WIN
        QCOMPARE(c.screenRecorders(), QStringList({QStringLiteral("Snipping Tool"), QStringLiteral("Screen Recorder for Windows 11")}));
        c.openScreenRecorder();
        QCOMPARE(program, QStringLiteral("explorer.exe"));  // no console window (the original's was hidden)
        QCOMPARE(arguments, QStringList({QStringLiteral("shell:AppsFolder\\Microsoft.ScreenSketch_8wekyb3d8bbwe!App")}));
#else
        c.setScreenRecordersForTesting({QStringLiteral("Spectacle")});
        c.openScreenRecorder();
        QCOMPARE(program, QStringLiteral("spectacle"));
        QCOMPARE(arguments, QStringList({QStringLiteral("--record"), QStringLiteral("region")}));
#endif
        QCOMPARE(texts(log).last(), QStringLiteral("Opening Video Capturing Program..."));
        result = false;
        c.openScreenRecorder();
        QCOMPARE(texts(log).last(), QStringLiteral("Could Not Open The Selected Capturing Program!"));
    }

#ifndef Q_OS_WIN
    void noScreenRecorderNamesTheShortcut() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        int launched = 0;
        c.setLauncherForTesting([&](const QString&, const QStringList&) { return ++launched > 0; });
        c.setScreenRecordersForTesting({});
        c.openScreenRecorder();
        QCOMPARE(launched, 0);
        QVERIFY2(texts(log).last().contains(QStringLiteral("Ctrl+Shift+Alt+R")), qPrintable(texts(log).last()));
    }
#endif
    // Final review fixes (2026-12-13).
    void recordingDecimatesAsTheOriginal() {  // every ceil(25 / rate)-th frame: 10 fps writes every 3rd frame
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseRecordingFolder(dir.path());
        c.setRecordingFps(10);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        const auto before = session.framesProcessed();
        c.toggleRecording();
        QTest::qWait(2000);
        c.toggleRecording();
        const auto seen = session.framesProcessed() - before;
        const VideoInfo v = readVideo(dir.filePath(filesLike(dir.path(), QStringLiteral("Recording_*.avi")).first()));
        QVERIFY2(std::abs(double(v.frames) - double(seen) / 3.0) <= 2.0, qPrintable(QStringLiteral("%1 of %2").arg(v.frames).arg(seen)));
        session.close();
        QSettings().clear();
    }

    void recordingSettingsAreLockedAtStart() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseRecordingFolder(dir.path());
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        const auto before = session.framesProcessed();
        c.toggleRecording();
        c.setRecordingFps(5);  // mid-recording: applies to the next recording, as the original read it at start
        c.setRecordedView(CaptureController::AsSeen);
        QTest::qWait(1000);
        c.toggleRecording();
        const auto seen = session.framesProcessed() - before;
        const VideoInfo v = readVideo(dir.filePath(filesLike(dir.path(), QStringLiteral("Recording_*.avi")).first()));
        QVERIFY2(double(v.frames) >= double(seen) - 3.0, qPrintable(QStringLiteral("%1 of %2").arg(v.frames).arg(seen)));
        QCOMPARE(v.firstSize, QSize(512, 384));  // still the clean picture (Ultra Resolution: 2x)
        QCOMPARE(c.recordingFps(), 5);           // kept for the next one
        session.close();
        QSettings().clear();
    }

#ifndef Q_OS_WIN
    void readOnlyFolderDoesNotStart() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        QVERIFY(QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        if (QFileInfo(dir.path()).isWritable()) QSKIP("the folder is still writable (running as root)");
        c.chooseRecordingFolder(dir.path());
        c.setRawRecording(false);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.toggleRecording();
        QVERIFY(!c.recording());
        QVERIFY(texts(log).contains(QStringLiteral("Could Not Start The Video Recording In The Recording Path Location!")));
        QVERIFY(!texts(log).contains(QStringLiteral("Video Recording Has Started.")));
        QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        session.close();
        QSettings().clear();
    }
#endif

    void foldersWithNonAsciiNames() {  // e.g. C:\Users\Søren\Desktop on Windows
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir root;
        const QString dir = root.filePath(QStringLiteral("Søren José"));
        QVERIFY(QDir().mkpath(dir));
        c.chooseRecordingFolder(dir);
        c.chooseSnapshotFolder(dir);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.toggleRecording();
        QTest::qWait(300);
        c.toggleRecording();
        c.saveTemperatures();
        QTRY_COMPARE(filesLike(dir, QStringLiteral("FrameTempData_*.txt")).size(), 1);
        QCOMPARE(filesLike(dir, QStringLiteral("Recording_*.avi")).size(), 1);
        QCOMPARE(filesLike(dir, QStringLiteral("RAWRecording_*.avi")).size(), 1);
        session.close();
        QSettings().clear();
    }

    void asSeenFallsBackWhenTheLiveScreenIsHidden() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseRecordingFolder(dir.path());
        c.setRecordedView(CaptureController::AsSeen);
        c.setGrabber([](CaptureController::GrabArea, bool, std::function<void(const QImage&)> done) { done(QImage()); });  // never shown
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.toggleRecording();
        QTest::qWait(600);
        c.toggleRecording();
        const VideoInfo v = readVideo(dir.filePath(filesLike(dir.path(), QStringLiteral("Recording_*.avi")).value(0)));
        QVERIFY(v.frames > 5);                   // the clean picture instead
        QCOMPARE(v.firstSize, QSize(512, 384));
        QVERIFY(texts(log).join('\n').contains(QStringLiteral("As Seen")));  // told once
        session.close();
        QSettings().clear();
    }

    void asSeenRepeatsTheLastFrameWhileHidden() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseRecordingFolder(dir.path());
        c.setRecordedView(CaptureController::AsSeen);
        int calls = 0;
        c.setGrabber([&calls](CaptureController::GrabArea, bool, std::function<void(const QImage&)> done) {
            QImage img(40, 30, QImage::Format_RGB888);
            img.fill(Qt::green);
            done(calls++ < 5 ? img : QImage());  // the user opens Settings after a few frames
        });
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        const auto before = session.framesProcessed();
        c.toggleRecording();
        QTest::qWait(1000);
        c.toggleRecording();
        const auto seen = session.framesProcessed() - before;
        const VideoInfo v = readVideo(dir.filePath(filesLike(dir.path(), QStringLiteral("Recording_*.avi")).first()));
        QVERIFY2(double(v.frames) >= double(seen) - 4.0, qPrintable(QStringLiteral("%1 of %2").arg(v.frames).arg(seen)));  // timing kept
        QCOMPARE(v.lastSize, QSize(40, 30));
        QCOMPARE(texts(log).filter(QStringLiteral("As Seen")).size(), 1);  // told once
        session.close();
        QSettings().clear();
    }

    void pendingTemperaturesEndWithTheCamera() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseSnapshotFolder(dir.path());
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.saveTemperatures();
        session.close();  // before the next frame
        QVERIFY(openSynthetic(session));
        QTest::qWait(400);
        QVERIFY(filesLike(dir.path(), QStringLiteral("FrameTempData_*.txt")).isEmpty());
        session.close();
        QSettings().clear();
    }

    void recClockRunsWhileStopped() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseRecordingFolder(dir.path());
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.toggleRecording();
        session.setRunning(false);  // no frames
        QSignalSpy progress(&c, &CaptureController::recordingProgress);
        QTest::qWait(1300);
        QVERIFY(progress.size() >= 1);  // the REC time keeps counting
        c.toggleRecording();
        session.close();
        QSettings().clear();
    }

    void screenRecorderRememberedByName() {
        LiveSession session;
        StatusLog log;
        {
            CaptureController c(&session, &log);
            c.setScreenRecordersForTesting({QStringLiteral("Kooha"), QStringLiteral("Spectacle")});
            c.setScreenRecorder(1);
        }
        CaptureController again(&session, &log);
        again.setScreenRecordersForTesting({QStringLiteral("OBS Studio"), QStringLiteral("Spectacle")});  // Kooha gone, OBS added
        QCOMPARE(again.screenRecorder(), 1);  // still Spectacle
        QSettings().clear();
    }
    // The Captures screen's list (playback design 2026-12-13).
    void capturesListByKindNewestFirst() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseSnapshotFolder(dir.path());
        c.chooseRecordingFolder(dir.path());
        const QStringList names = {QStringLiteral("SnapShot_1.png"), QStringLiteral("SnapShotRAW_1.png"), QStringLiteral("Recording_1.avi"),
                                   QStringLiteral("RAWRecording_1.avi"), QStringLiteral("FrameTempData_1.txt"), QStringLiteral("notes.txt")};
        const QDateTime base = QDateTime::currentDateTime().addSecs(-100);
        for (int i = 0; i < names.size(); i++) {
            QFile f(dir.filePath(names[i]));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
            f.close();
            QVERIFY(f.open(QIODevice::ReadWrite));
            QVERIFY(f.setFileTime(base.addSecs(i * 10), QFileDevice::FileModificationTime));
        }
        CapturesModel model(&c);
        model.refresh();
        QCOMPARE(model.rowCount(), 5);  // notes.txt is not a capture
        auto kind = [&](int row) { return model.data(model.index(row), CapturesModel::KindRole).toString(); };
        auto name = [&](int row) { return model.data(model.index(row), CapturesModel::NameRole).toString(); };
        QCOMPARE(name(0), QStringLiteral("FrameTempData_1.txt"));  // the newest first
        QCOMPARE(kind(0), QStringLiteral("temperatures"));
        QCOMPARE(kind(1), QStringLiteral("rawRecording"));
        QCOMPARE(kind(2), QStringLiteral("recording"));
        QCOMPARE(kind(3), QStringLiteral("rawSnapshot"));
        QCOMPARE(kind(4), QStringLiteral("snapshot"));
        QVERIFY(model.data(model.index(1), CapturesModel::RawRole).toBool());
        QVERIFY(!model.data(model.index(2), CapturesModel::RawRole).toBool());
        QCOMPARE(model.data(model.index(0), CapturesModel::PathRole).toString(), dir.filePath(QStringLiteral("FrameTempData_1.txt")));
        QSettings().clear();
    }

    void capturesListCopesWithMissingFolders() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        c.chooseSnapshotFolder(QStringLiteral("/nonexistent/snapshots"));
        c.chooseRecordingFolder(QStringLiteral("/nonexistent/recordings"));
        CapturesModel model(&c);
        model.refresh();
        QCOMPARE(model.rowCount(), 0);
        QSettings().clear();
    }

    void capturesListRefreshesAfterASave() {
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseSnapshotFolder(dir.path());
        c.chooseRecordingFolder(dir.path());  // not the default (the real Desktop), whatever is saved there
        c.setGrabber(fakeGrabber());
        CapturesModel model(&c);
        model.refresh();
        QCOMPARE(model.rowCount(), 0);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.snapshot();
        QTRY_COMPARE(model.rowCount(), 2);  // the snapshot and its RAW snapshot, without a manual refresh
        session.close();
        QSettings().clear();
    }

    void snapshotOffTheLiveScreen() {  // an alarm or a periodic trigger fires while Settings is open
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseSnapshotFolder(dir.path());
        c.setGrabber([](CaptureController::GrabArea, bool, std::function<void(const QImage&)> done) { done(QImage()); });
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        c.snapshot();
        QTRY_COMPARE(filesLike(dir.path(), QStringLiteral("SnapShot_*.png")).size(), 1);
        QCOMPARE(QImage(dir.filePath(filesLike(dir.path(), QStringLiteral("SnapShot_*.png")).first())).size(), QSize(256, 192));  // the picture
        QVERIFY(texts(log).contains(QStringLiteral("Snapshot Has Been Saved To Path Location.")));
        session.close();
    }

    void savesAnImageAsASnapshot() {  // RMH_ThermalViewer_SaveSurfacePlotSnapshot (the 3D surface panel)
        LiveSession session;
        StatusLog log;
        CaptureController c(&session, &log);
        QTemporaryDir dir;
        c.chooseSnapshotFolder(dir.path());
        QImage img(40, 30, QImage::Format_RGB32);
        img.fill(Qt::red);
        c.saveSnapshotImage(img);
        QCOMPARE(filesLike(dir.path(), QStringLiteral("SnapShot_*.png")).size(), 1);
        QCOMPARE(texts(log).last(), QStringLiteral("Snapshot Has Been Saved To Path Location."));
        c.saveSnapshotImage(QImage());
        QCOMPARE(texts(log).last(), QStringLiteral("Could Not Save The Snapshot To Path Location!"));
    }
};

QTEST_MAIN(TestCaptures)
#include "test_captures.moc"

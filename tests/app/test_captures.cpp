// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Snapshots, full-frame temperatures and recording (captures design 2026-12-12): CaptureController on the synthetic P2.
#include <memory>

#include <QCoreApplication>
#include <QDir>
#include <QImage>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include "capture_controller.h"
#include "ircam/avi.h"
#include "ircam/camera/synthetic_backend.h"
#include "ircam/raw_recording.h"
#include "ircam/snapshot.h"
#include "live_session.h"
#include "status_log.h"

using ircam::app::CaptureController;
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
    return [calls, lastWithBar](bool withBar, std::function<void(const QImage&)> done) {
        if (calls) ++*calls;
        if (lastWithBar) *lastWithBar = withBar;
        QImage img(withBar ? 30 : 20, 10, QImage::Format_RGB888);
        img.fill(Qt::red);
        done(img);
    };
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
};

QTEST_MAIN(TestCaptures)
#include "test_captures.moc"

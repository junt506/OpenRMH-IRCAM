// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The UI-neutral objects both interfaces share: LiveSession (camera -> frames), and later StatusLog, SourceCatalog and
// ToolController.
#include <memory>

#include <QSignalSpy>
#include <QTest>

#include "ircam/camera/replay_backend.h"
#include "ircam/camera/synthetic_backend.h"
#include "ircam/cameras.h"
#include "live_session.h"
#include "source_catalog.h"
#include "status_log.h"

using ircam::app::LiveSession;
using ircam::app::SourceCatalog;

namespace {

bool openSynthetic(LiveSession& s) {
    ircam::cam::SyntheticP2Backend::Options o;
    o.realtime = true;
    auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
    const auto device = backend->enumerate().front();
    QString error;
    const bool ok = s.open(std::move(backend), device, &error);
    if (!ok) qWarning("%s", qPrintable(error));
    return ok;
}

}  // namespace

class TestLiveSession : public QObject {
    Q_OBJECT
private slots:
    void framesFlowAndStopWhenStopped() {
        LiveSession s;
        s.settings().sharpening = false;
        QVERIFY(openSynthetic(s));
        QVERIFY(s.isOpen());
        QVERIFY(s.running());
        QTRY_VERIFY_WITH_TIMEOUT(s.framesProcessed() >= 2, 5000);
        QVERIFY(s.lastFrame());
        QVERIFY(s.pipeline());
        s.setRunning(false);
        QTest::qWait(50);  // a frame may be in flight
        const auto stopped = s.framesProcessed();
        QTest::qWait(200);
        QCOMPARE(s.framesProcessed(), stopped);
        s.close();
        QVERIFY(!s.isOpen());
    }

    void singleTriggerTakesExactlyOneFrame() {
        LiveSession s;
        QVERIFY(openSynthetic(s));
        QTRY_VERIFY_WITH_TIMEOUT(s.framesProcessed() >= 1, 5000);
        s.setRunning(false);
        QTest::qWait(50);
        const auto before = s.framesProcessed();
        s.triggerSingleFrame();
        QVERIFY(s.singleFramePending());
        QTRY_COMPARE_WITH_TIMEOUT(s.framesProcessed(), before + 1, 3000);
        QTest::qWait(200);
        QCOMPARE(s.framesProcessed(), before + 1);
        QVERIFY(!s.singleFramePending());
        QVERIFY(!s.running());
    }

    void unitChangeIsReportedThroughStateChanged() {
        LiveSession s;
        QSignalSpy spy(&s, &LiveSession::stateChanged);
        s.setUnit(QStringLiteral("°F"), 1.8f, 32.0f);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(s.unit(), QStringLiteral("°F"));
        QCOMPARE(s.settings().unitScale, 1.8f);
        QCOMPARE(s.settings().unitOffset, 32.0f);
        s.setRunning(true);
        QVERIFY(spy.count() >= 2);
    }

    void lostCameraEmitsErrorAndKeepsLastFrame() {
        // A replay that does not loop runs out, as an unplugged camera stops delivering.
        const std::string file = IRCAM_FIXTURE_DIR "/thermal-master-p2/2026-12-09-room-hc1/snapshot.png";
        ircam::cam::ReplayBackend::Options o;
        o.loop = false;
        LiveSession s;
        QSignalSpy errors(&s, &LiveSession::cameraError);
        {
            auto backend = std::make_unique<ircam::cam::ReplayBackend>(std::vector<std::string>{file}, o);
            const auto devices = backend->enumerate();
            QVERIFY(!devices.empty());
            QString error;
            // A replayed file names no camera model; it is a P2 capture.
            QVERIFY2(s.open(std::move(backend), devices.front(), &error, ircam::kThermalMasterP2), qPrintable(error));
        }
        QTRY_VERIFY_WITH_TIMEOUT(s.framesProcessed() >= 1, 5000);
        QTest::qWait(300);
        const auto count = s.framesProcessed();
        QTest::qWait(300);
        QCOMPARE(s.framesProcessed(), count);  // stopped delivering, no crash
        // The watchdog reports it with the legacy message.
        QTRY_VERIFY_WITH_TIMEOUT(errors.count() == 1, LiveSession::kLostAfterMs + 1500);
        QCOMPARE(errors.front().front().toString(), QStringLiteral("Connection To The Thermal Camera Was Lost!"));
        QVERIFY(s.lastFrame());                                       // the last image stays
        s.close();
        // Reconnecting works.
        QVERIFY(openSynthetic(s));
        const auto after = s.framesProcessed();
        QTRY_VERIFY_WITH_TIMEOUT(s.framesProcessed() > after, 5000);
        s.close();
    }

    void statusLogKeepsTheLegacy35LineRule() {
        ircam::app::StatusLog log;
        QSignalSpy written(&log, &ircam::app::StatusLog::lineWritten);
        QSignalSpy cleared(&log, &ircam::app::StatusLog::cleared);
        for (int i = 1; i <= 34; i++) log.writeLine("line " + std::to_string(i), ircam::StatusType::Normal);
        QCOMPARE(log.lineCount(), 34);
        QCOMPARE(log.lines().size(), 34);
        QCOMPARE(log.lines().front().text, QStringLiteral("line 1"));
        log.writeLine("line 35", ircam::StatusType::Error);  // the counter reaches 35: cleared, then written
        QCOMPARE(cleared.count(), 1);
        QCOMPARE(log.lines().size(), 1);
        QCOMPARE(log.lines().front().text, QStringLiteral("line 35"));
        QCOMPARE(log.lines().front().type, ircam::StatusType::Error);
        QCOMPARE(log.lineCount(), 0);
        log.writeLine("line 36", ircam::StatusType::Success);
        QCOMPARE(log.lineCount(), 1);
        QCOMPARE(written.count(), 36);
        QCOMPARE(written.back().at(0).toString(), QStringLiteral("line 36"));
        QCOMPARE(ircam::app::StatusLog::colour(ircam::StatusType::Success), QColor(0, 255, 0));
        QCOMPARE(ircam::app::StatusLog::colour(ircam::StatusType::Warning), QColor(Qt::yellow));
        QCOMPARE(ircam::app::StatusLog::colour(ircam::StatusType::Error), QColor(Qt::red));
        QCOMPARE(ircam::app::StatusLog::colour(ircam::StatusType::Normal), QColor(Qt::white));
    }

    void catalogConnectsSyntheticAndReports() {
        SourceCatalog catalog;
        catalog.refresh();
        QCOMPARE(catalog.keys().front(), QStringLiteral("synthetic"));
        QCOMPARE(catalog.names().size(), catalog.keys().size());
        LiveSession s;
        ircam::app::StatusLog log;
        QString error;
        QVERIFY2(catalog.connect(0, s, log, &error), qPrintable(error));
        QVERIFY(s.isOpen());
        QCOMPARE(log.lines().back().text, QStringLiteral("Thermal Camera Is Connected And Ready."));
        QCOMPARE(log.lines().back().type, ircam::StatusType::Success);
        s.close();
    }

    void catalogReportsMissingDevice() {
        SourceCatalog catalog;
        catalog.addForTest(QStringLiteral("gone"), QStringLiteral("v4l2:does-not-exist"));
        LiveSession s;
        ircam::app::StatusLog log;
        QString error;
        QVERIFY(!catalog.connect(catalog.keys().size() - 1, s, log, &error));
        QCOMPARE(error, QStringLiteral("Error: Could Not Connect To The Selected Thermal Camera!"));
        QVERIFY(!s.isOpen());
    }

    void catalogOpensARawFile() {
        SourceCatalog catalog;
        catalog.setOpenedFile(QStringLiteral(IRCAM_FIXTURE_DIR "/thermal-master-p2/2026-12-09-room-hc1/snapshot.png"));
        catalog.refresh();
        QVERIFY(catalog.keys().back().startsWith(QStringLiteral("file:")));
        LiveSession s;
        ircam::app::StatusLog log;
        QString error;
        QVERIFY2(catalog.connect(catalog.keys().size() - 1, s, log, &error), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(s.framesProcessed() >= 1, 5000);
        s.close();
    }

    void trackingFlagsLiveInTheSession() {
        LiveSession s;
        QVERIFY(!s.tracking().maximum && !s.tracking().minimum && !s.tracking().centre);
        s.tracking().maximum = true;
        QVERIFY(s.tracking().maximum);
    }
};

QTEST_MAIN(TestLiveSession)
#include "test_live_session.moc"

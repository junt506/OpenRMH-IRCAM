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

using ircam::app::LiveSession;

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

    void trackingFlagsLiveInTheSession() {
        LiveSession s;
        QVERIFY(!s.tracking().maximum && !s.tracking().minimum && !s.tracking().centre);
        s.tracking().maximum = true;
        QVERIFY(s.tracking().maximum);
    }
};

QTEST_MAIN(TestLiveSession)
#include "test_live_session.moc"

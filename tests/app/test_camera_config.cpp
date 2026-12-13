// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Thermal Camera Configuration and the Emissivity table (camera-config design 2026-12-13), on the synthetic P2.
#include <cmath>
#include <memory>

#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "ircam/live_pipeline.h"
#include "live_session.h"
#include "status_log.h"

using ircam::app::CameraConfig;
using ircam::app::LiveSession;
using ircam::app::StatusLog;

namespace {

bool openSynthetic(LiveSession& session) {
    ircam::cam::SyntheticP2Backend::Options o;
    o.realtime = true;
    auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
    const auto device = backend->enumerate().front();
    if (!session.open(std::move(backend), device)) return false;
    return QTest::qWaitFor([&] { return session.framesProcessed() >= 3; }, 5000);
}

}  // namespace

class TestCameraConfig : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void init() { QSettings().clear(); }

    // Task 1: LiveSession::applyCameraConfig (RMH_ThermalViewer_SetCameraConfigParameters).
    void applyChangesTheTemperatures() {
        LiveSession session;
        QVERIFY(!session.applyCameraConfig(CameraConfig{}));  // no camera
        QCOMPARE(session.cameraConfig().emissivity, 0.98f);   // the defaults without a camera
        QVERIFY(openSynthetic(session));
        const CameraConfig before = session.cameraConfig();
        QCOMPARE(before.emissivity, 0.98f);
        QCOMPARE(before.ambientC, 25.1f);
        const double max098 = session.lastFrame()->maximum;
        const auto* cam = session.pipeline()->camera();
        const double factor098 = cam->ObjectEnvirTempCorrectionFactor, offset098 = cam->ObjectEnvirTempCorrectionOffset;
        CameraConfig c = before;
        c.emissivity = 0.5f;
        QSignalSpy changed(&session, &LiveSession::cameraConfigChanged);
        QVERIFY(session.applyCameraConfig(c));
        QCOMPARE(changed.size(), 1);
        QCOMPARE(session.cameraConfig().emissivity, 0.5f);
        const auto n = session.framesProcessed();
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= n + 3, 3000);
        // The original's pool 2/4/5 correction (RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable,
        // _ReadPixelTemperature): T = Tmeasured * factor + offset, regenerated with the new emissivity.
        QVERIFY(cam->ObjectEnvirTempCorrectionOffset != offset098);
        const double expected = (max098 - offset098) / factor098 * cam->ObjectEnvirTempCorrectionFactor + cam->ObjectEnvirTempCorrectionOffset;
        QVERIFY2(std::abs(session.lastFrame()->maximum - expected) < 0.5,
                 qPrintable(QStringLiteral("%1 vs %2").arg(session.lastFrame()->maximum).arg(expected)));
        session.close();
    }

    void applyWhileStoppedUsesTheLastFrame() {
        LiveSession session;
        QVERIFY(openSynthetic(session));
        session.setRunning(false);
        QTest::qWait(100);
        const double max098 = session.lastFrame()->maximum;
        CameraConfig c = session.cameraConfig();
        c.emissivity = 0.5f;
        QVERIFY(session.applyCameraConfig(c));
        const auto n = session.framesProcessed();
        session.triggerSingleFrame();
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() > n, 3000);
        QVERIFY(std::abs(session.lastFrame()->maximum - max098) > 5.0);  // the single frame used the new table
        session.close();
    }
};

QTEST_MAIN(TestCameraConfig)
#include "test_camera_config.moc"

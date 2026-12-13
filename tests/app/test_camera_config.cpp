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
#include "camera_config_model.h"
#include "live_session.h"
#include "status_log.h"

using ircam::app::CameraConfig;
using ircam::app::CameraConfigModel;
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

QStringList texts(const StatusLog& log) {
    QStringList out;
    for (const auto& l : log.lines()) out << l.text;
    return out;
}

void toFahrenheit(LiveSession& s) { s.setUnit(QStringLiteral("°F"), 1.8f, 32.0f); }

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

    // Task 2: CameraConfigModel (ThermalCameraGUI's Thermal Camera Configuration).
    void defaultsRangesAndLabels() {
        LiveSession session;
        StatusLog log;
        CameraConfigModel m(&session, &log);
        QVERIFY(!m.enabled());  // RMH_ThermalViewer_EnableCameraConfigurationControls: only while connected
        QCOMPARE(m.correction(), 0.0);
        QCOMPARE(m.ambient(), 25.1);
        QCOMPARE(m.reflected(), 25.1);
        QCOMPARE(m.humidity(), 0.45);
        QCOMPARE(m.emissivity(), 0.98);
        QCOMPARE(m.distance(), 1.0);
        QCOMPARE(m.temperatureMin(), -20.0);
        QCOMPARE(m.temperatureMax(), 85.0);
        m.setEmissivity(0.001);
        QCOMPARE(m.emissivity(), 0.005);
        m.setEmissivity(3);
        QCOMPARE(m.emissivity(), 1.0);
        m.setHumidity(-1);
        QCOMPARE(m.humidity(), 0.0);
        m.setDistance(500);
        QCOMPARE(m.distance(), 100.0);
        m.setCorrection(-5000);
        QCOMPARE(m.correction(), -1000.0);
        m.setAmbient(200);
        QCOMPARE(m.ambient(), 85.0);
        toFahrenheit(session);
        QCOMPARE(m.unit(), QStringLiteral("°F"));
        QVERIFY(std::abs(m.temperatureMin() - -4.0) < 1e-4);
        QVERIFY(std::abs(m.temperatureMax() - 185.0) < 1e-4);
    }

    void setAppliesWithTheMessage() {
        LiveSession session;
        StatusLog log;
        CameraConfigModel m(&session, &log);
        QVERIFY(openSynthetic(session));
        QVERIFY(m.enabled());
        toFahrenheit(session);
        m.setAmbient(77);  // °F
        m.setEmissivity(0.9);
        m.set();
        QCOMPARE(texts(log).last(), QStringLiteral("New Thermal Camera Configuration Has Been Set."));
        QVERIFY(std::abs(session.cameraConfig().ambientC - 0.55556f * (77.0f - 32.0f)) < 1e-4f);  // the original's 0.55556
        QCOMPARE(session.cameraConfig().emissivity, 0.9f);
        session.close();
        QVERIFY(!m.enabled());
    }

    void unitChangeKeepsEachValue() {  // D35: the original swapped ambient and reflected here
        LiveSession session;
        StatusLog log;
        CameraConfigModel m(&session, &log);
        QVERIFY(openSynthetic(session));
        m.setAmbient(30);
        m.setReflected(20);
        m.set();
        toFahrenheit(session);
        QVERIFY(std::abs(m.ambient() - 86.0) < 1e-3);
        QVERIFY(std::abs(m.reflected() - 68.0) < 1e-3);
        session.setUnit(QStringLiteral("K"), 1.0f, 273.15f);
        QVERIFY(std::abs(m.ambient() - 303.15) < 1e-3);
        session.close();
    }

    void recoverAndRead() {
        LiveSession session;
        StatusLog log;
        CameraConfigModel m(&session, &log);
        QVERIFY(openSynthetic(session));
        m.setEmissivity(0.7);
        m.set();
        m.setEmissivity(0.6);  // not applied
        m.recoverDefaults();  // the boxes only
        QCOMPARE(m.emissivity(), 0.98);
        QCOMPARE(session.cameraConfig().emissivity, 0.7f);
        m.setDistance(50);
        m.read();  // the camera's configuration: the P2 (pool 4) reports the defaults
        QCOMPARE(m.distance(), 1.0);
        QCOMPARE(m.emissivity(), 0.98);
        session.close();
    }

    void loadMaterialAsTheOriginal() {  // RMH_ThermalViewer_LoadEmissivisyTableValueToThermalCamera
        LiveSession session;
        StatusLog log;
        CameraConfigModel m(&session, &log);
        QCOMPARE(m.materials().size(), 77);
        QCOMPARE(m.materials()[0].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Camera Default"));
        QVERIFY(openSynthetic(session));
        const QVariantMap row = m.materials()[5].toMap();
        const qsizetype before = texts(log).size();
        m.loadMaterial(5);
        QCOMPARE(m.emissivity(), row.value(QStringLiteral("value")).toDouble());
        QCOMPARE(session.cameraConfig().emissivity, float(row.value(QStringLiteral("value")).toDouble()));
        const QStringList t = texts(log).mid(before);
        QCOMPARE(t.size(), 4);
        QCOMPARE(t[0], QStringLiteral("New Thermal Camera Configuration Has Been Set."));
        QCOMPARE(t[1], QStringLiteral("Material Sellected: ") + row.value(QStringLiteral("name")).toString());
        QCOMPARE(t[2], QStringLiteral("Material Emissivity: ") + QString::number(row.value(QStringLiteral("value")).toDouble(), 'f', 2));
        QCOMPARE(t[3], QStringLiteral("New Emissivity Value Has Been Set!"));
        m.loadMaterial(999);  // out of the table: nothing, as the original's index checks
        QCOMPARE(texts(log).size(), before + 4);
        session.close();
    }
};

QTEST_MAIN(TestCameraConfig)
#include "test_camera_config.moc"

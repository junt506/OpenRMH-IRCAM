// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Thermal Camera Configuration and the Emissivity table (camera-config design 2026-12-13), on the synthetic P2.
#include <cmath>
#include <memory>

#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <RMH_AnalysisMode_Core.h>
#include <RMH_ThermalCameraSupport_Core.h>

#include "ircam/camera/synthetic_backend.h"
#include "ircam/live_pipeline.h"
#include "ircam/radiometry.h"
#include "ircam/raw_recording.h"
#include "ircam/text_format.h"
#include "source_catalog.h"
#include "camera_config_model.h"
#include "live_session.h"
#include "status_log.h"

using ircam::app::CameraConfig;
using ircam::app::CameraConfigModel;
using ircam::app::LiveSession;
using ircam::app::SourceCatalog;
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

// A P2 RAW recording whose metadata holds ε 0.80, ambient 21.5 °C, reflected 20 °C, humidity 45 (out of the box's
// 0..1 range) and distance 2 (as tests/app/test_playback.cpp).
QString writeRecording(const QTemporaryDir& dir) {
    const QString path = dir.filePath(QStringLiteral("RAWRecording_config.avi"));
    ircam::RawRecordingWriter writer;
    if (!writer.open(path.toStdString(), 256, 386, 10)) return {};
    for (std::uint64_t f = 0; f < 3; f++) {
        auto buf = ircam::cam::SyntheticP2Backend::makeFrame(f * 10);
        buf.resize(256u * 387 * 3, 0);
        RMH_AnalysisMode_AddIDAndMetaDataToFrameArray(256, 386, buf.data(), 4, 194, 0, 194, 0.0f, 21.5f, 20.0f, 45.0f, 0.80f, 2);
        writer.write(buf);
    }
    writer.close();
    return path;
}

}  // namespace

class TestCameraConfig : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("ircam-tests"));  // QSettings on Windows needs one
        QCoreApplication::setApplicationName(QStringLiteral("camera-config"));
    }
    void init() { QSettings().clear(); }

    // Task 1: LiveSession::applyCameraConfig (RMH_ThermalViewer_SetCameraConfigParameters).
    void applyChangesTheTemperatures() {
        LiveSession session;
        session.setRadiometricModel(false);  // the original's formula (ADR-045; the physical model: the next test)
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

    // ADR-045, the viewer's default: a lower emissivity reads a warm target HOTTER (the original's formula read the
    // same synthetic hot spot at 9.5 C, below the firmware's own value; physically it is 42.4 C).
    // Review of ADR-045: tenths of a metre only reach the physical model; the original's formula keeps its 1 m floor.
    void distanceBelowOneMetreOnlyForThePhysicalModel() {
        LiveSession session;
        StatusLog log;
        CameraConfigModel m(&session, &log);
        QVERIFY(openSynthetic(session));
        session.setRadiometricModel(false);
        m.setDistance(0.3);
        QCOMPARE(m.distance(), 1.0);
        session.setRadiometricModel(true);
        m.setDistance(0.3);
        QCOMPARE(m.distance(), 0.3);
        session.close();
    }

    void applyChangesTheTemperaturesPhysically() {
        LiveSession session;
        session.setRadiometricModel(true);  // the viewfinder's default
        QVERIFY(openSynthetic(session));
        const auto* cam = session.pipeline()->camera();
        const double max098 = session.lastFrame()->maximum;
        CameraConfig c = session.cameraConfig();
        c.emissivity = 0.5f;
        QVERIFY(session.applyCameraConfig(c));
        const auto n = session.framesProcessed();
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= n + 3, 3000);
        const double firmware = cam->Tmax_Tmp_Raw / 64.0 - 273.15;
        QVERIFY(firmware > 30.0);  // a warm spot, well above the 25.1 C reflected temperature
        QVERIFY(session.lastFrame()->maximum > max098 + 5.0);
        ircam::radiometry::Scene scene;
        scene.emissivity = 0.5;
        scene.reflectedC = cam->ReflectedTemperatureSetting;
        scene.ambientC = cam->AmbientTemperatureSetting;
        scene.humidity = cam->HumiditySetting;
        scene.distanceMetres = cam->DistanceSetting;
        const double expected = ircam::radiometry::objectKelvin(ircam::radiometry::defaultBand(), scene, cam->Tmax_Tmp_Raw / 64.0) - 273.15;
        QVERIFY2(std::abs(session.lastFrame()->maximum - expected) < 1e-6,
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

    // Final review fixes (2026-12-13).
    void connectAndReadWriteTheOriginalMessages() {  // _InitialConnectionEvents_Pool4, _ReadAndDisplayCameraConfigParameters
        LiveSession session;
        StatusLog log;
        CameraConfigModel m(&session, &log);
        m.read();
        QVERIFY(!texts(log).isEmpty());
        QCOMPARE(texts(log).last(), QStringLiteral("Please Connect To A Thermal Camera Before Reading The Configuration!"));
        const qsizetype before = texts(log).size();
        QVERIFY(openSynthetic(session));
        const QStringList t = texts(log).mid(before);
        const QStringList expected = {QStringLiteral("Reading The Thermal Camera Temperature Configuration..."),
                                      QStringLiteral("Thermal Camera Device Pool: Pool 4"),
                                      QStringLiteral("Temperature Correction: 0.00000"),
                                      QStringLiteral("Reflected Temperature: 25.10000"),
                                      QStringLiteral("Ambient Temperature 25.10000"),
                                      QStringLiteral("Humidity: 0.45000"),
                                      QStringLiteral("Emissivity: 0.98000"),
                                      QStringLiteral("Distance: 1.00000")};
        for (const QString& line : expected) QVERIFY2(t.contains(line), qPrintable(line));
        m.read();
        QCOMPARE(texts(log).last(), QStringLiteral("The Thermal Camera Configuration Has Been Read And Displayed."));
        session.close();
    }

    void readKeepsTheCorrection() {  // the original's READ never touches box 0
        LiveSession session;
        StatusLog log;
        CameraConfigModel m(&session, &log);
        QVERIFY(openSynthetic(session));
        m.setCorrection(2.0);
        m.set();
        m.read();
        QCOMPARE(m.correction(), 2.0);
        session.close();
    }

    void aRecordingShowsAndKeepsItsConfiguration() {  // RMH_ThermalViewer_ReadAndDisplayRAWVideoFileCameraConfigParameters
        QTemporaryDir dir;
        const QString path = writeRecording(dir);
        QVERIFY(!path.isEmpty());
        LiveSession session;
        StatusLog log;
        SourceCatalog sources;
        CameraConfigModel m(&session, &log);
        sources.setRecordingsStartPaused(true);
        QVERIFY(sources.openFile(path, &session, &log));
        QTRY_VERIFY_WITH_TIMEOUT(session.lastFrame() != nullptr, 3000);
        QVERIFY(texts(log).contains(QStringLiteral("The Thermal Camera Configuration Has Been Read From The Video File And Displayed In The Settings Menu")));
        QCOMPARE(m.emissivity(), 0.8);
        QCOMPARE(m.ambient(), 21.5);
        QCOMPARE(m.reflected(), 20.0);
        QCOMPARE(m.distance(), 2.0);
        QCOMPARE(m.humidity(), 0.45);  // 45 is out of the box's range: the default, as ChangeNumber
        m.read();  // a recording: its own configuration again, not the P2's defaults
        QCOMPARE(m.emissivity(), 0.8);
        QCOMPARE(m.ambient(), 21.5);
        m.set();
        QCOMPARE(session.cameraConfig().humidity, 0.45f);  // what the box shows is what SET applies
        QCOMPARE(session.cameraConfig().emissivity, 0.8f);
        session.close();
    }

    void emissivityFollowsTheOriginalFormula() {  // RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable, pools 2/4/5
        LiveSession session;
        session.setRadiometricModel(false);
        QVERIFY(openSynthetic(session));
        const auto* cam = session.pipeline()->camera();
        const auto expectedOffset = [&](double e) {  // −[(1−ε)τ·Trefl + (1−τ)·Tamb + (1 − Tshutter/Tcore)·Tshutter] / (ε·τ)
            const double tau = RMH_IRThermalCamera_CalAtmosphericWaterVaporAttenuation(
                RMH_IRThermalCamera_CalAtmosphericWaterVaporContribution(cam->HumiditySetting, cam->AmbientTemperatureSetting), cam->DistanceSetting);
            return -((1.0 - e) * tau * cam->ReflectedTemperatureSetting + (1.0 - tau) * cam->AmbientTemperatureSetting +
                     (1.0 - cam->temp_shutter / cam->temp_core) * cam->temp_shutter) /
                   (e * tau);
        };
        QVERIFY(std::abs(cam->ObjectEnvirTempCorrectionOffset - expectedOffset(0.98)) < 1e-6);
        CameraConfig c = session.cameraConfig();
        c.emissivity = 0.5f;
        QVERIFY(session.applyCameraConfig(c));
        const auto n = session.framesProcessed();
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() > n + 1, 3000);
        QVERIFY(std::abs(cam->ObjectEnvirTempCorrectionOffset - expectedOffset(0.5)) < 1e-6);
        // The size of the original's shift with 25.1 °C reflected: about 24 °C lower at ε 0.5 than at 0.98.
        QVERIFY(expectedOffset(0.5) - expectedOffset(0.98) < -20.0);
        session.close();
    }
};

QTEST_MAIN(TestCameraConfig)
#include "test_camera_config.moc"

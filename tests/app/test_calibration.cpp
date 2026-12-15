// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Calibration, the temperature range and disconnect (calibration design 2026-12-14).
#include <cmath>
#include <memory>

#include <QSettings>
#include <QStandardPaths>
#include <QTest>

#include "calibration_controller.h"
#include "live_session.h"
#include "measurement_model.h"
#include "reading_sources.h"
#include "source_catalog.h"
#include "status_log.h"
#include "tool_controller.h"
#include "ircam/camera/synthetic_backend.h"
#include "ircam/cameras.h"

using ircam::app::CalibrationController;
using ircam::app::LiveSession;
using ircam::app::StatusLog;
using ircam::cam::ControlResult;

namespace {

// The synthetic stream with controls that are counted and answer as told.
class ControlBackend final : public ircam::cam::ICameraBackend {
public:
    explicit ControlBackend(ControlResult result) : result_(result) {
        ircam::cam::SyntheticP2Backend::Options o;
        o.realtime = true;
        inner_ = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
    }
    std::string_view name() const override { return "control"; }
    std::vector<ircam::cam::DeviceInfo> enumerate() override { return inner_->enumerate(); }
    bool open(const ircam::cam::DeviceInfo& d, std::string* e = nullptr) override { return inner_->open(d, e); }
    void close() override { inner_->close(); }
    bool isOpen() const override { return inner_->isOpen(); }
    ircam::cam::FrameFormat format() const override { return inner_->format(); }
    bool start(ircam::cam::FrameCallback cb, std::string* e = nullptr) override { return inner_->start(std::move(cb), e); }
    void stop() override { inner_->stop(); }
    ControlResult calibrate() override {
        (*calibrations)++;
        return result_;
    }
    ControlResult setRange(bool high) override {
        ranges->push_back(high);
        return result_;
    }
    std::shared_ptr<int> calibrations = std::make_shared<int>(0);
    std::shared_ptr<std::vector<bool>> ranges = std::make_shared<std::vector<bool>>();

private:
    ControlResult result_;
    std::unique_ptr<ircam::cam::SyntheticP2Backend> inner_;
};

struct Opened {
    std::shared_ptr<int> calibrations;
    std::shared_ptr<std::vector<bool>> ranges;
};

Opened open(LiveSession& s, int cameraIndex, ControlResult result = ControlResult::Ok) {
    auto b = std::make_unique<ControlBackend>(result);
    Opened o{b->calibrations, b->ranges};
    const auto device = b->enumerate().front();
    QString error;
    if (!s.open(std::move(b), device, &error, cameraIndex)) qWarning("%s", qPrintable(error));
    return o;
}

QStringList texts(const StatusLog& log) {
    QStringList out;
    for (const auto& l : log.lines()) out << l.text;
    return out;
}

const QString kNotSupported = QStringLiteral("This Function Is Not Supported For The Camera In This Version Of IRCAM Thermal Viewer");
constexpr int kT2SPlus = 6;   // pool 1, high range
constexpr int kT2L = 2;       // pool 1, no high range
constexpr int kP3 = 25;       // pool 5

}  // namespace

class TestCalibration : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("ircam-tests"));
        QCoreApplication::setApplicationName(QStringLiteral("calibration"));
    }

    void theP2IsNotSupported() {  // pools 2 and 4: the warning, nothing sent
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        const Opened o = open(s, ircam::kThermalMasterP2);
        QVERIFY(c.available());
        c.calibrate();
        QCOMPARE(log.lines().back().text, kNotSupported);
        QCOMPARE(log.lines().back().type, ircam::StatusType::Warning);
        c.toggleRange();
        QCOMPARE(log.lines().back().text, kNotSupported);
        QCOMPARE(*o.calibrations, 0);
        QVERIFY(o.ranges->empty());
        QVERIFY(!c.calibrating() && !c.highRange());
        s.close();
    }

    void poolOneCalibratesAndRebuildsTheTable() {  // RMH_IRThermalCamera_CalibrateThermalCamera, pool 1
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        const Opened o = open(s, kT2SPlus);
        QTRY_VERIFY_WITH_TIMEOUT(s.framesProcessed() >= 1, 5000);
        const int tables = s.tablesGenerated();
        c.calibrate();
        QCOMPARE(*o.calibrations, 1);
        QVERIFY(c.calibrating());  // the button's border lime while the shutter is closed
        QCOMPARE(log.lines().back().text, QStringLiteral("Thermal Camera Is Calibrating..."));
        c.calibrate();  // ignored while busy (the original's UI was blocked)
        QCOMPARE(*o.calibrations, 1);
        QTRY_VERIFY_WITH_TIMEOUT(!c.calibrating(), 2000);
        const QStringList t = texts(log);
        QVERIFY(t.contains(QStringLiteral("Thermal Camera Calibrating Finished.")));
        QCOMPARE(t.last(), QStringLiteral("Generated New Temperature Look-Up Tabel."));
        QTRY_VERIFY_WITH_TIMEOUT(s.tablesGenerated() > tables, 2000);  // from the next frame
        s.close();
    }

    void aBackendWithoutTheCommandSaysSo() {  // e.g. a UVC-zoom camera on V4L2 today
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        open(s, kT2SPlus, ControlResult::NotSupported);
        c.calibrate();
        QCOMPARE(log.lines().back().text, kNotSupported);
        QVERIFY(!c.calibrating());
        s.close();
    }

    void theP3UsesItsShutter() {  // pool 5: 500 + 850 ms
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        const Opened o = open(s, kP3);
        c.calibrate();
        QCOMPARE(*o.calibrations, 1);
        QVERIFY(c.calibrating());
        QTest::qWait(900);
        QVERIFY(c.calibrating());
        QTRY_VERIFY_WITH_TIMEOUT(!c.calibrating(), 2000);
        QCOMPARE(log.lines().back().text, QStringLiteral("Thermal Camera Calibrating Finished."));
        s.close();
        LiveSession s2;
        StatusLog log2;
        CalibrationController c2(&s2, &log2);
        open(s2, kP3, ControlResult::Failed);
        c2.calibrate();
        QVERIFY(log2.lines().back().text.startsWith(QStringLiteral("P3 triggerShutterCalibration() failed")));
        QCOMPARE(log2.lines().back().type, ircam::StatusType::Error);
        s2.close();
    }

    void theRangeTogglesThenCalibrates() {  // RMH_IRThermalCamera_ChangeThermalCameraTemperatureRange, pool 1
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        const Opened o = open(s, kT2SPlus);
        QCOMPARE(*o.ranges, std::vector<bool>{false});  // the connect sets the low range
        c.toggleRange();
        QCOMPARE(*o.ranges, (std::vector<bool>{false, true}));
        QVERIFY(c.rangeSwitching());  // yellow
        QCOMPARE(log.lines().back().text, QStringLiteral("Changing Thermal Camera Temperature Range... Please Wait..."));
        QTRY_VERIFY_WITH_TIMEOUT(!c.rangeSwitching(), 2000);
        QVERIFY(c.highRange());  // lime
        QCOMPARE(s.rangeFlag(), 2);  // IRCamera.CurrentIRTempRangeFlag
        QVERIFY(texts(log).contains(QStringLiteral("Thermal Camera Temperature Range Was Changed")));
        QCOMPARE(*o.calibrations, 1);  // then calibrated
        QTRY_VERIFY_WITH_TIMEOUT(!c.calibrating(), 2000);
        c.toggleRange();
        QTRY_VERIFY_WITH_TIMEOUT(!c.rangeSwitching(), 2000);
        QCOMPARE(*o.ranges, (std::vector<bool>{false, true, false}));
        QVERIFY(!c.highRange());
        QCOMPARE(s.rangeFlag(), 1);
        s.close();
    }

    // Final review fixes (2026-12-14).
    void aFailedRangeCommandChangesNothing() {  // the original: "P3 setTemperatureRange(high) failed: ..." (error)
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        const Opened o = open(s, kP3, ControlResult::Failed);
        c.toggleRange();
        QVERIFY(log.lines().back().text.startsWith(QStringLiteral("P3 setTemperatureRange(high) failed: ")));
        QCOMPARE(log.lines().back().type, ircam::StatusType::Error);
        QVERIFY(!c.highRange() && !c.rangeSwitching());
        QCOMPARE(s.rangeFlag(), 1);
        QCOMPARE(*o.calibrations, 0);  // no calibration for a range that did not change
        s.close();
        LiveSession s1;
        CalibrationController c1(&s1, &log);
        open(s1, kT2SPlus, ControlResult::Failed);
        c1.toggleRange();
        QCOMPARE(log.lines().back().text, QStringLiteral("Thermal Camera Temperature Range Change Failed!"));
        QVERIFY(!c1.highRange() && !c1.rangeSwitching());
        QCOMPARE(s1.rangeFlag(), 1);
        s1.close();
    }

    void connectingSetsTheLowRange() {  // RMH_IRThermalCamera_InitIRCamera: SetIRCameraTemperatureRange(LowRange)
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        Opened o = open(s, kP3);
        QCOMPARE(*o.ranges, std::vector<bool>{false});
        s.close();
        o = open(s, kT2L);  // no high range: nothing sent
        QVERIFY(o.ranges->empty());
        s.close();
        o = open(s, ircam::kThermalMasterP2);  // pool 4: the original sends nothing
        QVERIFY(o.ranges->empty());
        s.close();
    }

    void aLostCameraTurnsTheTimersOff() {  // the original's lost connection runs HandleSellectedDeviceOrModeChange
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        open(s, kT2SPlus);
        c.toggleAutoShutter();
        c.toggleDriftCalibration();
        QVERIFY(c.autoShutter() && c.driftCalibration());
        emit s.cameraError(QStringLiteral("Connection To The Thermal Camera Was Lost!"));
        QVERIFY(!c.autoShutter() && !c.driftCalibration() && !c.highRange());
        s.close();
    }

    void calibrationWaitsForTheRangeSwitch() {  // the original's Sleep() kept Q and the timers out until it was done
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        const Opened o = open(s, kT2SPlus);
        QTRY_VERIFY_WITH_TIMEOUT(s.framesProcessed() >= 1, 5000);
        c.toggleRange();
        c.calibrate();  // Q during the switch
        c.toggleAutoShutter();
        c.autoTick();
        QCOMPARE(*o.calibrations, 0);
        QTRY_VERIFY_WITH_TIMEOUT(!c.rangeSwitching(), 2000);
        QCOMPARE(*o.calibrations, 1);  // the one after the range change, which rebuilds the table
        QVERIFY(c.calibrating());
        QTRY_VERIFY_WITH_TIMEOUT(!c.calibrating(), 2000);
        QCOMPARE(log.lines().back().text, QStringLiteral("Generated New Temperature Look-Up Tabel."));
        s.close();
    }

    void aCameraWithoutTheHighRangeIgnoresIt() {  // SupportsHighTemperatureRangeFlag false: nothing happens
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        const Opened o = open(s, kT2L);
        const auto before = log.lines().size();
        c.toggleRange();
        QVERIFY(o.ranges->empty());
        QCOMPARE(log.lines().size(), before);
        s.close();
    }

    void automaticShutterCalibration() {  // RMH_ThermalViewer_ToggleCameraAutoShutterCalibrationTimer
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        QCOMPARE(c.autoPeriod(), 10.0);
        QVERIFY(!c.connected());
        const Opened o = open(s, kT2SPlus);
        QVERIFY(c.connected());
        c.setAutoPeriod(12.5);
        c.toggleAutoShutter();
        QVERIFY(c.autoShutter());
        QCOMPARE(log.lines().back().text, QStringLiteral("Automatic Shutter Calibration Is Enabled"));
        QCOMPARE(log.lines().back().type, ircam::StatusType::Success);
        QCOMPARE(c.autoIntervalMs(), 12000);  // (unsigned int)Value * 1000
        c.autoTick();
        QCOMPARE(*o.calibrations, 1);
        QTRY_VERIFY_WITH_TIMEOUT(!c.calibrating(), 2000);
        c.toggleAutoShutter();
        QVERIFY(!c.autoShutter());
        c.autoTick();  // a late tick after it was turned off does nothing
        QCOMPARE(*o.calibrations, 1);
        s.close();
    }

    void driftBasedCalibration() {  // RMH_IRThermalCamera_TempDriftBasedCalTimerCallbackHandler
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        QCOMPARE(c.driftSetPoint(), 1.0);
        const Opened o = open(s, kT2SPlus);
        QTRY_VERIFY_WITH_TIMEOUT(s.framesProcessed() >= 1, 5000);
        c.toggleDriftCalibration();
        QVERIFY(c.driftCalibration());
        QCOMPARE(log.lines().back().text, QStringLiteral("Temperature Drift Base Calibration Is Enabled"));
        QCOMPARE(c.driftIntervalMs(), 2000);
        QCOMPARE(s.sensorDrift(), 0.0);  // a constant scene: no drift
        c.driftTick();
        QCOMPARE(*o.calibrations, 0);
        s.setRunning(false);  // no frame overwrites the detector temperature now
        QTest::qWait(100);
        s.pipeline()->camera()->temp_fpa = s.calibrationDetectorTemperature() - 3.0;  // 3 degC since the last calibration
        QCOMPARE(s.sensorDrift(), 3.0);
        c.setDriftSetPoint(3.5);
        c.driftTick();
        QCOMPARE(*o.calibrations, 0);
        c.setDriftSetPoint(3.0);  // >= the set point
        c.driftTick();
        QCOMPARE(*o.calibrations, 1);
        QTRY_VERIFY_WITH_TIMEOUT(!c.calibrating(), 2000);
        s.setUnit(QStringLiteral("°F"), 1.8f, 32.0f);  // the drift is compared in the unit's scale: 5.4 degF
        c.setDriftSetPoint(5.0);
        c.driftTick();
        QCOMPARE(*o.calibrations, 2);
        QTRY_VERIFY_WITH_TIMEOUT(!c.calibrating(), 2000);
        c.setDriftSetPoint(0.0);  // clamped to 0.05
        QCOMPARE(c.driftSetPoint(), 0.05);
        c.setDriftSetPoint(5000);
        QCOMPARE(c.driftSetPoint(), 1000.0);
        c.setAutoPeriod(1);
        QCOMPARE(c.autoPeriod(), 5.0);
        s.close();
    }

    void internalTemperatures() {  // RMH_ThermalViewer_ReadThermalCameraInternalTemps
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        QCOMPARE(c.detectorText(), QStringLiteral("Camera Detector: N/A"));
        QCOMPARE(c.coreText(), QStringLiteral("Camera Core: N/A"));
        QCOMPARE(c.shutterText(), QStringLiteral("Camera Shutter: N/A"));
        open(s, ircam::kThermalMasterP2);
        QTRY_VERIFY_WITH_TIMEOUT(s.framesProcessed() >= 1, 5000);
        c.readInternalTemperatures();
        // Pools 2/4 have no such metadata: ReadCalFrameMetaData sets them to 1 (the original's placeholder).
        QCOMPARE(c.detectorText(), QStringLiteral("Camera Detector: 1.000°C"));
        QCOMPARE(c.coreText(), QStringLiteral("Camera Core: 1.000°C"));
        s.setUnit(QStringLiteral("K"), 1.0f, 273.15f);
        c.readInternalTemperatures();
        QCOMPARE(c.shutterText(), QStringLiteral("Camera Shutter: 274.150K"));
        s.close();
    }

    void disconnectResetsEverything() {  // RMH_ThermalViewer_HandleSellectedDeviceOrModeChange
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        ircam::app::SourceCatalog sources;
        open(s, kT2SPlus);
        c.toggleAutoShutter();
        c.toggleDriftCalibration();
        c.toggleRange();
        QTRY_VERIFY_WITH_TIMEOUT(!c.rangeSwitching() && !c.calibrating(), 3000);
        QVERIFY(c.highRange());
        sources.disconnectFrom(&s, &log);
        QVERIFY(!s.isOpen());
        QCOMPARE(log.lines().back().text, QStringLiteral("Thermal Camera Has Been Disconnected And The Video Stream Has Stopped!"));
        QVERIFY(!c.autoShutter() && !c.driftCalibration() && !c.highRange() && !c.available() && !c.connected());
        const auto count = log.lines().size();
        sources.disconnectFrom(&s, &log);  // nothing connected: no line
        QCOMPARE(log.lines().size(), count);
    }

    void theToolsShowTheState() {  // CalibrateCameraButton lime while calibrating; TempRangeButton yellow, then lime
        using ircam::app::ToolController;
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        ToolController tools(&s, &log);
        QVERIFY(!tools.ported(ToolController::Calibrate));
        tools.setCalibration(&c);
        QVERIFY(tools.ported(ToolController::Calibrate) && tools.ported(ToolController::TempRange));
        const Opened o = open(s, kT2SPlus);
        QVERIFY(tools.hotKey(QStringLiteral("q")));
        QCOMPARE(*o.calibrations, 1);
        QCOMPARE(tools.border(ToolController::Calibrate), ToolController::kOn);
        QTRY_COMPARE_WITH_TIMEOUT(tools.border(ToolController::Calibrate), ToolController::kIdle, 2000);
        QVERIFY(tools.hotKey(QStringLiteral("T")));
        QCOMPARE(tools.border(ToolController::TempRange), ToolController::kSingle);  // yellow while switching
        QTRY_COMPARE_WITH_TIMEOUT(tools.border(ToolController::TempRange), ToolController::kOn, 2000);
        QTRY_VERIFY_WITH_TIMEOUT(!c.calibrating(), 2000);
        tools.press(ToolController::TempRange);
        QTRY_COMPARE_WITH_TIMEOUT(tools.border(ToolController::TempRange), ToolController::kIdle, 2000);
        s.close();
    }

    // Polish (2026-12-14).
    void aDisconnectClearsTheBusyBorders() {
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        open(s, kT2SPlus);
        c.toggleRange();
        QVERIFY(c.rangeSwitching());
        s.close();
        QVERIFY(!c.rangeSwitching() && !c.calibrating());  // at once, not 5 s later
        const Opened o = open(s, kT2SPlus);
        c.calibrate();  // the new camera is not kept waiting
        QCOMPARE(*o.calibrations, 1);
        s.close();
    }

    void aStaleTimerLeavesTheNewCameraBusy() {  // final review: the old connection's wait must not end the new one's
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        open(s, kP3);
        c.toggleRange();  // 5 s ready time
        s.close();
        Opened o = open(s, kP3);
        QTest::qWait(1000);
        c.toggleRange();  // the new camera's switch, started 1 s later
        QVERIFY(c.rangeSwitching());
        QTest::qWait(4300);  // past the old switch's 5 s, before the new one's
        QVERIFY(c.rangeSwitching());
        const auto sent = o.ranges->size();
        c.toggleRange();  // still refused
        QCOMPARE(o.ranges->size(), sent);
        QTRY_VERIFY_WITH_TIMEOUT(!c.rangeSwitching(), 3000);
        QTRY_VERIFY_WITH_TIMEOUT(!c.calibrating(), 3000);
        // The same for a calibration (500 + 850 ms).
        c.calibrate();
        s.close();
        o = open(s, kP3);
        QTest::qWait(700);
        c.calibrate();
        QVERIFY(c.calibrating());
        QTest::qWait(800);  // past the old one's 1350 ms, before the new one's
        QVERIFY(c.calibrating());
        QTRY_VERIFY_WITH_TIMEOUT(!c.calibrating(), 2000);
        s.close();
    }

    void automaticCalibrationWarnsOnce() {  // a camera without the command: one warning, not one every 2 s
        LiveSession s;
        StatusLog log;
        CalibrationController c(&s, &log);
        open(s, kT2SPlus, ControlResult::NotSupported);
        QTRY_VERIFY_WITH_TIMEOUT(s.framesProcessed() >= 1, 5000);
        c.toggleDriftCalibration();
        c.toggleAutoShutter();
        s.setRunning(false);
        QTest::qWait(100);
        s.pipeline()->camera()->temp_fpa = s.calibrationDetectorTemperature() - 3.0;
        const auto warnings = [&] { return texts(log).count(kNotSupported); };
        for (int i = 0; i < 4; i++) { c.driftTick(); c.autoTick(); }
        QCOMPARE(warnings(), 1);
        c.calibrate();  // Q: always answered
        QCOMPARE(warnings(), 2);
        s.close();
        open(s, kT2SPlus, ControlResult::NotSupported);  // another connection: told again once
        c.toggleAutoShutter();
        c.autoTick();
        c.autoTick();
        QCOMPARE(warnings(), 3);
        s.close();
    }

    void aFileIsClosedWithoutTheCameraLine() {  // HandleSellectedDeviceOrModeChange: the line when ConnectedFlag only
        LiveSession s;
        StatusLog log;
        ircam::app::SourceCatalog sources;
        QVERIFY(sources.openFile(QStringLiteral(IRCAM_FIXTURE_DIR "/thermal-master-p2/2026-12-09-room-hc1/snapshot.png"), &s, &log));
        QTRY_VERIFY(s.isOpen());
        const auto before = log.lines().size();
        sources.disconnectFrom(&s, &log);
        QVERIFY(!s.isOpen());
        QCOMPARE(log.lines().size(), before);
    }

    void theSensorDriftIsAReading() {  // _2DPlotDataSource_ThermalSensorDrift / SensorTemperatureCalDrift
        LiveSession s;
        StatusLog log;
        ircam::app::MeasurementModel m(&s, &log);
        ircam::app::ReadingSources r(&s, &m);
        QVERIFY(std::isnan(r.logValue(60)));  // nothing open
        open(s, ircam::kThermalMasterP2);
        QTRY_VERIFY_WITH_TIMEOUT(s.framesProcessed() >= 1, 5000);
        QCOMPARE(r.logValue(60), s.sensorDrift());
        QCOMPARE(s.sensorDrift(), 0.0);  // the P2's placeholder detector temperature never moves: 1 - 1
        s.close();
    }
};

QTEST_MAIN(TestCalibration)
#include "test_calibration.moc"

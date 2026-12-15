// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The UI-neutral objects both interfaces share: LiveSession (camera -> frames), and later StatusLog, SourceCatalog and
// ToolController.
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <thread>

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>
#include <QTest>

#include "ircam/camera/replay_backend.h"
#include "ircam/camera/synthetic_backend.h"
#include "ircam/cameras.h"
#include "ircam/temperature.h"
#include "live_session.h"
#include "source_catalog.h"
#include "tool_controller.h"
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


// A camera that delivers one frame from start() itself, before any event loop runs: lets a test leave a frame in the
// session's buffer at the moment it closes.
class OneShotBackend final : public ircam::cam::ICameraBackend {
public:
    explicit OneShotBackend(bool deliver) : deliver_(deliver) {}
    std::string_view name() const override { return "oneshot"; }
    std::vector<ircam::cam::DeviceInfo> enumerate() override {
        ircam::cam::DeviceInfo d;
        d.backend = "oneshot";
        d.id = d.name = "one-shot";
        d.models = {ircam::kThermalMasterP2};
        return {d};
    }
    bool open(const ircam::cam::DeviceInfo&, std::string* = nullptr) override { return open_ = true; }
    void close() override { open_ = false; }
    bool isOpen() const override { return open_; }
    ircam::cam::FrameFormat format() const override {
        return {ircam::cam::SyntheticP2Backend::kWidth, ircam::cam::SyntheticP2Backend::kHeight, ircam::cam::kFourccYUYV, 25.0};
    }
    bool start(ircam::cam::FrameCallback onFrame, std::string* = nullptr) override {
        if (deliver_) {
            ircam::cam::Frame f;
            f.format = format();
            f.data = ircam::cam::SyntheticP2Backend::makeFrame(7);
            onFrame(f);
        }
        return true;
    }
    void stop() override {}

private:
    bool deliver_, open_ = false;
};


// The P2 pauses about 2.8 s after frame 0 of every stream except the first after plug-in (shutter calibration):
// frame 0, a 3 s pause, then 25 fps.
class PausingBackend final : public ircam::cam::ICameraBackend {
public:
    ~PausingBackend() override { stop(); }
    std::string_view name() const override { return "pausing"; }
    std::vector<ircam::cam::DeviceInfo> enumerate() override {
        ircam::cam::DeviceInfo d;
        d.backend = "pausing";
        d.id = d.name = "pausing";
        d.models = {ircam::kThermalMasterP2};
        return {d};
    }
    bool open(const ircam::cam::DeviceInfo&, std::string* = nullptr) override { return open_ = true; }
    void close() override { open_ = false; }
    bool isOpen() const override { return open_; }
    ircam::cam::FrameFormat format() const override {
        return {ircam::cam::SyntheticP2Backend::kWidth, ircam::cam::SyntheticP2Backend::kHeight, ircam::cam::kFourccYUYV, 25.0};
    }
    bool start(ircam::cam::FrameCallback onFrame, std::string* = nullptr) override {
        stop_ = false;
        thread_ = std::thread([this, onFrame] {
            std::uint64_t seq = 0;
            auto send = [&] {
                ircam::cam::Frame f;
                f.format = format();
                f.sequence = seq;
                f.data = ircam::cam::SyntheticP2Backend::makeFrame(seq++);
                onFrame(f);
            };
            send();
            for (int i = 0; i < 300 && !stop_; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
            while (!stop_) {
                send();
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
            }
        });
        return true;
    }
    void stop() override {
        stop_ = true;
        if (thread_.joinable()) thread_.join();
    }

private:
    bool open_ = false;
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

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

    // Camera access (ADR-044, review): only a camera's failed connect is offered to the permission check, never a file's.
    void onlyACameraFailureIsAnnounced() {
        SourceCatalog catalog;
        LiveSession s;
        ircam::app::StatusLog log;
        QSignalSpy failed(&catalog, &SourceCatalog::connectFailed);
        catalog.addForTest(QStringLiteral("a file"), QStringLiteral("file:/nonexistent/recording.avi"));
        QVERIFY(!catalog.connectTo(int(catalog.keys().size()) - 1, &s, &log));
        QCOMPARE(failed.count(), 0);
        catalog.addForTest(QStringLiteral("gone"), QStringLiteral("v4l2:does-not-exist"));
        QVERIFY(!catalog.connectTo(int(catalog.keys().size()) - 1, &s, &log));
        QCOMPARE(failed.count(), 1);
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

    void ultraResolutionTool() {  // UltraResolutionButton_Click / hotkey U (RMH_ThermalViewer_ToggleLiveViewUltraResolution)
        using ircam::app::ToolController;
        LiveSession session;
        ircam::app::StatusLog log;
        ToolController tools(&session, &log);
        QVERIFY(session.ultraResolution());  // on by default
        QVERIFY(tools.ported(ToolController::UltraRes));
        QVERIFY(tools.enabled(ToolController::UltraRes));
        QCOMPARE(tools.border(ToolController::UltraRes), ToolController::kOn);
        QSignalSpy changed(&session, &LiveSession::stateChanged);
        QVERIFY(tools.hotKey(QStringLiteral("u")));
        QVERIFY(!session.ultraResolution());
        QVERIFY(changed.size() >= 1);
        QCOMPARE(tools.border(ToolController::UltraRes), ToolController::kIdle);
        tools.press(ToolController::UltraRes);
        QVERIFY(session.ultraResolution());
    }

    void controllerWorksWithoutACamera() {
        LiveSession s;
        ircam::app::StatusLog log;
        ircam::app::ToolController tools(&s, &log);
        for (int t = 0; t < ircam::app::ToolController::ToolCount; t++) tools.press(t);
        for (QChar c : QStringLiteral("123456789AaCcFfHhKkMmNnOoPpQqRrSsTtUuVvXxYy")) tools.hotKey(QString(c));
        QVERIFY(!tools.hotKey(QStringLiteral("z")));
        QVERIFY(tools.hotKey(QStringLiteral("q")));  // without a calibration model: still a live-view hotkey (consumed)
        QCOMPARE(tools.controlName(ircam::app::ToolController::MaxTrack), QStringLiteral("MaxTempTrackButton"));
        QVERIFY(tools.toolTip(ircam::app::ToolController::Calibrate).endsWith(QStringLiteral("(not ported yet)")));
        QVERIFY(!tools.ported(ircam::app::ToolController::Calibrate));
        QVERIFY(tools.ported(ircam::app::ToolController::RunStop));
        QCOMPARE(tools.toolTip(ircam::app::ToolController::UnitF), QStringLiteral("Change Temperature Unit: Fahrenheit\nHotKey: F"));
    }

    void controllerRunStopColours() {
        LiveSession s;
        ircam::app::StatusLog log;
        ircam::app::ToolController tools(&s, &log);
        using T = ircam::app::ToolController;
        QCOMPARE(tools.border(T::RunStop), T::kStopped);  // nothing connected
        QVERIFY(openSynthetic(s));
        QCOMPARE(tools.border(T::RunStop), T::kOn);
        tools.press(T::RunStop);
        QCOMPARE(tools.border(T::RunStop), T::kStopped);
        tools.triggerSingleFrame();
        QCOMPARE(tools.border(T::RunStop), T::kSingle);
        QTest::qWait(200);
        QCOMPARE(tools.border(T::RunStop), T::kSingle);  // stays yellow until Run/Stop
        QCOMPARE(tools.border(T::Sharpen), T::kOn);
        QCOMPARE(tools.border(T::EnhancedRes), T::kOn);
        QCOMPARE(tools.border(T::FixedAspect), T::kOn);
        tools.press(T::EnhancedRes);
        QCOMPARE(s.upscale(), ircam::render::Upscale::Nearest);
        tools.press(T::FixedAspect);
        QVERIFY(!s.fixedAspect());
        s.close();
    }

    void controllerUnitMessagesAsLegacy() {
        LiveSession s;
        ircam::app::StatusLog log;
        ircam::app::ToolController tools(&s, &log);
        using T = ircam::app::ToolController;
        QSignalSpy changed(&tools, &T::changed);
        tools.press(T::UnitF);
        QCOMPARE(log.lines().size(), 1);
        QCOMPARE(log.lines().back().text, QStringLiteral("Temperature Measurement Unit Changed To: Fahrenheit."));
        QCOMPARE(int(tools.unit()), int(T::Unit::Fahrenheit));
        QCOMPARE(s.unit(), QStringLiteral("°F"));
        QVERIFY(changed.count() >= 1);
        tools.press(T::UnitF);
        QCOMPARE(log.lines().size(), 1);  // already selected: nothing happens
        QCOMPARE(tools.border(T::UnitF), T::kOn);
        QCOMPARE(tools.border(T::UnitC), T::kIdle);
        tools.hotKey(QStringLiteral("k"));
        QCOMPARE(s.unit(), QStringLiteral("K"));
        QCOMPARE(log.lines().back().text, QStringLiteral("Temperature Measurement Unit Changed To: Kelvin."));
    }

    void controllerTogglesTracking() {
        LiveSession s;
        ircam::app::StatusLog log;
        ircam::app::ToolController tools(&s, &log);
        tools.hotKey(QStringLiteral("1"));
        tools.hotKey(QStringLiteral("3"));
        QVERIFY(s.tracking().maximum && !s.tracking().minimum && s.tracking().centre);
        QCOMPARE(tools.border(ircam::app::ToolController::MaxTrack), ircam::app::ToolController::kOn);
    }

    void statusTextReportsRateAndLost() {
        LiveSession s;
        QCOMPARE(s.statusText(), QStringLiteral("NO CAMERA"));
        QVERIFY(openSynthetic(s));
        QTRY_VERIFY_WITH_TIMEOUT(s.fps() > 20.0, 3000);
        QVERIFY(s.fps() < 30.0);
        QCOMPARE(s.lostFrames(), std::uint64_t(0));
        const QString text = s.statusText();
        QVERIFY2(text.startsWith(QString::fromStdString(s.device().name)), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral(" FPS · LOST 0")), qPrintable(text));
        s.close();
        QCOMPARE(s.statusText(), QStringLiteral("NO CAMERA"));
    }

    void reopeningDropsTheOldSourcesLastFrame() {
        // A frame the old source delivered just before close() must not become the new source's first frame (it would
        // also calibrate the new session's look-up table from the old source).
        LiveSession s;
        auto first = std::make_unique<OneShotBackend>(true);
        const auto d1 = first->enumerate().front();
        QVERIFY(s.open(std::move(first), d1));  // its frame is waiting in the buffer, unprocessed
        s.close();
        auto second = std::make_unique<OneShotBackend>(false);  // delivers nothing
        const auto d2 = second->enumerate().front();
        QVERIFY(s.open(std::move(second), d2));
        QVERIFY(!s.processPendingFrame());
        QVERIFY(!s.lastFrame());
        s.close();
    }

    void catalogTakesFileUrlsOnEveryPlatform() {
        // A file dialog gives a URL; on Windows "file:///C:/..." must become "C:/...", not "/C:/...".
        SourceCatalog catalog;
        catalog.setOpenedFileUrl(QUrl(QStringLiteral("file:///C:/Users/me/SnapShotRAW_1.png")));
        catalog.refresh();
        QCOMPARE(catalog.keys().back(), QStringLiteral("file:C:/Users/me/SnapShotRAW_1.png"));
        catalog.setOpenedFileUrl(QUrl::fromLocalFile(QStringLiteral("/home/me/RAWRecording_2.avi")));
        catalog.refresh();
        QCOMPARE(catalog.keys().back(), QStringLiteral("file:/home/me/RAWRecording_2.avi"));
    }

    void startupPauseIsNotALostCamera() {
        LiveSession s;
        QSignalSpy errors(&s, &LiveSession::cameraError);
        auto backend = std::make_unique<PausingBackend>();
        const auto d = backend->enumerate().front();
        QVERIFY(s.open(std::move(backend), d));
        QTest::qWait(3600);  // through the pause and into streaming
        QCOMPARE(errors.count(), 0);
        QVERIFY(s.framesProcessed() >= 2);
        s.close();
    }

    void clearViewIsOffOutsideTheViewfinder() {
        LiveSession s;  // the Widgets parity viewer's session: the original processing
        QVERIFY(!s.clearView());
        QVERIFY(!s.settings().clearView);
    }

    void noiseReductionAndSmoothingChoice() {
        LiveSession s;
        ircam::app::StatusLog log;
        ircam::app::ToolController tools(&s, &log);
        s.setNoiseReduction(true);  // Clear view's earlier name (on by default only in the viewfinder)
        QVERIFY(s.noiseReduction());
        QCOMPARE(s.smoothUpscale(), ircam::render::Upscale::Bilinear);  // EnhancedResEnableFlag's GL_LINEAR
        QCOMPARE(s.upscale(), ircam::render::Upscale::Bilinear);
        s.setSmoothUpscale(ircam::render::Upscale::Lanczos3);
        QCOMPARE(s.upscale(), ircam::render::Upscale::Lanczos3);  // enhanced resolution on: the chosen method
        tools.press(ircam::app::ToolController::EnhancedRes);
        QCOMPARE(s.upscale(), ircam::render::Upscale::Nearest);
        s.setSmoothUpscale(ircam::render::Upscale::Bicubic);
        QCOMPARE(s.upscale(), ircam::render::Upscale::Nearest);  // still off until X
        tools.press(ircam::app::ToolController::EnhancedRes);
        QCOMPARE(s.upscale(), ircam::render::Upscale::Bicubic);
        s.setNoiseReduction(false);
        QVERIFY(!s.noiseReduction());
    }

    void catalogExplainsACameraWhoseVideoCouldNotStart() {
        // The camera is on USB (lsusb lists it) but no /dev/video exists: Settings says why instead of showing nothing.
#ifndef __linux__
        QSKIP("sysfs is Linux-only (and ':' cannot appear in Windows file names)");
#endif
        QTemporaryDir sys;
        const QString cam = sys.path() + QStringLiteral("/bus/usb/devices/5-1");
        QDir().mkpath(cam + QStringLiteral("/5-1:1.0"));
        auto put = [](const QString& path, const char* text) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(text);
        };
        put(cam + QStringLiteral("/idVendor"), "3474\n");
        put(cam + QStringLiteral("/idProduct"), "4281\n");
        put(cam + QStringLiteral("/product"), "Camera\n");
        put(cam + QStringLiteral("/5-1:1.0/bInterfaceClass"), "0e\n");
        SourceCatalog catalog;
        catalog.setSysRootForTest(sys.path());
        catalog.refresh();
        QVERIFY2(catalog.problem().contains(QStringLiteral("5-1")), qPrintable(catalog.problem()));
        QVERIFY(catalog.problem().contains(QStringLiteral("cable")));
        QFile::remove(cam + QStringLiteral("/5-1:1.0/bInterfaceClass"));
        catalog.refresh();
        QVERIFY(catalog.problem().isEmpty());
    }

    void trackingFlagsLiveInTheSession() {
        LiveSession s;
        QVERIFY(!s.tracking().maximum && !s.tracking().minimum && !s.tracking().centre);
        s.tracking().maximum = true;
        QVERIFY(s.tracking().maximum);
    }

    // Deferred review minor (2026-12-15): comparing with the original while stopped processes the frozen frame again
    // (without Clear view); the shared Ultra Resolution image is made again from it, not kept from before.
    void ultraFollowsAStoppedCompare() {
        LiveSession s;
        s.setNoiseReduction(true);
        QVERIFY(openSynthetic(s));
        QTRY_VERIFY_WITH_TIMEOUT(s.framesProcessed() >= 3, 5000);
        s.setRunning(false);
        QTest::qWait(100);
        const auto before = s.ultraGray();
        const auto made = s.ultraImagesMade();
        QVERIFY(!before.empty());
        s.setCompareOriginal(true);
        const auto after = s.ultraGray();
        QCOMPARE(s.ultraImagesMade(), made + 1);
        QVERIFY(after != before);  // Clear view's cleaning is gone from it
        s.close();
    }

    void radiometricModelIsTheDefaultAndRereadsAStoppedFrame() {  // ADR-045
        ircam::setTemperatureModel(ircam::TemperatureModel::Original);
        LiveSession s;
        QVERIFY(!s.radiometricModel());  // a session leaves the process-wide model alone (the Widgets viewer)
        s.setRadiometricModel(true);     // the viewfinder's default comes from its saved settings (SessionStore)
        QVERIFY(openSynthetic(s));
        QTRY_VERIFY_WITH_TIMEOUT(s.framesProcessed() >= 3, 5000);
        s.setRunning(false);
        QTest::qWait(100);
        QSignalSpy frames(&s, &LiveSession::frameProcessed);
        const double physical = s.lastFrame()->maximum;
        s.setRadiometricModel(false);  // the original's formula, at once on the stopped frame
        QVERIFY(!s.radiometricModel());
        QCOMPARE(frames.count(), 1);
        const double original = s.lastFrame()->maximum;
        QVERIFY(std::abs(physical - original) > 0.1);
        s.setRadiometricModel(true);
        QCOMPARE(s.lastFrame()->maximum, physical);
        s.close();
    }
};

QTEST_MAIN(TestLiveSession)
#include "test_live_session.moc"

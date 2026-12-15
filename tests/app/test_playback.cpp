// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Playback of RAW recordings (playback design 2026-12-13): PlaybackModel over a replayed recording, as the original's
// Video Playback Controls.
#include <memory>

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QTest>

#include <RMH_AnalysisMode_Core.h>

#include "ircam/camera/synthetic_backend.h"
#include "ircam/raw_recording.h"
#include "ircam/snapshot.h"
#include "live_session.h"
#include "playback_model.h"
#include "source_catalog.h"
#include "status_log.h"

using ircam::app::LiveSession;
using ircam::app::PlaybackModel;
using ircam::app::SourceCatalog;
using ircam::app::StatusLog;

namespace {

// The legacy frame buffer during a P2 recording: the YUYV frame, zeros, the metadata row stamped.
std::vector<std::uint8_t> p2Buffer(std::uint64_t sequence, float emissivity = 0.95f, float ambient = 21.5f) {
    ThermalCameraDevice::IRCameraDeviceFormat cam{};
    cam.ThermalCameraSupportPool = 4;
    cam.FrameWidth = 256;
    cam.FrameHeight = 386;
    cam.FrameMetadataSize = 194;
    cam.FrameHeightPixelOffset = 194;
    cam.EmissivitySetting = emissivity;
    cam.DistanceSetting = 2.0f;
    cam.AmbientTemperatureSetting = ambient;
    cam.ReflectedTemperatureSetting = 20.0f;
    cam.HumiditySetting = 45.0f;
    auto buf = ircam::cam::SyntheticP2Backend::makeFrame(sequence);
    buf.resize(256u * 387 * 3, 0);
    RMH_AnalysisMode_AddIDAndMetaDataToFrameArray(cam.FrameWidth, cam.FrameHeight, buf.data(), cam.ThermalCameraSupportPool,
                                                  cam.FrameMetadataSize, cam.FrameWidthPixelOffset, cam.FrameHeightPixelOffset,
                                                  cam.TemperatureCorrectionSetting, cam.AmbientTemperatureSetting,
                                                  cam.ReflectedTemperatureSetting, cam.HumiditySetting, cam.EmissivitySetting,
                                                  static_cast<unsigned int>(cam.DistanceSetting));
    return buf;
}

QString writeRecording(const QTemporaryDir& dir, std::uint64_t frames, std::uint32_t fps = 10, float emissivity = 0.95f,
                       const QString& name = QStringLiteral("RAWRecording_test.avi")) {
    const QString path = dir.filePath(name);
    ircam::RawRecordingWriter writer;
    if (!writer.open(path.toStdString(), 256, 386, fps)) return {};
    for (std::uint64_t s = 0; s < frames; s++) writer.write(p2Buffer(s * 10, emissivity));
    writer.close();
    return path;
}

bool openFile(SourceCatalog& sources, LiveSession& session, StatusLog& log, const QString& path) {
    sources.setRecordingsStartPaused(true);
    return sources.openFile(path, &session, &log);
}

}  // namespace

class TestPlayback : public QObject {
    Q_OBJECT
private slots:
    void opensPausedOnTheFirstFrame() {
        QTemporaryDir dir;
        const QString path = writeRecording(dir, 10);
        QVERIFY(!path.isEmpty());
        LiveSession session;
        StatusLog log;
        SourceCatalog sources;
        PlaybackModel playback(&session);
        QVERIFY(!playback.active());
        QVERIFY(openFile(sources, session, log, path));
        QTRY_VERIFY(playback.active());
        QVERIFY(!playback.playing());
        QCOMPARE(playback.frameCount(), 10);
        QCOMPARE(playback.fps(), 10.0);
        QCOMPARE(playback.durationSeconds(), 1.0);
        QTest::qWait(300);
        QCOMPARE(playback.position(), 0);  // paused: still frame 0
        QCOMPARE(playback.elapsedText(), QStringLiteral("000:00:00:000"));
        QCOMPARE(playback.remainingText(), QStringLiteral("000:00:01:000"));
        session.close();
        QVERIFY(!playback.active());
    }

    // A jump in the recording is announced (Steady Surface starts its average over; deferred review minor 2026-12-15).
    void aSeekIsAJump() {
        QTemporaryDir dir;
        const QString path = writeRecording(dir, 10);
        LiveSession session;
        StatusLog log;
        SourceCatalog sources;
        PlaybackModel playback(&session);
        QVERIFY(openFile(sources, session, log, path));
        QTRY_VERIFY(playback.active());
        QSignalSpy jumps(&session, &LiveSession::jumped);
        playback.seek(7);
        QCOMPARE(jumps.count(), 1);
        playback.stepBackward();
        QCOMPARE(jumps.count(), 2);
        session.close();
    }

    void stepsWrapAsTheOriginal() {
        QTemporaryDir dir;
        const QString path = writeRecording(dir, 10);
        LiveSession session;
        StatusLog log;
        SourceCatalog sources;
        PlaybackModel playback(&session);
        QVERIFY(openFile(sources, session, log, path));
        QTRY_VERIFY(playback.active());
        playback.stepBackward();  // from the first frame: the last
        QTRY_COMPARE(playback.position(), 9);
        playback.stepForward();  // past the last: the first
        QTRY_COMPARE(playback.position(), 0);
        playback.stepForward();
        QTRY_COMPARE(playback.position(), 1);
        QCOMPARE(playback.elapsedText(), QStringLiteral("000:00:00:100"));
        QCOMPARE(playback.remainingText(), QStringLiteral("000:00:00:900"));
        playback.seek(7);
        QTRY_COMPARE(playback.position(), 7);
        playback.seek(500);  // clamped
        QTRY_COMPARE(playback.position(), 9);
        session.close();
    }

    void playAdvancesAndStopHolds() {
        QTemporaryDir dir;
        const QString path = writeRecording(dir, 10);
        LiveSession session;
        StatusLog log;
        SourceCatalog sources;
        PlaybackModel playback(&session);
        QVERIFY(openFile(sources, session, log, path));
        QTRY_VERIFY(playback.active());
        playback.playStop();
        QVERIFY(playback.playing());
        QTRY_VERIFY(playback.position() >= 3);
        playback.playStop();
        QVERIFY(!playback.playing());
        QTest::qWait(150);
        const int held = playback.position();
        QTest::qWait(400);
        QCOMPARE(playback.position(), held);
        session.close();
    }

    void infoLabelsAsTheOriginal() {
        QTemporaryDir dir;
        const QString path = writeRecording(dir, 4, 25);
        LiveSession session;
        StatusLog log;
        SourceCatalog sources;
        PlaybackModel playback(&session);
        QVERIFY(openFile(sources, session, log, path));
        QTRY_VERIFY(playback.active());
        const QVariantMap info = playback.info();
        QCOMPARE(info.value(QStringLiteral("frames")).toString(), QStringLiteral("4 Frames"));
        QCOMPARE(info.value(QStringLiteral("frameRate")).toString(), QStringLiteral("25 FPS"));
        QCOMPARE(info.value(QStringLiteral("frameWidth")).toString(), QStringLiteral("256 Pixels"));
        QCOMPARE(info.value(QStringLiteral("frameHeight")).toString(), QStringLiteral("192 Pixels"));
        QCOMPARE(info.value(QStringLiteral("duration")).toString(), QStringLiteral("0.16 Sec"));
        QCOMPARE(info.value(QStringLiteral("emissivity")).toString(), QStringLiteral("0.95"));
        QCOMPARE(info.value(QStringLiteral("distance")).toString(), QStringLiteral("2 Meter"));
        QCOMPARE(info.value(QStringLiteral("humidity")).toString(), QStringLiteral("45 %RH"));
        QCOMPARE(info.value(QStringLiteral("ambient")).toString(), QStringLiteral("21.5 °C"));
        QCOMPARE(info.value(QStringLiteral("reflected")).toString(), QStringLiteral("20 °C"));
        QVERIFY(info.contains(QStringLiteral("correction")));
        session.close();
    }

    void notActiveForTheCameraOrASnapshot() {
        LiveSession session;
        PlaybackModel playback(&session);
        ircam::cam::SyntheticP2Backend::Options o;
        auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
        const auto device = backend->enumerate().front();
        QVERIFY(session.open(std::move(backend), device));
        QTest::qWait(100);
        QVERIFY(!playback.active());
        session.close();
        QTemporaryDir dir;
        const QString snap = dir.filePath(QStringLiteral("SnapShotRAW_x.png"));
        {
            ThermalCameraDevice::IRCameraDeviceFormat cam{};
            cam.ThermalCameraSupportPool = 4;
            cam.FrameWidth = 256;
            cam.FrameHeight = 386;
            cam.FrameMetadataSize = 194;
            cam.FrameHeightPixelOffset = 194;
            auto buf = p2Buffer(3);
            buf.resize(256u * 386 * 3);
            const auto png = ircam::encodeRgbPng(ircam::makeRawSnapshot(cam, buf));
            QFile f(snap);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(reinterpret_cast<const char*>(png.data()), qsizetype(png.size()));
        }
        StatusLog log;
        SourceCatalog sources;
        QVERIFY(openFile(sources, session, log, snap));
        QTest::qWait(100);
        QVERIFY(!playback.active());  // a snapshot has no playback
        session.close();
    }

    void keepShownToggles() {
        LiveSession session;
        PlaybackModel playback(&session);
        QVERIFY(!playback.keepShown());
        QSignalSpy changed(&playback, &PlaybackModel::changed);
        playback.setKeepShown(true);
        QVERIFY(playback.keepShown());
        QVERIFY(!changed.isEmpty());
    }
    // Final review fixes (2026-12-13).
    void quickStepsAtALowFrameRate() {  // every click one frame, shown at once (the original read it each loop)
        QTemporaryDir dir;
        const QString path = writeRecording(dir, 10, 1);  // 1 fps
        LiveSession session;
        StatusLog log;
        SourceCatalog sources;
        PlaybackModel playback(&session);
        QVERIFY(openFile(sources, session, log, path));
        QTRY_VERIFY_WITH_TIMEOUT(playback.active(), 3000);
        QTest::qWait(300);
        playback.stepForward();
        playback.stepForward();
        QCOMPARE(playback.position(), 2);  // the requested frame, at once
        QTRY_VERIFY_WITH_TIMEOUT(session.pipeline() && playback.position() == 2, 400);
        session.close();
    }

    void theRecordingsSettingsDriveTheReadings() {  // the original applies the file's metadata before analysing
        QTemporaryDir dir;
        const QString a = writeRecording(dir, 3, 10, 0.95f, QStringLiteral("RAWRecording_a.avi"));
        const QString b = writeRecording(dir, 3, 10, 0.80f, QStringLiteral("RAWRecording_b.avi"));
        LiveSession session;
        StatusLog log;
        SourceCatalog sources;
        PlaybackModel playback(&session);
        auto readingOf = [&](const QString& path) {
            if (!openFile(sources, session, log, path)) return qQNaN();
            if (!QTest::qWaitFor([&] { return session.lastFrame() != nullptr && session.framesProcessed() >= 3; }, 3000)) return qQNaN();
            const double t = session.pipeline()->temperatureAt(128, 96);
            return t;
        };
        const double at95 = readingOf(a);
        QCOMPARE(session.pipeline()->camera()->EmissivitySetting, 0.95f);
        session.close();
        const double at80 = readingOf(b);
        QCOMPARE(session.pipeline()->camera()->EmissivitySetting, 0.80f);
        QCOMPARE(playback.info().value(QStringLiteral("emissivity")).toString(), QStringLiteral("0.8"));
        QVERIFY2(std::abs(at95 - at80) > 0.1, qPrintable(QStringLiteral("%1 vs %2").arg(at95).arg(at80)));  // same raw, other emissivity
        session.close();
    }

    void infoLabelsFollowTheUnit() {
        QTemporaryDir dir;
        const QString path = writeRecording(dir, 4, 25);
        LiveSession session;
        StatusLog log;
        SourceCatalog sources;
        PlaybackModel playback(&session);
        QVERIFY(openFile(sources, session, log, path));
        QTRY_VERIFY(playback.active());
        QSignalSpy changed(&playback, &PlaybackModel::changed);
        session.setUnit(QStringLiteral("°F"), 1.8f, 32.0f);
        QVERIFY(!changed.isEmpty());
        QCOMPARE(playback.info().value(QStringLiteral("ambient")).toString(), QStringLiteral("70.7 °F"));
        session.close();
    }
};

QTEST_MAIN(TestPlayback)
#include "test_playback.moc"

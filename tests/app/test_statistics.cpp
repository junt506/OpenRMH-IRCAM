// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Live View Statistics window's model (statistics design 2026-12-13), on the synthetic P2.
#include <cmath>
#include <memory>

#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "ircam/live_pipeline.h"
#include "ircam/text_format.h"
#include "live_session.h"
#include "statistics_model.h"
#include "status_log.h"

using ircam::app::LiveSession;
using ircam::app::StatisticsModel;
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

QString value(const StatisticsModel& m, const QString& label) {
    for (const QVariant& v : m.rows())
        if (v.toMap().value(QStringLiteral("label")).toString() == label) return v.toMap().value(QStringLiteral("value")).toString();
    return QStringLiteral("<missing>");
}

QString f(double v, int decimals) { return QString::fromStdString(ircam::formatDotNetFixed(v, decimals)); }

QStringList texts(const StatusLog& log) {
    QStringList out;
    for (const auto& l : log.lines()) out << l.text;
    return out;
}

}  // namespace

class TestStatistics : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("ircam-tests"));
        QCoreApplication::setApplicationName(QStringLiteral("statistics"));
    }

    void rowsAndFormats() {
        LiveSession session;
        StatusLog log;
        StatisticsModel m(&session, &log);
        const QStringList labels = {QStringLiteral("Thermal Camera Name:"),
                                    QStringLiteral("Camera Resolution, Width:"),
                                    QStringLiteral("Camera Resolution, Height:"),
                                    QStringLiteral("Sensor Calibration Value 0:"),
                                    QStringLiteral("Sensor Calibration Value 1:"),
                                    QStringLiteral("Sensor Calibration Value 2:"),
                                    QStringLiteral("Sensor Calibration Value 3:"),
                                    QStringLiteral("Sensor Calibration Value 4:"),
                                    QStringLiteral("Sensor Calibration Value 5:"),
                                    QStringLiteral("Live View Frame Rate:"),
                                    QStringLiteral("Number Of Captured Frames:"),
                                    QStringLiteral("Live View Temperature, Span:"),
                                    QStringLiteral("Live View Temperature, Average:"),
                                    QStringLiteral("Live View Temperature, Range Usage:"),
                                    QStringLiteral("Live View Temperature, Drift:"),
                                    QStringLiteral("Live View Temperature, Drift Error"),
                                    QStringLiteral("Live View Temperature, Max Peak:"),
                                    QStringLiteral("Live View Temperature, Min Peak:")};
        QStringList got;
        for (const QVariant& v : m.rows()) got << v.toMap().value(QStringLiteral("label")).toString();
        QCOMPARE(got, labels);  // without a camera too
        QVERIFY(openSynthetic(session));
        m.open();
        const auto n = session.framesProcessed();
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() > n + 2, 3000);
        session.setRunning(false);
        QTest::qWait(100);
        // Ultra Resolution (on by default) shows x2, as the original (StatisticsWindow: UltraResolutionScaleFactor).
        QCOMPARE(value(m, QStringLiteral("Camera Resolution, Width:")), QStringLiteral("512 Pixels"));
        QCOMPARE(value(m, QStringLiteral("Camera Resolution, Height:")), QStringLiteral("384 Pixels"));
        session.setUltraResolution(false);
        QTRY_COMPARE(value(m, QStringLiteral("Camera Resolution, Width:")), QStringLiteral("256 Pixels"));
        QCOMPARE(value(m, QStringLiteral("Camera Resolution, Height:")), QStringLiteral("192 Pixels"));
        const auto* cam = session.pipeline()->camera();
        QCOMPARE(value(m, QStringLiteral("Sensor Calibration Value 0:")), QString::fromStdString(ircam::formatDotNetSingleFixed(cam->CalValue0, 1)));
        QCOMPARE(value(m, QStringLiteral("Sensor Calibration Value 3:")), QString::fromStdString(ircam::formatDotNetSingleFixed(cam->CalValue3, 8)));
        const auto* fr = session.lastFrame();
        QCOMPARE(value(m, QStringLiteral("Live View Temperature, Span:")), f(fr->maximum - fr->minimum, 3) + QStringLiteral(" °C"));
        QCOMPARE(value(m, QStringLiteral("Live View Temperature, Average:")), f(fr->average, 3) + QStringLiteral(" °C"));
        QCOMPARE(value(m, QStringLiteral("Live View Temperature, Range Usage:")), f(cam->Tmax_Tmp_Raw / 16383.0 * 100.0, 2) + QStringLiteral("%"));
        QVERIFY(value(m, QStringLiteral("Live View Temperature, Drift:")).endsWith(QStringLiteral(" °C")));
        session.close();
    }

    void peaksAndResets() {  // MaxPeakLabel_Click, MinPeakLabel_Click, the unit change
        LiveSession session;
        StatusLog log;
        StatisticsModel m(&session, &log);
        QVERIFY(openSynthetic(session));
        m.open();
        const auto n = session.framesProcessed();
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() > n + 2, 3000);
        session.setRunning(false);
        QTest::qWait(100);
        QCOMPARE(m.maxPeak(), session.lastFrame()->maximum);
        QVERIFY(m.minPeak() <= session.lastFrame()->minimum);
        m.resetMaxPeak();
        QCOMPARE(m.maxPeak(), 0.0);
        m.resetMinPeak();
        QCOMPARE(m.minPeak(), 2000.0);
        QCOMPARE(value(m, QStringLiteral("Live View Temperature, Min Peak:")), QStringLiteral("2000.000 °C"));
        session.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(m.maxPeak() > 0.0, 3000);
        session.setRunning(false);
        QTest::qWait(100);
        m.resetMinPeak();
        session.pipeline()->readTemperatures(1.8f, 32.0f);
        session.setUnit(QStringLiteral("°F"), 1.8f, 32.0f);  // a unit change resets both, then the frame in °F
        QCOMPARE(m.maxPeak(), session.lastFrame()->maximum);
        QCOMPARE(m.minPeak(), session.lastFrame()->minimum);
        QVERIFY(m.maxPeak() > 60.0);  // °F, not the °C peak kept from before
        session.close();
    }

    void openTwiceAndOnlyWhileShown() {
        LiveSession session;
        StatusLog log;
        StatisticsModel m(&session, &log);
        QVERIFY(openSynthetic(session));
        QTest::qWait(200);
        QCOMPARE(m.maxPeak(), 0.0);  // not shown: nothing computed
        m.open();
        QVERIFY(m.shown());
        m.open();
        QCOMPARE(texts(log).last(), QStringLiteral("Live View Statistics Window Is Already Open!"));
        QTRY_VERIFY_WITH_TIMEOUT(m.maxPeak() > 0.0, 3000);
        m.setShown(false);  // the window closed
        m.resetMaxPeak();
        QTest::qWait(200);
        QCOMPARE(m.maxPeak(), 0.0);
        session.close();
    }

    void frameRateIsTheMeasuredRate() {  // D36: the original divided 25 readings by 20
        LiveSession session;
        StatusLog log;
        StatisticsModel m(&session, &log);
        QVERIFY(openSynthetic(session));
        m.open();
        QTRY_VERIFY_WITH_TIMEOUT(value(m, QStringLiteral("Live View Frame Rate:")).endsWith(QStringLiteral(" FPS")), 4000);
        QTest::qWait(1500);
        const double fps = value(m, QStringLiteral("Live View Frame Rate:")).section(QLatin1Char(' '), 0, 0).toDouble();
        QVERIFY2(fps > 20.0 && fps < 28.0, qPrintable(QString::number(fps)));
        session.close();
    }

    // Final review fixes (2026-12-13).
    void stoppedFrameIsShownAndFollowsTheUnit() {  // the original recomputes from the frozen frame on every loop
        LiveSession session;
        StatusLog log;
        StatisticsModel m(&session, &log);
        QVERIFY(openSynthetic(session));
        session.setRunning(false);
        QTest::qWait(100);
        QCOMPARE(value(m, QStringLiteral("Live View Temperature, Span:")), QString());  // nothing computed yet: blank
        m.open();  // opened while stopped: the frozen frame
        const auto* fr = session.lastFrame();
        QCOMPARE(m.maxPeak(), fr->maximum);
        QCOMPARE(value(m, QStringLiteral("Live View Temperature, Average:")), f(fr->average, 3) + QStringLiteral(" °C"));
        session.pipeline()->readTemperatures(1.8f, 32.0f);  // as ToolController's unit change, then the unit
        session.setUnit(QStringLiteral("°F"), 1.8f, 32.0f);
        QCOMPARE(value(m, QStringLiteral("Live View Temperature, Average:")), f(session.lastFrame()->average, 3) + QStringLiteral(" °F"));
        QCOMPARE(value(m, QStringLiteral("Live View Temperature, Span:")),
                 f(session.lastFrame()->maximum - session.lastFrame()->minimum, 3) + QStringLiteral(" °F"));
        QCOMPARE(m.maxPeak(), session.lastFrame()->maximum);  // reset, then the frozen frame again
        session.close();
    }

    void closingResetsAlwaysInFront() {  // the original builds a new window each time
        LiveSession session;
        StatusLog log;
        StatisticsModel m(&session, &log);
        m.open();
        m.setAlwaysInFront(true);
        m.setShown(false);
        QVERIFY(!m.alwaysInFront());
    }
};

QTEST_MAIN(TestStatistics)
#include "test_statistics.moc"

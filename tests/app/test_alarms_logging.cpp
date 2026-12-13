// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Temperature alarms, periodic triggers and data logging (alarms-logging design 2026-12-13), on the synthetic P2.
#include <cmath>
#include <memory>

#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "live_session.h"
#include "measurement_model.h"
#include "reading_sources.h"
#include "status_log.h"

using ircam::app::LiveSession;
using ircam::app::MeasurementModel;
using ircam::app::ReadingSources;
using ircam::app::StatusLog;

namespace {

struct Rig {
    LiveSession session;
    StatusLog log;
    MeasurementModel model{&session, &log};
    ReadingSources sources{&session, &model};
    bool start(bool keepRunning = false) {
        ircam::cam::SyntheticP2Backend::Options o;
        o.realtime = true;
        auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
        const auto device = backend->enumerate().front();
        if (!session.open(std::move(backend), device)) return false;
        if (!QTest::qWaitFor([&] { return session.framesProcessed() >= 2; }, 5000)) return false;
        if (!keepRunning) session.setRunning(false);
        QTest::qWait(50);
        return true;
    }
};

}  // namespace

class TestAlarmsLogging : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("ircam-tests"));
        QCoreApplication::setApplicationName(QStringLiteral("alarms-logging"));
    }
    void init() { QSettings().clear(); }

    void sourceNamesAsTheOriginal() {
        const QStringList alarm = ReadingSources::alarmSourceNames();
        QCOMPARE(alarm.size(), 45);
        QCOMPARE(alarm.first(), QStringLiteral("Maximum Temp"));
        QCOMPARE(alarm[3], QStringLiteral("Center Temp"));
        QCOMPARE(alarm[13], QStringLiteral("Temp Point 10"));
        QCOMPARE(alarm[15], QStringLiteral("Line 1 Min Temp"));
        QCOMPARE(alarm[24], QStringLiteral("ROI 1 Max Temp"));
        QCOMPARE(alarm.last(), QStringLiteral("Mouse Position Temp"));
        const QStringList log = ReadingSources::logSourceNames();
        QCOMPARE(log.size(), 61);
        QCOMPARE(log[16], QStringLiteral("Line 1 Avg Temp"));
        QCOMPARE(log[29], QStringLiteral("ROI 1 Max Temp"));
        QCOMPARE(log[59], QStringLiteral("Mouse Position Temp"));
        QCOMPARE(log[60], QStringLiteral("Thermal Sensor Drift"));
    }

    void valuesFromTheFrameAndTheElements() {
        Rig r;
        QVERIFY(r.start());
        const ircam::LiveFrame f = *r.session.lastFrame();
        QCOMPARE(r.sources.alarmValue(0), f.maximum);
        QCOMPARE(r.sources.alarmValue(1), f.minimum);
        QCOMPARE(r.sources.alarmValue(2), f.average);
        QCOMPARE(r.sources.alarmValue(3), f.centre);
        QVERIFY(std::isnan(r.sources.alarmValue(4)));  // no spot 1 yet
        QCOMPARE(r.model.add(0), 0);  // spot 1
        r.model.moveSpot(0, QPointF(50, 50));
        QCOMPARE(r.sources.alarmValue(4), r.model.spot(0).value(QStringLiteral("value")).toDouble());
        QCOMPARE(r.sources.logValue(4), r.model.spot(0).value(QStringLiteral("value")).toDouble());
        QCOMPARE(r.model.add(1), 0);  // line 1
        const QVariantMap line = r.model.line(0);
        QCOMPARE(r.sources.alarmValue(14), line.value(QStringLiteral("max")).toDouble());
        QCOMPARE(r.sources.alarmValue(15), line.value(QStringLiteral("min")).toDouble());
        QCOMPARE(r.sources.logValue(16), line.value(QStringLiteral("average")).toDouble());
        QCOMPARE(r.model.add(2), 0);  // ROI 1
        const QVariantMap roi = r.model.roi(0);
        QCOMPARE(r.sources.alarmValue(25), roi.value(QStringLiteral("min")).toDouble());
        QCOMPARE(r.sources.logValue(31), roi.value(QStringLiteral("average")).toDouble());
        QVERIFY(std::isnan(r.sources.alarmValue(44)));  // the cursor is off
        r.model.setCursorEnabled(true);
        r.model.setCursor(QPointF(60, 60));
        QVERIFY(!std::isnan(r.sources.alarmValue(44)));
        QVERIFY(std::isnan(r.sources.logValue(60)));  // sensor drift: not available
        QVERIFY(std::isnan(r.sources.alarmValue(99)));
        r.session.close();
    }
};

QTEST_MAIN(TestAlarmsLogging)
#include "test_alarms_logging.moc"

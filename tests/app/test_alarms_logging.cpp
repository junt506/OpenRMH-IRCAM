// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Temperature alarms, periodic triggers and data logging (alarms-logging design 2026-12-13), on the synthetic P2.
#include <cmath>
#include <memory>

#include <QRegularExpression>
#include <QColor>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "live_session.h"
#include "measurement_model.h"
#include "alarms_model.h"
#include "alert_sound.h"
#include "data_logger.h"
#include "periodic_triggers.h"
#include "reading_sources.h"
#include "status_log.h"

using ircam::app::LiveSession;
using ircam::app::MeasurementModel;
using ircam::app::ReadingSources;
using ircam::app::StatusLog;
using ircam::app::AlarmsModel;
using ircam::app::PeriodicTriggers;
using ircam::app::DataLogger;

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

QStringList texts(const StatusLog& log) {
    QStringList out;
    for (const auto& l : log.lines()) out << l.text;
    return out;
}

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

    void dataSetsOneToThreePlotByDefault() {  // ThermalCameraGUI_Shown: RMH_OpenGL_EnablePlotOfDataSetx(1..3, true)
        Rig r;
        ircam::app::DataLogger logger(&r.session, &r.sources, &r.log);
        const QVariantList sets = logger.sets();
        QCOMPARE(sets.size(), 10);
        for (int i = 0; i < 10; i++) QCOMPARE(sets[i].toMap().value(QStringLiteral("enabled")).toBool(), i < 3);
    }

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
        QCOMPARE(r.sources.alarmValue(4), 0.0);  // no spot 1 yet: 0, as the original's array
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
        QCOMPARE(r.sources.alarmValue(44), 0.0);  // the cursor is off and never read
        r.model.setCursorEnabled(true);
        r.model.setCursor(QPointF(60, 60));
        const double atCursor = r.sources.alarmValue(44);
        QVERIFY(!std::isnan(atCursor) && atCursor != 0.0);
        r.model.setCursorEnabled(false);
        QCOMPARE(r.sources.alarmValue(44), atCursor);  // off again: the last reading stays
        QCOMPARE(r.sources.logValue(60), r.session.sensorDrift());  // the sensor drift (calibration design 2026-12-14)
        QVERIFY(std::isnan(r.sources.alarmValue(99)));
        r.session.close();
    }
    // Temperature alarms (RMH_ThermalViewer_ReadTemperatureAlarmStatus, _HandleTempAlarmTriggerActionEvent).
    void alarmListsAndDefaults() {
        Rig r;
        AlarmsModel alarms(&r.session, &r.sources, &r.log);
        QCOMPARE(alarms.typeNames(), QStringList({QStringLiteral("Above"), QStringLiteral("Below"), QStringLiteral("Window")}));
        QCOMPARE(alarms.actionNames().size(), 7);
        QCOMPARE(alarms.actionNames()[6], QStringLiteral("Save Frame Temp Data"));
        const QVariantMap a = alarms.alarms().first().toMap();
        QVERIFY(!a.value(QStringLiteral("enabled")).toBool());
        QCOMPARE(a.value(QStringLiteral("low")).toDouble(), 10.0);
        QCOMPARE(a.value(QStringLiteral("high")).toDouble(), 60.0);
        QCOMPARE(alarms.triggerInterval(), 1.0);
        QCOMPARE(alarms.alarms().size(), 5);
    }

    void alarmStatusFollowsTheValue() {
        Rig r;
        QVERIFY(r.start(true));
        AlarmsModel alarms(&r.session, &r.sources, &r.log);
        const double max = r.session.lastFrame()->maximum;
        alarms.set(0, QStringLiteral("source"), 0);  // Maximum Temp
        alarms.set(0, QStringLiteral("type"), 0);    // Above
        alarms.set(0, QStringLiteral("high"), max - 5.0);
        alarms.set(0, QStringLiteral("enabled"), true);
        QTRY_VERIFY(alarms.alarms().first().toMap().value(QStringLiteral("triggered")).toBool());
        QCOMPARE(alarms.alarms().first().toMap().value(QStringLiteral("status")).toString(), QStringLiteral("Triggered!"));
        QVERIFY(alarms.triggeredText().contains(QStringLiteral("1")));
        alarms.set(0, QStringLiteral("high"), max + 50.0);
        QTRY_COMPARE(alarms.alarms().first().toMap().value(QStringLiteral("status")).toString(), QStringLiteral("Normal"));
        QVERIFY(alarms.triggeredText().isEmpty());
        alarms.set(1, QStringLiteral("source"), 4);  // spot 1: absent, NaN
        alarms.set(1, QStringLiteral("type"), 2);    // Window: triggered outside
        alarms.set(1, QStringLiteral("enabled"), true);
        QTRY_VERIFY(alarms.alarms()[1].toMap().value(QStringLiteral("triggered")).toBool());
        r.session.close();
    }

    void alarmActsOnceUntilReset() {
        Rig r;
        QVERIFY(r.start(true));
        AlarmsModel alarms(&r.session, &r.sources, &r.log);
        QList<int> done;
        alarms.setActionHandler([&](int action) { done << action; });
        alarms.set(0, QStringLiteral("high"), r.session.lastFrame()->maximum - 5.0);
        alarms.set(0, QStringLiteral("action"), 5);  // Save Snapshot
        alarms.set(0, QStringLiteral("enabled"), true);
        alarms.setTriggerInterval(0.1);
        alarms.setTriggerEvents(true);
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(done.first(), 5);
        QVERIFY(alarms.alarms().first().toMap().value(QStringLiteral("executed")).toBool());
        QTest::qWait(400);
        QCOMPARE(done.size(), 1);  // once
        alarms.reset(0);
        QTRY_COMPARE(done.size(), 2);  // re-armed
        alarms.setTriggerEvents(false);
        alarms.reset(0);
        QTest::qWait(400);
        QCOMPARE(done.size(), 2);  // trigger events off: nothing
        r.session.close();
    }

    void soundOnlyWhileTriggered() {
        Rig r;
        QVERIFY(r.start(true));
        AlarmsModel alarms(&r.session, &r.sources, &r.log);
        int beeps = 0;
        alarms.setBeeperForTesting([&] { beeps++; }, 100);
        alarms.setSound(true);
        QTest::qWait(350);
        QCOMPARE(beeps, 0);  // nothing triggered
        alarms.set(0, QStringLiteral("high"), r.session.lastFrame()->maximum - 5.0);
        alarms.set(0, QStringLiteral("enabled"), true);
        QTRY_VERIFY(beeps >= 2);
        r.session.close();
    }

    // Owner's test 2026-12-16: "for the alarms one, i dont hear anything when the trigger happens".
    void anAlarmIsHeardAtOnceWithoutASwitch() {
        QSettings().remove(QStringLiteral("alarms"));
        QSettings().setValue(QStringLiteral("alarms/sound"), false);  // an earlier version's saved default
        Rig r;
        QVERIFY(r.start(true));
        AlarmsModel alarms(&r.session, &r.sources, &r.log);
        QVERIFY(alarms.sound());
        int beeps = 0;
        alarms.setBeeperForTesting([&] { beeps++; }, 60000);  // the repeat is far away: only the trigger itself
        alarms.set(0, QStringLiteral("high"), r.session.lastFrame()->maximum - 5.0);
        alarms.set(0, QStringLiteral("enabled"), true);
        QTRY_COMPARE(beeps, 1);
        // Flickering about the threshold: not a beep each time.
        for (int i = 0; i < 4; i++) {
            alarms.set(0, QStringLiteral("high"), 500.0);
            QTest::qWait(90);
            alarms.set(0, QStringLiteral("high"), r.session.lastFrame()->maximum - 5.0);
            QTest::qWait(90);
        }
        QCOMPARE(beeps, 1);
        alarms.testSound();
        QCOMPARE(beeps, 2);
        r.session.close();
        QSettings().remove(QStringLiteral("alarms"));
    }

    void theAlertIsAnAudibleWav() {
        const QByteArray wav = ircam::app::alertWav();
        QVERIFY(wav.startsWith("RIFF") && wav.mid(8, 8) == "WAVEfmt ");
        QCOMPARE(wav.size(), 44 + 48000 * 6 / 10 * 2);
        const auto* samples = reinterpret_cast<const qint16*>(wav.constData() + 44);
        int peak = 0, step = 0;
        for (int i = 0; i < 28800; i++) {
            peak = std::max(peak, std::abs(int(samples[i])));
            if (i) step = std::max(step, std::abs(int(samples[i]) - samples[i - 1]));
        }
        QVERIFY(peak > 12000 && peak < 32767);  // clearly heard, not clipped
        QVERIFY2(step < 6000, qPrintable(QString::number(step)));  // no clicks
    }

    void alarmSettingsAreRemembered() {
        Rig r;
        {
            AlarmsModel alarms(&r.session, &r.sources, &r.log);
            alarms.set(2, QStringLiteral("type"), 1);
            alarms.set(2, QStringLiteral("low"), -12.5);
            alarms.set(2, QStringLiteral("action"), 3);
            alarms.setTriggerInterval(2.5);
            alarms.setSound(false);
        }
        AlarmsModel again(&r.session, &r.sources, &r.log);
        const QVariantMap a = again.alarms()[2].toMap();
        QCOMPARE(a.value(QStringLiteral("type")).toInt(), 1);
        QCOMPARE(a.value(QStringLiteral("low")).toDouble(), -12.5);
        QCOMPARE(a.value(QStringLiteral("action")).toInt(), 3);
        QCOMPARE(again.triggerInterval(), 2.5);
        QVERIFY(!again.sound());
    }

    // Periodic triggers (RMH_ThermalViewer_TogglePeriodicTriggerTimer, _PeriodicTriggerEventTimerTickEventHandler).
    void periodicTimerNeedsLiveView() {
        Rig r;
        QVERIFY(r.start());  // stopped
        PeriodicTriggers p(&r.session, &r.log);
        p.set(0, QStringLiteral("enabled"), true);
        p.toggle();
        QVERIFY(!p.running());
        QCOMPARE(texts(r.log).last(), QStringLiteral("The Periodic Trigger Timer Is Disabled. (Can Only Be Enabled In Live View Start/RUN Mode)"));
        r.session.close();
    }

    void periodicEventsFireAndStop() {
        Rig r;
        QVERIFY(r.start(true));
        PeriodicTriggers p(&r.session, &r.log);
        QCOMPARE(p.events().size(), 5);
        QCOMPARE(p.events().first().toMap().value(QStringLiteral("interval")).toInt(), 5);
        QList<int> done;
        p.setActionHandler([&](int action) { done << action; });
        p.set(0, QStringLiteral("function"), 6);  // Save Frame Temp Data
        p.set(0, QStringLiteral("interval"), 1);
        p.set(0, QStringLiteral("disableAfter"), true);
        p.set(0, QStringLiteral("enabled"), true);
        p.set(0, QStringLiteral("interval"), 99);  // locked while enabled, as the original's controls
        QCOMPARE(p.events().first().toMap().value(QStringLiteral("interval")).toInt(), 1);
        p.toggle();
        QVERIFY(p.running());
        QTRY_VERIFY_WITH_TIMEOUT(done.size() == 1, 3000);
        QCOMPARE(done.first(), 6);
        QTRY_VERIFY_WITH_TIMEOUT(!p.running(), 3000);  // disabled after triggering: no event left, the timer stops
        QVERIFY(texts(r.log).contains(QStringLiteral("No Periodic Trigger Events Are Enabled...")));
        r.session.close();
    }

    void periodicTicksDoNotRewriteTheSettings() {  // final review: the settings were written every second
        Rig r;
        QVERIFY(r.start(true));
        PeriodicTriggers p(&r.session, &r.log);
        p.set(0, QStringLiteral("interval"), 60);
        p.set(0, QStringLiteral("enabled"), true);
        p.toggle();
        QSettings().setValue(QStringLiteral("periodic/0/interval"), 7);  // a marker a needless save would overwrite
        QTest::qWait(1300);  // one tick, nothing due
        QCOMPARE(QSettings().value(QStringLiteral("periodic/0/interval")).toInt(), 7);
        p.toggle();
        r.session.close();
    }
    // Data logging (RMH_ThermalViewer_StartDataLogging, _StopDataLogging, _DataLoggingThreadProcess).
    void loggingDefaults() {
        Rig r;
        DataLogger logger(&r.session, &r.sources, &r.log);
        QCOMPARE(logger.interval(), 0.04);
        QCOMPARE(logger.durationMinutes(), 1);
        QCOMPARE(logger.durationHours(), 0);
        QCOMPARE(logger.durationSeconds(), 0);
        QCOMPARE(logger.folder(), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
        QCOMPARE(logger.sets().size(), 10);
        QVERIFY(logger.sets().first().toMap().value(QStringLiteral("enabled")).toBool());  // sets 1-3 ticked
        QVERIFY(!logger.sets()[3].toMap().value(QStringLiteral("enabled")).toBool());
    }

    void loggingWritesAFileAndEnds() {
        Rig r;
        QVERIFY(r.start(true));
        DataLogger logger(&r.session, &r.sources, &r.log);
        QTemporaryDir dir;
        logger.chooseFolder(dir.path());
        QCOMPARE(texts(r.log).last(), QStringLiteral("New Default Data Logging File Path Was Choosen."));
        logger.setSet(0, QStringLiteral("enabled"), true);
        logger.setSet(0, QStringLiteral("source"), 0);  // Maximum Temp
        logger.setSet(1, QStringLiteral("enabled"), true);
        logger.setSet(1, QStringLiteral("source"), 3);  // Center Temp
        logger.setSet(2, QStringLiteral("enabled"), false);  // ticked by default
        logger.setCsvDelimiter(1);  // ";"
        logger.setInterval(0.1);
        logger.setDuration(0, 0, 1);  // 1 s
        logger.start();
        QVERIFY(logger.running());
        QCOMPARE(texts(r.log).last(), QStringLiteral("Data Logging Has Started."));
        logger.start();
        QCOMPARE(texts(r.log).last(), QStringLiteral("Data Logging Is Already Running!"));
        QTRY_VERIFY_WITH_TIMEOUT(!logger.running(), 4000);  // the duration ends it (silently, as the original)
        const QStringList files = QDir(dir.path()).entryList({QStringLiteral("DataLogSession_*.txt")});
        QCOMPARE(files.size(), 1);
        QVERIFY(QRegularExpression(QStringLiteral("^DataLogSession_\\d{17}\\.txt$")).match(files.first()).hasMatch());
        QFile f(dir.filePath(files.first()));
        QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
        const QStringList lines = QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(lines.first(), QStringLiteral("Sample;Time(ms);Maximum Temp;Center Temp"));
        QCOMPARE(lines.size(), 1 + 10);  // 1 s at 0.1 s: samples 1..10 (the 11th pass ends the session)
        QVERIFY(lines[1].startsWith(QStringLiteral("1;100;")));
        logger.stop();
        QCOMPARE(texts(r.log).last(), QStringLiteral("No Data Logging Session Is Running..."));
        r.session.close();
    }

    void loggingStopAndMissingFolder() {
        Rig r;
        QVERIFY(r.start(true));
        DataLogger logger(&r.session, &r.sources, &r.log);
        logger.chooseFolder(QString());
        QCOMPARE(texts(r.log).last(), QStringLiteral("No New Default Data Logging File Path Was Choosen!"));
        logger.chooseFolder(QStringLiteral("/nonexistent/logs"));
        logger.setSet(0, QStringLiteral("enabled"), true);
        logger.start();
        QVERIFY(!logger.running());
        QCOMPARE(texts(r.log).last(), QStringLiteral("Could Not Start The Data Logging In The Data Logging Path Location!"));
        QTemporaryDir dir;
        logger.chooseFolder(dir.path());
        logger.start();
        QVERIFY(logger.running());
        logger.stop();
        QVERIFY(!logger.running());
        QCOMPARE(texts(r.log).last(), QStringLiteral("Data Logging Session Has Stopped."));
        r.session.close();
    }

    void loggingSettingsAreRemembered() {
        Rig r;
        {
            DataLogger logger(&r.session, &r.sources, &r.log);
            logger.setSet(4, QStringLiteral("enabled"), true);
            logger.setSet(4, QStringLiteral("source"), 31);
            logger.setInterval(2.5);
            logger.setDuration(1, 2, 3);
        }
        DataLogger again(&r.session, &r.sources, &r.log);
        QVERIFY(again.sets()[4].toMap().value(QStringLiteral("enabled")).toBool());
        QCOMPARE(again.sets()[4].toMap().value(QStringLiteral("source")).toInt(), 31);
        QCOMPARE(again.interval(), 2.5);
        QCOMPARE(again.durationHours(), 1);
        QCOMPARE(again.durationMinutes(), 2);
        QCOMPARE(again.durationSeconds(), 3);
    }
    // Final review fixes (2026-12-13).
    void defaultsAsTheOriginal() {  // ThermalCameraGUI.h: alarm sources Max, Min, Center, TP1, TP2; data sets 1-3 ticked
        Rig r;
        AlarmsModel alarms(&r.session, &r.sources, &r.log);
        const QList<int> alarmSources = {0, 1, 3, 4, 5};
        for (int i = 0; i < 5; i++) QCOMPARE(alarms.alarms()[i].toMap().value(QStringLiteral("source")).toInt(), alarmSources[i]);
        QCOMPARE(alarms.alarms()[0].toMap().value(QStringLiteral("status")).toString(), QStringLiteral("Normal"));  // disabled: "Normal"
        DataLogger logger(&r.session, &r.sources, &r.log);
        const QList<int> setSources = {0, 1, 3, 4, 5, 14, 15, 29, 30, 59};
        for (int i = 0; i < 10; i++) {
            QCOMPARE(logger.sets()[i].toMap().value(QStringLiteral("source")).toInt(), setSources[i]);
            QCOMPARE(logger.sets()[i].toMap().value(QStringLiteral("enabled")).toBool(), i < 3);
        }
    }

    void absentElementsReadAsTheOriginal() {  // 0 before an element exists, its last value after it is removed
        Rig r;
        QVERIFY(r.start());
        QCOMPARE(r.sources.alarmValue(4), 0.0);  // spot 1 never placed
        QCOMPARE(r.sources.logValue(16), 0.0);   // line 1 average
        QCOMPARE(r.model.add(0), 0);
        r.model.moveSpot(0, QPointF(80, 60));
        const double v = r.sources.alarmValue(4);
        QVERIFY(v != 0.0);
        r.model.remove(0, 0);
        QCOMPARE(r.sources.alarmValue(4), v);  // the last value stays (the original's arrays are never cleared)
        QCOMPARE(r.sources.logValue(2), r.session.lastFrame()->average);  // "Average Temp" is the average (D34)
        r.session.close();
    }

    void alarmChangesWaitForTheNextFrame() {  // the original's change handlers reset the status to "Normal"
        Rig r;
        AlarmsModel alarms(&r.session, &r.sources, &r.log);  // no camera: no frame
        alarms.set(0, QStringLiteral("type"), 2);  // Window: 0 is outside 10..60
        alarms.set(0, QStringLiteral("enabled"), true);
        QCOMPARE(alarms.alarms()[0].toMap().value(QStringLiteral("status")).toString(), QStringLiteral("Normal"));
        QVERIFY(alarms.triggeredText().isEmpty());
    }
    void dataSetColoursAndWidths() {  // the plot's data set rows (ThermalCameraGUI DataSetNColorPanel / DataSetNUpDown)
        Rig r;
        {
            DataLogger logger(&r.session, &r.sources, &r.log);
            const QList<QColor> colours = {QColor(255, 0, 0),   QColor(0, 0, 255),     QColor(0, 255, 0),   QColor(255, 255, 0),
                                           QColor(255, 128, 0), QColor(255, 0, 255),   QColor(0, 255, 255), QColor(255, 255, 255),
                                           QColor(128, 128, 128), QColor(128, 255, 128)};
            for (int i = 0; i < 10; i++) {
                QCOMPARE(logger.sets()[i].toMap().value(QStringLiteral("color")).value<QColor>(), colours[i]);
                QCOMPARE(logger.sets()[i].toMap().value(QStringLiteral("width")).toInt(), 1);
            }
            logger.setSet(0, QStringLiteral("width"), 9);
            QCOMPARE(logger.sets()[0].toMap().value(QStringLiteral("width")).toInt(), 5);  // 1-5
            logger.setSet(0, QStringLiteral("width"), 0);
            QCOMPARE(logger.sets()[0].toMap().value(QStringLiteral("width")).toInt(), 1);
            logger.setSet(1, QStringLiteral("width"), 3);
            logger.setSet(1, QStringLiteral("color"), QColor(10, 20, 30));
        }
        DataLogger again(&r.session, &r.sources, &r.log);  // remembered
        QCOMPARE(again.sets()[1].toMap().value(QStringLiteral("width")).toInt(), 3);
        QCOMPARE(again.sets()[1].toMap().value(QStringLiteral("color")).value<QColor>(), QColor(10, 20, 30));
    }
};

QTEST_MAIN(TestAlarmsLogging)
#include "test_alarms_logging.moc"

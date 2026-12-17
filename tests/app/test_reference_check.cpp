// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Checking the camera against a thermometer (ADR-051), on the synthetic P2.
#include <memory>

#include <QSettings>
#include <QStandardPaths>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "ircam/temperature.h"
#include "live_session.h"
#include "reference_check.h"
#include "status_log.h"

using ircam::app::LiveSession;
using ircam::app::ReferenceCheck;
using ircam::app::StatusLog;

namespace {

bool openSynthetic(LiveSession& session) {
    ircam::cam::SyntheticP2Backend::Options o;
    o.realtime = true;
    auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
    const auto device = backend->enumerate().front();
    return session.open(std::move(backend), device) && QTest::qWaitFor([&] { return session.framesProcessed() >= 3; }, 5000);
}

double middle(LiveSession& s) { return s.pipeline()->temperatureAt(128, 96); }

}  // namespace

class TestReferenceCheck : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("ircam-tests"));
        QCoreApplication::setApplicationName(QStringLiteral("reference-check"));
    }
    void init() {
        QSettings().remove(QStringLiteral("reference"));
        ircam::setTemperatureModel(ircam::TemperatureModel::Radiometric);
    }
    void cleanup() {
        ircam::setTemperatureModel(ircam::TemperatureModel::Original);
        QSettings().remove(QStringLiteral("reference"));
    }

    void theReadingBecomesTheThermometers() {
        LiveSession session;
        StatusLog log;
        ReferenceCheck check(&session, &log);
        QVERIFY(!check.available());
        check.add(20.0);  // no camera: refused with a message
        QCOMPARE(log.lines().size(), 1u);
        QVERIFY(openSynthetic(session));
        QVERIFY(check.available());
        session.setRunning(false);
        const double before = middle(session);
        check.add(before + 1.5);
        QCOMPARE(check.points().size(), 1);
        QVERIFY2(std::abs(middle(session) - (before + 1.5)) < 0.1, qPrintable(QString::number(middle(session) - before)));  // at once
        QVERIFY2(check.summary().contains(QStringLiteral("+1.")), qPrintable(check.summary()));
        check.setEnabled(false);
        QVERIFY(std::abs(middle(session) - before) < 1e-9);
        check.setEnabled(true);
        check.clear();
        QVERIFY(std::abs(middle(session) - before) < 1e-9);
        QVERIFY(check.points().isEmpty());
        session.close();
    }

    void aRunningCameraIsMeasuredForASecond() {
        LiveSession session;
        StatusLog log;
        ReferenceCheck check(&session, &log);
        QVERIFY(openSynthetic(session));
        check.add(middle(session) - 1.0);
        QVERIFY(check.measuring());
        QCOMPARE(check.points().size(), 0);
        QTRY_VERIFY_WITH_TIMEOUT(!check.measuring(), 5000);
        QCOMPARE(check.points().size(), 1);
        check.add(20.0);
        QVERIFY(check.measuring());
        session.close();  // the camera goes: no point from half a measurement
        QVERIFY(!check.measuring());
        QCOMPARE(check.points().size(), 1);
    }

    void nonsenseIsRefusedAndChangesNothing() {
        LiveSession session;
        StatusLog log;
        ReferenceCheck check(&session, &log);
        QVERIFY(openSynthetic(session));
        session.setRunning(false);
        const double before = middle(session);
        check.add(before + 40.0);  // forgot the emissivity, or aimed elsewhere
        QVERIFY(check.points().isEmpty());
        QVERIFY(std::abs(middle(session) - before) < 1e-9);
        QVERIFY(log.lines().back().text.contains(QStringLiteral("Too Far Apart")));
        session.close();
    }

    void fahrenheitIsUnderstood() {
        LiveSession session;
        StatusLog log;
        ReferenceCheck check(&session, &log);
        QVERIFY(openSynthetic(session));
        session.setRunning(false);
        const double before = middle(session);
        session.setUnit(QStringLiteral("°F"), 1.8f, 32.0f);
        check.add((before + 2.0) * 1.8 + 32.0);
        session.setUnit(QStringLiteral("°C"), 1.0f, 0.0f);
        session.readingsChanged();
        QVERIFY2(std::abs(middle(session) - before - 2.0) < 0.1, qPrintable(QString::number(middle(session) - before)));
        session.close();
    }

    void itIsRemembered() {
        double corrected = 0;
        {
            LiveSession session;
            StatusLog log;
            ReferenceCheck check(&session, &log);
            QVERIFY(openSynthetic(session));
            session.setRunning(false);
            check.add(middle(session) + 1.5);
            check.add(middle(session) + 0.5);
            check.removeLast();  // written again and again, as a user does
            corrected = ircam::apparentCorrection().offset;
            QVERIFY(corrected > 1.0);
            session.close();
        }
        QVERIFY(ircam::apparentCorrection().none());  // gone with its owner
        LiveSession session;
        StatusLog log;
        ReferenceCheck again(&session, &log);
        QCOMPARE(again.points().size(), 1);
        QVERIFY(std::abs(ircam::apparentCorrection().offset - corrected) < 1e-9);
        again.clear();
        LiveSession other;
        QCOMPARE(ReferenceCheck(&other, &log).points().size(), 0);  // cleared stays cleared
    }

    void aDamagedSettingIsNoCorrection() {
        QSettings().setValue(QStringLiteral("reference/points"), QStringList{QStringLiteral("nonsense"), QStringLiteral("nan 1 2 3")});
        LiveSession session;
        StatusLog log;
        ReferenceCheck check(&session, &log);
        QCOMPARE(check.points().size(), 0);
        QVERIFY(ircam::apparentCorrection().none());
    }
};

QTEST_MAIN(TestReferenceCheck)
#include "test_reference_check.moc"

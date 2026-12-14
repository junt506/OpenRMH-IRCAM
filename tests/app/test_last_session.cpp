// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The last session's settings (session design 2026-12-14): RMH_Application_SaveSession.
#include <QColor>
#include <QSettings>
#include <QStandardPaths>
#include <QTest>

#include "live_session.h"
#include "measurement_model.h"
#include "session_store.h"
#include "status_log.h"

using ircam::app::LiveSession;
using ircam::app::MeasurementModel;
using ircam::app::SessionStore;
using ircam::app::StatusLog;

namespace {

QStringList texts(const StatusLog& log) {
    QStringList out;
    for (const auto& l : log.lines()) out << l.text;
    return out;
}

}  // namespace

class TestSession : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("ircam-tests"));
        QCoreApplication::setApplicationName(QStringLiteral("session"));
    }
    void init() { QSettings().clear(); }

    void firstStartMessage() {
        LiveSession session;
        StatusLog log;
        MeasurementModel model(&session, &log);
        SessionStore store(&session, &model, &log);
        store.load();
        QCOMPARE(texts(log).last(), QStringLiteral("No Session Configuration File Found!"));
        QCOMPARE(session.livePalette(), 44);  // the defaults stay
    }

    void savedAndSetAgain() {
        {
            LiveSession session;
            StatusLog log;
            MeasurementModel model(&session, &log);
            SessionStore store(&session, &model, &log);
            store.load();
            session.setLivePalette(3);
            session.setDualPalette(7);
            session.setFixedAspect(false);
            session.setUpscale(ircam::render::Upscale::Nearest);  // enhanced resolution off
            session.settings().adaptFullPaletteRange = false;
            model.setLabelBackground(false);
            model.setProperty("maxColour", QColor(1, 2, 3));
            model.setProperty("roiPassive", QColor(4, 5, 6));
            store.save();  // MainGUI_FormClosing
        }
        LiveSession session;
        StatusLog log;
        MeasurementModel model(&session, &log);
        SessionStore store(&session, &model, &log);
        store.load();
        const QStringList t = texts(log);
        QVERIFY(t.contains(QStringLiteral("Session Configuration File Found.")));
        QVERIFY(t.contains(QStringLiteral("Loading Last Session Configuration...")));
        QCOMPARE(t.last(), QStringLiteral("Session Configuration Set."));
        QCOMPARE(session.livePalette(), 3);
        QCOMPARE(session.dualPalette(), 7);
        QVERIFY(!session.fixedAspect());
        QCOMPARE(session.upscale(), ircam::render::Upscale::Nearest);
        QVERIFY(!session.settings().adaptFullPaletteRange);
        QVERIFY(!model.labelBackground());
        QCOMPARE(model.property("maxColour").value<QColor>(), QColor(1, 2, 3));
        QCOMPARE(model.property("roiPassive").value<QColor>(), QColor(4, 5, 6));
    }

    void savedOnChange() {  // a crash keeps what was changed
        {
            LiveSession session;
            StatusLog log;
            MeasurementModel model(&session, &log);
            SessionStore store(&session, &model, &log);
            store.load();
            session.setLivePalette(12);
            model.setProperty("lineSelected", QColor(9, 8, 7));
        }  // no save()
        LiveSession session;
        StatusLog log;
        MeasurementModel model(&session, &log);
        SessionStore store(&session, &model, &log);
        store.load();
        QCOMPARE(session.livePalette(), 12);
        QCOMPARE(model.property("lineSelected").value<QColor>(), QColor(9, 8, 7));
    }

    void outOfRangeIgnored() {
        QSettings s;
        s.setValue(QStringLiteral("session/saved"), true);
        s.setValue(QStringLiteral("session/livePalette"), 999);
        s.sync();
        LiveSession session;
        StatusLog log;
        MeasurementModel model(&session, &log);
        SessionStore store(&session, &model, &log);
        store.load();
        QCOMPARE(session.livePalette(), 44);
    }
};

QTEST_MAIN(TestSession)
#include "test_last_session.moc"

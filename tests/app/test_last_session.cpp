// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The last session's settings (session design 2026-12-14): RMH_Application_SaveSession.
#include <QColor>
#include <QSettings>
#include <QStandardPaths>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include "ircam/session.h"
#include "ircam/temperature.h"
#include "live_session.h"
#include "source_catalog.h"
#include "measurement_model.h"
#include "session_store.h"
#include "status_log.h"

using ircam::app::LiveSession;
using ircam::app::MeasurementModel;
using ircam::app::SessionStore;
using ircam::app::SourceCatalog;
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

    // The viewer's own names, not the tests': without an organisation's name Windows kept no setting at all (2026-12-16).
    void theViewersSettingsAreKept() {
        const QString organisation = QCoreApplication::organizationName(), application = QCoreApplication::applicationName();
        QCoreApplication::setOrganizationName(QString());
        SessionStore::nameApplication();
        const QString key = QStringLiteral("tests/kept");
        QSettings().setValue(key, 42);
        const int kept = QSettings().value(key).toInt();
        QSettings().remove(QStringLiteral("tests"));
        QCoreApplication::setOrganizationName(organisation);
        QCoreApplication::setApplicationName(application);
        QCOMPARE(kept, 42);
    }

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
            QVERIFY(session.ultraResolution());  // on by default (UltraResolutionEnableFlag = true)
            session.setUltraResolution(false);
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
        QVERIFY(!session.ultraResolution());  // [78]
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

    // Final review fixes (2026-12-14).
    void importsTheWindowsSessionFile() {  // HANDOVER Phase 4: "plus import of the legacy session file"
        QTemporaryDir docs;
        ircam::Session legacy;
        legacy.paletteIndex = 7;
        legacy.dualPaletteIndex = 3;
        legacy.fixedAspectRatio = false;
        legacy.labelBackground = false;
        legacy.maxCrosshairColor = {1, 2, 3};
        legacy.plotLineColors[2] = {9, 9, 9};
        legacy.snapshotPath = docs.filePath(QStringLiteral("shots")).toStdString();
        legacy.loggingPath = docs.filePath(QStringLiteral("logs")).toStdString();
        legacy.recordingPath = docs.filePath(QStringLiteral("videos")).toStdString();
        legacy.fullFrameCsvDelimiter = 2;
        legacy.dataLoggingCsvDelimiter = 1;
        legacy.recordingFrameRate = 12;
        legacy.popUpDontShow = true;
        legacy.ultraResolution = false;
        QFile f(docs.filePath(QString::fromLatin1(ircam::kSessionFileName.data(), qsizetype(ircam::kSessionFileName.size()))));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write(QByteArray::fromStdString(ircam::serializeSession(legacy)));
        f.close();
        SessionStore::importLegacy(docs.path());  // main(), before the app's parts read their settings
        QSettings s;
        QCOMPARE(s.value(QStringLiteral("captures/snapshotFolder")).toString(), docs.filePath(QStringLiteral("shots")));
        QCOMPARE(s.value(QStringLiteral("captures/recordingFolder")).toString(), docs.filePath(QStringLiteral("videos")));
        QCOMPARE(s.value(QStringLiteral("logging/folder")).toString(), docs.filePath(QStringLiteral("logs")));
        QCOMPARE(s.value(QStringLiteral("captures/csvDelimiter")).toInt(), 2);
        QCOMPARE(s.value(QStringLiteral("logging/delimiter")).toInt(), 1);
        QCOMPARE(s.value(QStringLiteral("captures/recordingFps")).toInt(), 12);
        QCOMPARE(s.value(QStringLiteral("logging/set2/color")).value<QColor>(), QColor(9, 9, 9));
        QCOMPARE(s.value(QStringLiteral("help/driverNoticeDismissed")).toBool(), true);  // [76] PopUpDialogDontShowFlag
        LiveSession session;
        StatusLog log;
        MeasurementModel model(&session, &log);
        SessionStore store(&session, &model, &log);
        store.load();
        const QStringList t = texts(log);
        QVERIFY(t.contains(QStringLiteral("Session Configuration File Found.")));
        QCOMPARE(t.last(), QStringLiteral("Session Configuration Set."));
        QCOMPARE(session.livePalette(), 7);
        QVERIFY(!session.ultraResolution());
        QCOMPARE(session.dualPalette(), 3);
        QVERIFY(!session.fixedAspect());
        QVERIFY(!model.labelBackground());
        QCOMPARE(model.property("maxColour").value<QColor>(), QColor(1, 2, 3));
        SessionStore::importLegacy(docs.path());  // a second start: the port's own settings win
        QCOMPARE(QSettings().value(QStringLiteral("session/livePalette")).toInt(), 7);
    }

    void aShortWindowsSessionFileIsReported() {
        QTemporaryDir docs;
        QFile f(docs.filePath(QStringLiteral("IRCAMApplicationPreset.txt")));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("- IRCAM Thermal Viewer: Application Configuration Data -\n5\n");
        f.close();
        SessionStore::importLegacy(docs.path());
        LiveSession session;
        StatusLog log;
        MeasurementModel model(&session, &log);
        SessionStore store(&session, &model, &log);
        store.load();
        QVERIFY(texts(log).contains(QStringLiteral("Session Configuration File Is Empty Or Length Error!")));
        QCOMPARE(session.livePalette(), 44);
    }

    void smoothingMethodAndCorruptValues() {
        ircam::setTemperatureModel(ircam::TemperatureModel::Original);
        {
            LiveSession session;
            StatusLog log;
            MeasurementModel model(&session, &log);
            SessionStore store(&session, &model, &log);
            store.load();
            session.setSmoothUpscaleMode(2);
            QVERIFY(session.radiometricModel());  // the viewfinder's default, set by load() without a saved value
            session.setRadiometricModel(false);
            session.setUpscale(session.smoothUpscale());
            store.save();
        }
        QSettings().setValue(QStringLiteral("session/dualPalette"), QStringLiteral("garbage"));
        LiveSession session;
        StatusLog log;
        MeasurementModel model(&session, &log);
        SessionStore store(&session, &model, &log);
        store.load();
        QCOMPARE(session.smoothUpscaleMode(), 2);
        QVERIFY(!session.radiometricModel());  // ADR-045: the temperature model is remembered
        QCOMPARE(session.upscale(), session.smoothUpscale());
        QCOMPARE(session.dualPalette(), 10);  // a non-number is ignored (not palette 0)
    }

    void theLastCameraIsPreselected() {  // ThermalCameraGUI: the saved camera index back in the list
        const QStringList keys = {QStringLiteral("synthetic"), QStringLiteral("v4l2:a"), QStringLiteral("v4l2:b")};
        QCOMPARE(SourceCatalog::preferredIndex(keys, QStringLiteral("v4l2:b")), 2);
        QCOMPARE(SourceCatalog::preferredIndex(keys, QStringLiteral("v4l2:gone")), 1);  // the first real camera
        QCOMPARE(SourceCatalog::preferredIndex(keys, QString()), 1);
        QCOMPARE(SourceCatalog::preferredIndex({QStringLiteral("synthetic")}, QString()), 0);  // no camera plugged in
        QCOMPARE(SourceCatalog::preferredIndex(keys, QStringLiteral("synthetic")), 0);  // chosen last time
    }
};

QTEST_MAIN(TestSession)
#include "test_last_session.moc"

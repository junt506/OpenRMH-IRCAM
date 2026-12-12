// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Smart tracking in the app (design 2026-12-12 Part B): TrackingModel on the synthetic P2.
#include <memory>

#include <QCoreApplication>
#include <QRectF>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "live_session.h"
#include "tracking_model.h"

using ircam::app::LiveSession;
using ircam::app::TrackingModel;

namespace {

bool openSynthetic(LiveSession& session) {
    ircam::cam::SyntheticP2Backend::Options o;
    o.realtime = true;
    auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
    const auto device = backend->enumerate().front();
    return session.open(std::move(backend), device);
}

QVariantMap firstTrack(const TrackingModel& m) {
    const QVariantList t = m.tracks();
    return t.isEmpty() ? QVariantMap() : t.first().toMap();
}

}  // namespace

class TestTracking : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("ircam-tests"));
        QCoreApplication::setApplicationName(QStringLiteral("tracking"));
        QSettings().clear();
    }

    void trackingFindsTheSyntheticHand() {
        LiveSession session;
        TrackingModel tracking(&session);
        tracking.setPreset(1);  // Human: the synthetic 34 degC disc
        tracking.setEnabled(true);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(!tracking.tracks().isEmpty(), 3000);
        const QVariantMap t = firstTrack(tracking);
        const QRectF box = t.value(QStringLiteral("box")).toRectF();
        const ircam::LiveFrame* f = session.lastFrame();
        QVERIFY(f);
        QVERIFY2(box.adjusted(-3, -3, 3, 3).contains(QPointF(f->maxX, f->maxY)),
                 qPrintable(QStringLiteral("box %1,%2 %3x%4; max at %5,%6").arg(box.x()).arg(box.y()).arg(box.width()).arg(box.height())
                                .arg(f->maxX).arg(f->maxY)));
        QCOMPARE(t.value(QStringLiteral("slot")).toInt(), 0);
        QVERIFY(t.value(QStringLiteral("label")).toString().startsWith(QStringLiteral("Max: ")));
        session.close();
    }

    void trackingResetsOnANewCamera() {
        LiveSession session;
        TrackingModel tracking(&session);
        tracking.setPreset(1);  // Human
        tracking.setEnabled(true);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(!tracking.tracks().isEmpty(), 3000);
        session.close();
        QVERIFY(tracking.tracks().isEmpty());
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(!tracking.tracks().isEmpty(), 3000);
        session.close();
    }

    void pinAndDismissFromTheModel() {
        LiveSession session;
        TrackingModel tracking(&session);
        tracking.setPreset(1);  // Human
        tracking.setEnabled(true);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(!tracking.tracks().isEmpty(), 3000);
        const int id = firstTrack(tracking).value(QStringLiteral("id")).toInt();
        tracking.pin(id);
        QTRY_VERIFY(firstTrack(tracking).value(QStringLiteral("pinned")).toBool());
        tracking.pin(id);  // toggles
        QTRY_VERIFY(!firstTrack(tracking).value(QStringLiteral("pinned")).toBool());
        tracking.dismiss(id);
        QTRY_VERIFY(tracking.tracks().isEmpty());
        session.close();
    }

    void customPresetIsRemembered() {
        LiveSession session;
        {
            TrackingModel tracking(&session);
            tracking.setCustom(0.8, 10, 500, 15.0, 45.0);
        }
        TrackingModel again(&session);
        QCOMPARE(again.customWarmth(), 0.8);
        QCOMPARE(again.customMinArea(), 10);
        QCOMPARE(again.customMaxArea(), 500);
        QCOMPARE(again.customMinTemp(), 15.0);
        QCOMPARE(again.customMaxTemp(), 45.0);
        QCOMPARE(again.presetNames().size(), 7);
    }

    void cameraLossEndsTheTracks() {
        LiveSession session;
        TrackingModel tracking(&session);
        tracking.setPreset(1);  // Human
        tracking.setEnabled(true);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(!tracking.tracks().isEmpty(), 3000);
        session.setRunning(false);  // frames stop, as when the cable is pulled
        QVERIFY(QMetaObject::invokeMethod(&session, "cameraError", Q_ARG(QString, QStringLiteral("Connection To The Thermal Camera Was Lost!"))));
        QVERIFY(tracking.tracks().isEmpty());
        session.close();
    }

    void customSensitivityIsRemembered() {
        LiveSession session;
        {
            TrackingModel tracking(&session);
            tracking.setPreset(ircam::kCustomPreset);
            tracking.setSensitivity(0.9);
        }
        TrackingModel again(&session);
        QCOMPARE(again.customWarmth(), 0.9);
        again.setPreset(ircam::kCustomPreset);
        QCOMPARE(again.presetWarmth(), 0.9);
    }

    void modesSwitch() {  // HOTTEST (default), ALL, MOVING: one choice instead of TRACK + MOVE
        LiveSession session;
        TrackingModel tracking(&session);
        QCOMPARE(tracking.mode(), 0);
        QCOMPARE(tracking.preset(), 0);  // Any
        QSignalSpy changed(&tracking, &TrackingModel::settingsChanged);
        tracking.setMode(2);
        QCOMPARE(tracking.mode(), 2);
        QVERIFY(!changed.isEmpty());
        tracking.setPreset(4);  // Drone: the mode stays the user's
        QCOMPARE(tracking.mode(), 2);
        tracking.setMode(1);
        QCOMPARE(tracking.mode(), 1);
        tracking.setMode(7);
        QCOMPARE(tracking.mode(), 2);  // clamped
    }

    void hottestModeLocksOneTarget() {
        LiveSession session;
        TrackingModel tracking(&session);
        tracking.setPreset(1);  // Human: the synthetic 34 degC disc
        tracking.setEnabled(true);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(tracking.count() == 1, 3000);
        QVERIFY(firstTrack(tracking).value(QStringLiteral("locked")).toBool());
        QVERIFY(tracking.candidates().isEmpty());  // nothing else warm in the synthetic scene
        tracking.setMode(1);  // ALL: tiles, none locked
        QTRY_VERIFY_WITH_TIMEOUT(tracking.count() == 1 && !firstTrack(tracking).value(QStringLiteral("locked")).toBool(), 3000);
        session.close();
    }

    void lockAtFromTheModel() {
        LiveSession session;
        TrackingModel tracking(&session);
        tracking.setPreset(1);  // Human
        tracking.setEnabled(true);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(tracking.count() == 1, 3000);
        session.setRunning(false);
        QTest::qWait(50);
        const QRectF box = firstTrack(tracking).value(QStringLiteral("box")).toRectF();
        QVERIFY(tracking.lockAt(box.center().x(), box.center().y()));
        QVERIFY(!tracking.lockAt(box.center().x() + 200, box.center().y() + 200));
        QCOMPARE(tracking.count(), 1);
        session.close();
    }

    void reselectingTheModeKeepsTheLock() {  // clicking the lit HOTTEST again must not move a chosen lock
        LiveSession session;
        TrackingModel tracking(&session);
        QSignalSpy changed(&tracking, &TrackingModel::settingsChanged);
        tracking.setMode(0);
        QVERIFY(changed.isEmpty());
    }

    void readingsAreUntouched() {
        LiveSession session;
        TrackingModel tracking(&session);
        tracking.setPreset(1);  // Human
        tracking.setEnabled(true);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(!tracking.tracks().isEmpty(), 3000);
        session.setRunning(false);
        QTest::qWait(50);
        const ircam::LiveFrame before = *session.lastFrame();
        tracking.update();  // once more on the same frame
        const ircam::LiveFrame after = *session.lastFrame();
        QVERIFY(before.thermal == after.thermal);
        QCOMPARE(before.maximum, after.maximum);
        QVERIFY(before.agc == after.agc);
        session.close();
    }
};

QTEST_MAIN(TestTracking)
#include "test_tracking.moc"

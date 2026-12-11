// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Qt Quick viewfinder: loads the real Main.qml through ViewfinderApp and checks it on screen.
#include <cmath>
#include <cstdlib>
#include <memory>

#include <QFontDatabase>
#include <QtQml/qqmlextensionplugin.h>
#include <QCoreApplication>
#include <QLineF>
#include <QQuickItem>
#include <QWheelEvent>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QSignalSpy>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "live_view.h"
#include "temperature_tape_item.h"
#include "thermal_image_item.h"
#include "tracker_model.h"
#include "viewfinder_app.h"

Q_IMPORT_QML_PLUGIN(IrcamUiPlugin)

using ircam::app::ViewfinderApp;

namespace {

bool openSynthetic(ircam::app::LiveSession& session) {
    ircam::cam::SyntheticP2Backend::Options o;
    o.realtime = true;
    auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
    const auto device = backend->enumerate().front();
    QString error;
    const bool ok = session.open(std::move(backend), device, &error);
    if (!ok) qWarning("%s", qPrintable(error));
    return ok;
}

bool openSynthetic(ViewfinderApp& app) { return openSynthetic(app.session()); }

// Loads Main.qml at 640 x 480 and waits until it is on screen; false (and the test skips) without a window system.
bool show(ViewfinderApp& app) {
    if (!app.load()) return false;
    QQuickWindow* w = app.window();
    w->resize(640, 480);
    w->show();
    return QTest::qWaitForWindowExposed(w);
}

template <typename T>
T* find(ViewfinderApp& app, const char* name) {
    return app.window()->findChild<T*>(QString::fromLatin1(name));
}

}  // namespace

class TestViewfinder : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        ViewfinderApp::configureGraphics();  // OpenGL backend, 3.3 core: before the first window
    }

    void fitImageMatchesLiveView() {
        using ircam::app::fitImage;
        QCOMPARE(fitImage({800, 300}, {256, 192}, true), QRect(200, 0, 400, 300));
        QCOMPARE(fitImage({400, 900}, {256, 192}, true), QRect(0, 300, 400, 300));
        QCOMPARE(fitImage({800, 300}, {256, 192}, false), QRect(0, 0, 800, 300));
        QCOMPARE(fitImage({800, 300}, {0, 0}, true), QRect(0, 0, 800, 300));
    }

    void fontsAreBundled() {
        ViewfinderApp::loadFonts();
        const QStringList families = QFontDatabase::families();
        QVERIFY2(families.contains(QStringLiteral("Big Shoulders Display")), qPrintable(families.join(", ")));
        QVERIFY2(families.contains(QStringLiteral("Martian Mono")), qPrintable(families.join(", ")));
    }

    void viewfinderShowsTheLiveImage() {
        ViewfinderApp app;
        if (!show(app)) {
            if (std::getenv("IRCAM_REQUIRE_GL")) QFAIL("no window system / OpenGL");
            QSKIP("no window system here");
        }
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QVERIFY(image);
        app.session().settings().sharpening = false;
        app.session().setUpscale(ircam::render::Upscale::Nearest);
        app.session().setFixedAspect(false);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 3, 5000);
        app.session().setRunning(false);
        QTest::qWait(150);  // the stopped frame reaches the screen
        const QImage shot = app.window()->grabWindow();
        const ircam::LiveFrame* frame = app.session().lastFrame();
        QVERIFY(frame);
        QCOMPARE(image->imageRect(), QRectF(0, 0, image->width(), image->height()));
        const auto rgb = app.session().pipeline()->mapCpu();
        const double sx = shot.width() / image->width(), sy = shot.height() / image->height();
        int bad = 0;
        // Away from the overlays (status line on top, the temperature tape on the right, toasts at the bottom).
        auto* tape = find<QQuickItem>(app, "temperatureTape");
        QVERIFY(tape);
        const QRectF covered = tape->mapRectToScene(QRectF(0, 0, tape->width(), tape->height()));
        int sampled = 0;
        for (auto [x, y] : {std::pair{20, 60}, {128, 96}, {150, 140}, {180, 40}, {60, 120}, {100, 30}}) {
            const QPointF c = image->imageToItem(x + 0.5, y + 0.5);
            if (covered.contains(c)) continue;
            sampled++;
            const QColor got = shot.pixelColor(int(c.x() * sx), int(c.y() * sy));
            const std::size_t i = (std::size_t(y) * 256 + x) * 3;
            const auto to8 = [](std::uint16_t v) { return (int(v) * 255 + 32767) / 65535; };
            if (std::abs(got.red() - to8(rgb[i])) > 1 || std::abs(got.green() - to8(rgb[i + 1])) > 1 ||
                std::abs(got.blue() - to8(rgb[i + 2])) > 1) {
                qInfo("(%d,%d) screen %d,%d,%d expected %d,%d,%d", x, y, got.red(), got.green(), got.blue(), to8(rgb[i]),
                      to8(rgb[i + 1]), to8(rgb[i + 2]));
                bad++;
            }
        }
        QCOMPARE(bad, 0);
        QVERIFY(sampled >= 4);
        app.session().close();
    }

    void statusLineShowsCameraAndRate() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* line = find<QQuickItem>(app, "statusLine");
        QVERIFY(line);
        QCOMPARE(line->property("text").toString(), QStringLiteral("NO CAMERA"));
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(line->property("text").toString().contains(QStringLiteral(" FPS · LOST 0")), 3000);
        app.session().close();
        QTRY_COMPARE(line->property("text").toString(), QStringLiteral("NO CAMERA"));
    }

    void unitChangeShowsAToastInTheLegacyColour() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* toasts = find<QQuickItem>(app, "toasts");
        QVERIFY(toasts);
        app.tools().press(ircam::app::ToolController::UnitF);
        QTRY_VERIFY(toasts->property("texts").toStringList().contains(
            QStringLiteral("Temperature Measurement Unit Changed To: Fahrenheit.")));
        QCOMPARE(toasts->property("colours").toList().last().value<QColor>(), QColor(Qt::white));
        app.statusLog().writeLine("Connection To The Thermal Camera Was Lost!", ircam::StatusType::Error);
        QTRY_COMPARE(toasts->property("colours").toList().last().value<QColor>(), QColor(Qt::red));
        for (int i = 0; i < 6; i++) app.statusLog().writeLine("line " + std::to_string(i), ircam::StatusType::Normal);
        QTRY_VERIFY(toasts->property("texts").toStringList().size() <= 4);  // at most 4 on screen
    }

    void lostCameraShowsAnErrorToast() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* toasts = find<QQuickItem>(app, "toasts");
        QVERIFY(toasts);
        emit app.session().cameraError(QStringLiteral("Connection To The Thermal Camera Was Lost!"));
        QTRY_VERIFY(toasts->property("texts").toStringList().contains(QStringLiteral("Connection To The Thermal Camera Was Lost!")));
        QCOMPARE(app.statusLog().lines().back().type, ircam::StatusType::Error);
    }

    void tapeDragMovesTheMaxTag() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* tape = find<ircam::app::TemperatureTapeItem>(app, "temperatureTape");
        QVERIFY(tape);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        QSignalSpy changed(tape, &ircam::app::TemperatureTapeItem::rangeChanged);
        auto scene = [&](double ux, double uy) { return tape->mapToScene(tape->unitsToItem(ux, uy)).toPoint(); };
        const QPoint from = scene(4, 8), to = scene(4, 72);
        QTest::mousePress(app.window(), Qt::LeftButton, {}, from);
        QTest::mouseMove(app.window(), to);
        QTest::mouseRelease(app.window(), Qt::LeftButton, {}, to);
        QVERIFY(changed.count() >= 1);
        QVERIFY2(std::abs(app.session().pipeline()->colorBar().tagY(ircam::ColorBarModel::kMaxTag) - 72.0) <= 1.0,
                 qPrintable(QString::number(app.session().pipeline()->colorBar().tagY(ircam::ColorBarModel::kMaxTag))));
        app.session().close();
    }

    void tapeWheelOffsetsAsLegacy() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* tape = find<ircam::app::TemperatureTapeItem>(app, "temperatureTape");
        QVERIFY(tape);
        tape->model().setRange(40.0f, 20.0f);
        const QPoint at = tape->mapToScene(tape->unitsToItem(12, 50)).toPoint();
        QWheelEvent e(QPointF(at), app.window()->mapToGlobal(QPointF(at)), {}, {0, 120}, Qt::NoButton, {}, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(app.window(), &e);
        QCOMPARE(tape->model().maxOffset(), 1.0f);
    }

    void tapeIdleWithoutCamera() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* tape = find<ircam::app::TemperatureTapeItem>(app, "temperatureTape");
        QVERIFY(tape);
        QVERIFY(tape->width() > 0 && tape->height() > 0);
        QCOMPARE(tape->tickLabels().size(), 17);  // 15 minor + 2 major, as the original's default
        QCOMPARE(tape->tickLabels().front(), QStringLiteral("0.00 °C"));
    }

    void tapeShowsLegacyLabels() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* tape = find<ircam::app::TemperatureTapeItem>(app, "temperatureTape");
        QVERIFY(tape);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        QTRY_VERIFY(&tape->model() == &app.session().pipeline()->colorBar());
        QStringList expected;
        for (const auto& t : app.session().pipeline()->colorBar().labels(15, app.session().unit().toStdString()).ticks)
            expected << QString::fromStdString(t);
        QCOMPARE(tape->tickLabels(), expected);
        app.session().close();
    }

    void trackerLabelIsTheFrameExtreme() {
        ircam::app::LiveSession session;
        ircam::app::TrackerModel trackers(&session);
        session.tracking().maximum = true;
        session.tracking().minimum = true;
        QVERIFY(openSynthetic(session));
        for (int i = 0; i < 5; i++) {
            const auto before = session.framesProcessed();
            QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() > before, 3000);
            const ircam::LiveFrame* f = session.lastFrame();
            QCOMPARE(trackers.maximum()->label(), ircam::app::LiveView::temperatureLabel("Max", f->maximum, session.unit()));
            QCOMPARE(trackers.minimum()->label(), ircam::app::LiveView::temperatureLabel("Min", f->minimum, session.unit()));
            QCOMPARE(trackers.maximum()->measured(), QPointF(f->maxX, f->maxY));
        }
        trackers.advance(0.0);
        QVERIFY(trackers.maximum()->isVisible());
        QVERIFY(!trackers.centre()->isVisible());
        QCOMPARE(trackers.maximum()->colour(), QColor(255, 0, 0));
        QCOMPARE(trackers.minimum()->colour(), QColor(0, 127, 255));
        QCOMPARE(trackers.centre()->colour(), QColor(255, 255, 255));
        session.close();
    }

    void trackerGlidesBetweenFrames() {
        ircam::app::LiveSession session;
        ircam::app::TrackerModel trackers(&session);
        session.tracking().maximum = true;
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        // The synthetic hot disc circles: wait until the target has moved away from where the crosshair is.
        QTRY_VERIFY_WITH_TIMEOUT(QLineF(trackers.maximum()->position(), trackers.maximum()->target()).length() > 1.0, 3000);
        session.setRunning(false);  // freeze the target
        QTest::qWait(50);
        const QPointF target = trackers.maximum()->target();
        const double d0 = QLineF(trackers.maximum()->position(), target).length();
        trackers.advance(1.0 / 144.0);
        const double d1 = QLineF(trackers.maximum()->position(), target).length();
        trackers.advance(1.0 / 144.0);
        const double d2 = QLineF(trackers.maximum()->position(), target).length();
        QVERIFY2(d1 < d0 && d2 < d1 && d2 > 0.0, qPrintable(QStringLiteral("%1 %2 %3").arg(d0).arg(d1).arg(d2)));
        trackers.advance(0.5);  // a long gap snaps
        QCOMPARE(trackers.maximum()->position(), target);
        session.close();
    }

    void exactTrackingMatchesTheOriginal() {
        ircam::app::LiveSession session;
        ircam::app::TrackerModel trackers(&session);
        trackers.setExactTracking(true);
        session.tracking().maximum = true;
        QVERIFY(openSynthetic(session));
        for (int i = 0; i < 4; i++) {
            const auto before = session.framesProcessed();
            QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() > before, 3000);
            const ircam::LiveFrame* f = session.lastFrame();
            QCOMPARE(trackers.maximum()->position(), QPointF(f->maxX, f->maxY));
            QCOMPARE(trackers.maximum()->measured(), QPointF(f->maxX, f->maxY));
        }
        session.close();
    }

    void quadrantFlipsWithHysteresis() {
        // The label sits towards the image centre by quadrant; near a border it does not flip back and forth.
        using ircam::app::Tracker;
        QCOMPARE(Tracker::quadrantFor({200, 50}, {256, 192}, 0), 1);
        QCOMPARE(Tracker::quadrantFor({50, 50}, {256, 192}, 0), 2);
        QCOMPARE(Tracker::quadrantFor({50, 150}, {256, 192}, 0), 3);
        QCOMPARE(Tracker::quadrantFor({200, 150}, {256, 192}, 0), 4);
        QCOMPARE(Tracker::quadrantFor({130, 50}, {256, 192}, 2), 2);   // 2 px past the middle: stays
        QCOMPARE(Tracker::quadrantFor({133, 50}, {256, 192}, 2), 1);   // 5 px past: flips
    }

    void trackerOverlayStaysOnPixelAtAnySize() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QVERIFY(image);
        app.session().tracking().maximum = true;
        app.trackers().setExactTracking(true);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        app.session().setRunning(false);
        for (QSize size : {QSize(640, 480), QSize(1100, 500)}) {
            app.window()->resize(size);
            QTRY_COMPARE(app.window()->size(), size);
            auto* cross = find<QQuickItem>(app, "tracker.maximum");
            QVERIFY(cross);
            QTRY_VERIFY(cross->isVisible());
            const ircam::LiveFrame* f = app.session().lastFrame();
            const QRect fit = ircam::app::fitImage(image->size().toSize(), {256, 192}, app.session().fixedAspect());
            const QPointF expected(fit.x() + (f->maxX + 0.5) * fit.width() / 256.0, fit.y() + (f->maxY + 0.5) * fit.height() / 192.0);
            const QPointF centre = cross->mapToScene(QPointF(cross->width() / 2, cross->height() / 2));
            QTRY_VERIFY2(QLineF(cross->mapToScene(QPointF(cross->width() / 2, cross->height() / 2)), expected).length() <= 1.0,
                         qPrintable(QStringLiteral("%1,%2 vs %3,%4").arg(centre.x()).arg(centre.y()).arg(expected.x()).arg(expected.y())));
        }
        app.session().close();
    }

    void hotkeys123ToggleTrackers() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        auto* cross = find<QQuickItem>(app, "tracker.maximum");
        QVERIFY(cross);
        QVERIFY(!cross->isVisible());
        app.tools().hotKey(QStringLiteral("1"));
        QTRY_VERIFY(cross->isVisible());
        app.tools().hotKey(QStringLiteral("1"));
        QTRY_VERIFY(!cross->isVisible());
        app.session().close();
    }

    void imageToItemFollowsFixedAspect() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QVERIFY(image);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 1, 5000);
        QTRY_VERIFY(image->imageRect().width() > 0);
        // 640 x 480 is 4:3 like the frame; make it wide: pillarbox, centred.
        app.window()->resize(900, 480);
        QTRY_COMPARE(image->imageRect(), QRectF(130, 0, 640, 480));
        QCOMPARE(image->imageToItem(0, 0), QPointF(130, 0));
        QCOMPARE(image->imageToItem(256, 192), QPointF(770, 480));
        app.session().close();
    }
};

QTEST_MAIN(TestViewfinder)
#include "test_viewfinder.moc"

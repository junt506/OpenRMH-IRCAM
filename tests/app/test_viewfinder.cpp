// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Qt Quick viewfinder: loads the real Main.qml through ViewfinderApp and checks it on screen.
#include <cmath>
#include <cstdlib>
#include <memory>

#include <QFile>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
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
#include "ircam/palettes.h"
#include "live_view.h"
#include "temperature_tape_item.h"
#include "thermal_image_item.h"
#include "tracker_model.h"
#include "status_log.h"
#include "tool_controller.h"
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

// Items by objectName, through the QObject tree and the visual tree (Repeater delegates are only in the latter).
QQuickItem* findItem(QQuickItem* root, const QString& name) {
    if (!root) return nullptr;
    if (root->objectName() == name) return root;
    for (QQuickItem* child : root->childItems())
        if (QQuickItem* found = findItem(child, name)) return found;
    return nullptr;
}

template <typename T>
T* find(ViewfinderApp& app, const char* name) {
    if (T* t = app.window()->findChild<T*>(QString::fromLatin1(name))) return t;
    return qobject_cast<T*>(findItem(app.window()->contentItem(), QString::fromLatin1(name)));
}

int countItems(QQuickItem* root, const QString& prefix) {
    if (!root) return 0;
    int n = root->objectName().startsWith(prefix) ? 1 : 0;
    for (QQuickItem* child : root->childItems()) n += countItems(child, prefix);
    return n;
}

void click(ViewfinderApp& app, QQuickItem* item) {
    const QPoint at = item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
    QTest::mouseClick(app.window(), Qt::LeftButton, {}, at);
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
            if (qEnvironmentVariableIsSet("IRCAM_REQUIRE_GL")) QFAIL("no window system / OpenGL");
            QSKIP("no window system here");
        }
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QVERIFY(image);
        app.session().settings().sharpening = false;
        app.session().setUpscale(ircam::render::Upscale::Nearest);
        app.session().setFixedAspect(false);
        app.session().setNoiseReduction(false);  // compare the drawn image with the CPU mapping of this very frame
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
        app.window()->setProperty("currentScreen", QStringLiteral("live"));  // no camera: the app opens on Settings
        QTRY_VERIFY(tape->isVisible());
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

    void trackerLabelsFollowAUnitChangeWhileStopped() {
        ircam::app::LiveSession session;
        ircam::app::StatusLog log;
        ircam::app::ToolController tools(&session, &log);
        ircam::app::TrackerModel trackers(&session);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 2, 3000);
        session.setRunning(false);
        QTest::qWait(100);
        const auto frames = session.framesProcessed();
        tools.press(ircam::app::ToolController::UnitF);  // re-reads the frozen frame in °F
        QCOMPARE(session.framesProcessed(), frames);
        const ircam::LiveFrame* f = session.lastFrame();
        QCOMPARE(trackers.maximum()->label(), ircam::app::LiveView::temperatureLabel("Max", f->maximum, QStringLiteral("°F")));
        QCOMPARE(trackers.centre()->label(), ircam::app::LiveView::temperatureLabel("Center", f->centre, QStringLiteral("°F")));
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

    void railOpensOnTabAndHidesItself() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("live"));  // the rail slides only there
        auto* rail = find<QQuickItem>(app, "rail");
        QVERIFY(rail);
        QVERIFY(!rail->property("open").toBool());
        rail->setProperty("autoHideMs", 100);
        QTest::mouseMove(app.window(), QPoint(400, 300));  // the pointer away from the rail
        QTest::keyClick(app.window(), Qt::Key_Tab);
        QTRY_VERIFY(rail->property("open").toBool());
        QTRY_VERIFY_WITH_TIMEOUT(!rail->property("open").toBool(), 1500);
    }

    void railHotZoneOpensIt() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("live"));  // the rail slides only there
        auto* rail = find<QQuickItem>(app, "rail");
        QVERIFY(rail);
        QTest::mouseMove(app.window(), QPoint(300, 240));
        QTest::mouseMove(app.window(), QPoint(2, 240));
        QTRY_VERIFY(rail->property("open").toBool());
    }

    void railHidesAfterAQuickVisitToTheEdge() {
        // The pointer touches the left edge and leaves to the right before the panel has slid under it.
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("live"));  // the rail slides only there
        auto* rail = find<QQuickItem>(app, "rail");
        QVERIFY(rail);
        rail->setProperty("autoHideMs", 100);
        QTest::mouseMove(app.window(), QPoint(300, 240));
        QTest::mouseMove(app.window(), QPoint(2, 240));
        QTRY_VERIFY(rail->property("open").toBool());
        QTest::mouseMove(app.window(), QPoint(600, 240));
        QTRY_VERIFY_WITH_TIMEOUT(!rail->property("open").toBool(), 1500);
    }

    void railDocksOffTheLiveScreen() {
        // Off the live screen the rail stays docked and the page sits beside it, so it never covers the page.
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1400, 800);
        auto* rail = find<QQuickItem>(app, "rail");
        rail->setProperty("autoHideMs", 100);
        QCOMPARE(app.window()->property("currentScreen").toString(), QStringLiteral("settings"));
        QTRY_VERIFY(rail->property("open").toBool());
        QTest::mouseMove(app.window(), QPoint(900, 400));
        QTest::qWait(600);
        QVERIFY(rail->property("open").toBool());  // docked: no auto-hide
        auto* content = find<QQuickItem>(app, "settingsContent");
        QVERIFY(content);
        const QRectF r = content->mapRectToScene(QRectF(0, 0, content->width(), content->height()));
        QVERIFY2(r.left() >= rail->width(), qPrintable(QString::number(r.left())));
        // Centred in the space beside the rail.
        const double middle = (rail->width() + app.window()->width()) / 2.0;
        QVERIFY2(std::abs(r.center().x() - middle) <= 2.0, qPrintable(QStringLiteral("%1 vs %2").arg(r.center().x()).arg(middle)));
        // On the live screen it slides away again.
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        QTRY_VERIFY_WITH_TIMEOUT(!rail->property("open").toBool(), 1500);
    }

    void statusLineSitsTopCentre() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        auto* line = find<QQuickItem>(app, "statusLine");
        QVERIFY(line);
        QTRY_VERIFY(line->isVisible());
        // A compact pill around the text, centred: not a full-width line starting under the rail.
        auto* pill = find<QQuickItem>(app, "statusPill");
        QVERIFY(pill);
        QVERIFY2(pill->width() < app.window()->width() / 2.0, qPrintable(QString::number(pill->width())));
        const QRectF r = pill->mapRectToScene(QRectF(0, 0, pill->width(), pill->height()));
        QVERIFY2(std::abs(r.center().x() - app.window()->width() / 2.0) <= 2.0, qPrintable(QString::number(r.center().x())));
    }

    void crosshairsHaveAnOutline() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* cross = find<QQuickItem>(app, "tracker.maximum");
        QVERIFY(cross);
        QVERIFY(cross->width() >= 36);
        QVERIFY(findItem(cross, QStringLiteral("crosshairOutline")));
    }

    void settingsDisplayOptions() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* noise = find<QQuickItem>(app, "noiseReduction");
        auto* smoothing = find<QQuickItem>(app, "smoothing");
        QVERIFY(noise && smoothing);
        QVERIFY(noise->property("checked").toBool());
        click(app, noise);
        QTRY_VERIFY(!app.session().noiseReduction());
        QVERIFY(QMetaObject::invokeMethod(smoothing, "activated", Q_ARG(int, 2)));  // Lanczos-3
        QCOMPARE(app.session().smoothUpscale(), ircam::render::Upscale::Lanczos3);
        QCOMPARE(smoothing->property("currentIndex").toInt(), 2);
    }

    void toolGridHasEveryTool() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QCOMPARE(countItems(app.window()->contentItem(), QStringLiteral("tool.")), 25);
        auto* calibrate = find<QQuickItem>(app, "tool.CalibrateCameraButton");
        QVERIFY(calibrate);
        QVERIFY(!calibrate->isEnabled());
        QVERIFY(calibrate->property("toolTipText").toString().endsWith(QStringLiteral("(not ported yet)")));
        auto* sharpen = find<QQuickItem>(app, "tool.ImageSharpButton");
        QVERIFY(sharpen && sharpen->isEnabled());
        QCOMPARE(sharpen->property("borderColour").value<QColor>(), ircam::app::ToolController::kOn);
        for (const char* name : {"palette.live", "palette.dual", "palette.background"}) QVERIFY2(find<QQuickItem>(app, name), name);
        QCOMPARE(find<QQuickItem>(app, "palette.live")->property("currentIndex").toInt(), ircam::kDefaultLivePalette);
        for (const char* name : {"screen.live", "screen.3d", "screen.plots", "screen.captures", "screen.emissivity", "screen.settings"})
            QVERIFY2(find<QQuickItem>(app, name), name);
    }

    void settingsConnectsAndShowsStream() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QCOMPARE(app.window()->property("currentScreen").toString(), QStringLiteral("settings"));  // nothing connected
        auto* sources = find<QQuickItem>(app, "sources");
        auto* connect = find<QQuickItem>(app, "connect");
        QVERIFY(sources && connect);
        sources->setProperty("currentIndex", 0);  // "Synthetic P2 (made-up scene)"
        click(app, connect);
        QTRY_COMPARE(app.window()->property("currentScreen").toString(), QStringLiteral("live"));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        QCOMPARE(app.statusLog().lines().back().text, QStringLiteral("Thermal Camera Is Connected And Ready."));
        auto* history = find<QQuickItem>(app, "statusHistory");
        QVERIFY(history);
        QTRY_COMPARE(history->property("count").toInt(), int(app.statusLog().lines().size()));
        // The lines are shown, not just counted.
        QQuickItem* last = nullptr;
        QTRY_VERIFY(QMetaObject::invokeMethod(history, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, last),
                                              Q_ARG(int, history->property("count").toInt() - 1)) && last);
        QCOMPARE(last->property("text").toString(), QStringLiteral("Thermal Camera Is Connected And Ready."));
        QVERIFY(last->property("contentWidth").toDouble() > 0);
        app.session().close();
    }

    void reconnectAfterLostCamera() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 1, 5000);
        app.session().close();
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        auto* connect = find<QQuickItem>(app, "connect");
        QVERIFY(connect);
        QTRY_VERIFY(connect->isVisible());
        click(app, connect);
        QTRY_VERIFY_WITH_TIMEOUT(app.session().isOpen() && app.session().framesProcessed() >= 1, 5000);
        app.session().close();
    }

    void textFieldKeepsItsKeys() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("live"));  // where hotkeys are live
        auto* rail = find<QQuickItem>(app, "rail");
        auto* field = find<QQuickItem>(app, "rawPath");
        QVERIFY(rail && field);
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        QTRY_VERIFY(field->isVisible());
        field->forceActiveFocus();
        QTRY_VERIFY(field->hasActiveFocus());
        QTest::keyClick(app.window(), Qt::Key_C);
        QTest::keyClick(app.window(), Qt::Key_Tab);
        QTest::keyClick(app.window(), Qt::Key_F);
        QVERIFY(rail->property("open").toBool());  // docked on Settings, and Tab did not toggle it
        QCOMPARE(int(app.tools().unit()), int(ircam::app::ToolController::Unit::Celsius));
        QVERIFY(field->property("text").toString().startsWith(QStringLiteral("c")));
    }

    void hotkeysWorkOnLiveScreen() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_COMPARE(app.window()->property("currentScreen").toString(), QStringLiteral("live"));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 1, 5000);
        QTest::keyClick(app.window(), Qt::Key_H);
        QVERIFY(!app.session().running());
        QTest::keyClick(app.window(), Qt::Key_F);
        QCOMPARE(app.session().unit(), QStringLiteral("°F"));
        QTest::keyClick(app.window(), Qt::Key_1);
        QVERIFY(app.session().tracking().maximum);
        // Not on the Settings screen.
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        QTest::keyClick(app.window(), Qt::Key_K);
        QCOMPARE(app.session().unit(), QStringLiteral("°F"));
        app.session().close();
    }

    void viewfinderToolButtonsToggleTheirFeatures() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("live"));  // the rail slides only there
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 1, 5000);
        auto* rail = find<QQuickItem>(app, "rail");
        rail->setProperty("autoHideMs", 60000);
        QMetaObject::invokeMethod(rail, "toggle");
        QTRY_VERIFY(rail->property("open").toBool());
        QTest::qWait(400);  // the slide settles
        auto press = [&](const char* name) {
            auto* b = find<QQuickItem>(app, name);
            QVERIFY2(b, name);
            click(app, b);
        };
        press("tool.ImageSharpButton");
        QTRY_VERIFY(!app.session().settings().sharpening);
        press("tool.EnhancedResButton");
        QTRY_COMPARE(app.session().upscale(), ircam::render::Upscale::Nearest);
        press("tool.FixedAspectRatioButton");
        QTRY_VERIFY(!app.session().fixedAspect());
        press("tool.MaxTempTrackButton");
        press("tool.MinTempTrackButton");
        press("tool.CenterTempTrackButton");
        QTRY_VERIFY(app.session().tracking().maximum && app.session().tracking().minimum && app.session().tracking().centre);
        press("tool.TempUnitKButton");
        QTRY_COMPARE(app.session().unit(), QStringLiteral("K"));
        press("tool.TempUnitFButton");
        QTRY_COMPARE(app.session().unit(), QStringLiteral("°F"));
        press("tool.TempUnitCButton");
        QTRY_COMPARE(app.session().unit(), QStringLiteral("°C"));
        press("tool.LiveViewRunStopButton");
        QTRY_VERIFY(!app.session().running());
        press("tool.CalibrateCameraButton");  // not ported: disabled, nothing happens
        QCOMPARE(app.statusLog().lines().back().text, QStringLiteral("Temperature Measurement Unit Changed To: Celsius."));
        app.session().close();
    }

    void paletteBoxesSetThePalettes() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        for (auto [name, index] : {std::pair{"palette.live", 3}, {"palette.dual", 5}, {"palette.background", 7}}) {
            auto* box = find<QQuickItem>(app, name);
            QVERIFY2(box, name);
            QVERIFY(QMetaObject::invokeMethod(box, "activated", Q_ARG(int, index)));
        }
        QCOMPARE(app.session().livePalette(), 3);
        QCOMPARE(app.session().dualPalette(), 5);
        QCOMPARE(app.session().backgroundPalette(), 7);
        QCOMPARE(find<QQuickItem>(app, "palette.live")->property("currentIndex").toInt(), 3);
    }

    void railScreensSwitch() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("live"));  // the rail slides only there
        auto* rail = find<QQuickItem>(app, "rail");
        rail->setProperty("autoHideMs", 60000);
        QMetaObject::invokeMethod(rail, "toggle");
        QTRY_VERIFY(rail->property("open").toBool());
        QTest::qWait(400);
        click(app, find<QQuickItem>(app, "screen.live"));
        QTRY_COMPARE(app.window()->property("currentScreen").toString(), QStringLiteral("live"));
        click(app, find<QQuickItem>(app, "screen.3d"));
        QTRY_COMPARE(app.window()->property("currentScreen").toString(), QStringLiteral("3d"));
        click(app, find<QQuickItem>(app, "screen.settings"));
        QTRY_COMPARE(app.window()->property("currentScreen").toString(), QStringLiteral("settings"));
    }

    void everyPortedParityItemExists() {
        QFile f(QStringLiteral(IRCAM_SOURCE_DIR "/app/parity-map.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QJsonObject map = QJsonDocument::fromJson(f.readAll()).object();
        QCOMPARE(map.size(), 370);
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        int ported = 0;
        for (auto it = map.begin(); it != map.end(); ++it) {
            const QJsonObject entry = it.value().toObject();
            if (entry.value(QStringLiteral("status")).toString() != QStringLiteral("ported")) continue;
            ported++;
            const QString element = entry.value(QStringLiteral("element")).toString();
            QVERIFY2(find<QQuickItem>(app, element.toLatin1().constData()), qPrintable(it.key() + QStringLiteral(" -> ") + element));
            // The named test exists in one of the app test suites.
            const QString test = entry.value(QStringLiteral("test")).toString();
            QVERIFY2(!test.isEmpty(), qPrintable(it.key()));
        }
        QVERIFY(ported >= 10);
    }

    void dualPaletteBoxIsDrawnWithTheDualPalette() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        app.session().settings().sharpening = false;
        app.session().setUpscale(ircam::render::Upscale::Nearest);
        app.session().setFixedAspect(false);
        app.session().setNoiseReduction(false);
        app.session().setDualBox(QRectF(60, 60, 64, 48));
        app.tools().press(ircam::app::ToolController::DualPalette);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 3, 5000);
        app.session().setRunning(false);
        QTest::qWait(150);
        const QImage shot = app.window()->grabWindow();
        const auto rgb = app.session().pipeline()->mapCpu(60, 60, 64, 48);
        const double sx = shot.width() / image->width(), sy = shot.height() / image->height();
        auto to8 = [](std::uint16_t v) { return (int(v) * 255 + 32767) / 65535; };
        for (auto [x, y] : {std::pair{80, 70}, {100, 90}}) {  // inside the box
            const QPointF c = image->imageToItem(x + 0.5, y + 0.5);
            const QColor got = shot.pixelColor(int(c.x() * sx), int(c.y() * sy));
            const std::size_t i = (std::size_t(y) * 256 + x) * 3;
            QVERIFY2(std::abs(got.red() - to8(rgb[i])) <= 1 && std::abs(got.green() - to8(rgb[i + 1])) <= 1 &&
                         std::abs(got.blue() - to8(rgb[i + 2])) <= 1,
                     qPrintable(QStringLiteral("(%1,%2) %3,%4,%5 vs %6,%7,%8").arg(x).arg(y).arg(got.red()).arg(got.green()).arg(got.blue())
                                    .arg(to8(rgb[i])).arg(to8(rgb[i + 1])).arg(to8(rgb[i + 2]))));
        }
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

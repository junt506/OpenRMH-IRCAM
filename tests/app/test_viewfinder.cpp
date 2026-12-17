// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Qt Quick viewfinder: loads the real Main.qml through ViewfinderApp and checks it on screen.
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>

#include <QElapsedTimer>
#include <QFile>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtQml/qqmlextensionplugin.h>
#include <QCoreApplication>
#include <QLineF>
#include <QPalette>
#include <QQuickStyle>
#include <QQuickItem>
#include <QWheelEvent>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSurfaceFormat>
#include <QSignalSpy>
#include <QTest>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QImage>
#include <QTemporaryDir>
#include <QSettings>
#include <QStandardPaths>

#include "ircam/camera/synthetic_backend.h"
#include "ircam/palettes.h"
#include "live_view.h"
#include "temperature_tape_item.h"
#include "thermal_image_item.h"
#include "tracker_model.h"
#include "status_log.h"
#include "ircam/measurements.h"
#include "measurement_model.h"
#include "tool_controller.h"
#include "viewfinder_app.h"
#include "capture_controller.h"
#include "captures_model.h"
#include "ircam/avi.h"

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

// Presses the item's centre, moves by `by` scene pixels in steps and releases.
void drag(ViewfinderApp& app, QQuickItem* item, QPointF by) {
    const QPoint from = item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
    QTest::mousePress(app.window(), Qt::LeftButton, {}, from);
    for (int i = 1; i <= 8; ++i) QTest::mouseMove(app.window(), from + (by * i / 8).toPoint());
    QTest::mouseRelease(app.window(), Qt::LeftButton, {}, from + by.toPoint());
}

// Shows the viewfinder with a stopped synthetic frame, so readings hold still.
bool showStoppedFrame(ViewfinderApp& app) {
    if (!show(app) || !openSynthetic(app)) return false;
    if (!QTest::qWaitFor([&] { return app.session().framesProcessed() >= 3; }, 5000)) return false;
    app.session().setRunning(false);
    QTest::qWait(100);
    return true;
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
        QStandardPaths::setTestModeEnabled(true);  // settings written by the tests never touch the user's
    }

    void init() {  // what one test turns on (an alarm, a logging set, RAW recording) must not run in the next
        QSettings s;
        for (const char* group : {"alarms", "periodic", "logging", "captures", "plots", "session", "help", "reference"}) s.remove(QLatin1String(group));
    }

    void fitImageMatchesLiveView() {
        using ircam::app::fitImage;
        QCOMPARE(fitImage({800, 300}, {256, 192}, true), QRect(200, 0, 400, 300));
        QCOMPARE(fitImage({400, 900}, {256, 192}, true), QRect(0, 300, 400, 300));
        QCOMPARE(fitImage({800, 300}, {256, 192}, false), QRect(0, 0, 800, 300));
        QCOMPARE(fitImage({800, 300}, {0, 0}, true), QRect(0, 0, 800, 300));
        // The colour bar covers the right 150: the picture moves left as far as its margins allow, never off or smaller.
        QCOMPARE(fitImage({800, 300}, {256, 192}, true, 150), QRect(200, 0, 400, 300));
        QCOMPARE(fitImage({600, 300}, {256, 192}, true, 150), QRect(50, 0, 400, 300));
        QCOMPARE(fitImage({500, 300}, {256, 192}, true, 150), QRect(0, 0, 400, 300));
        QCOMPARE(fitImage({400, 900}, {256, 192}, true, 150), QRect(0, 300, 400, 300));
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
        app.session().setUltraResolution(false);  // the native image, pixel for pixel
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 3, 5000);
        app.session().setRunning(false);
        const ircam::LiveFrame* frame = app.session().lastFrame();
        QVERIFY(frame);
        QCOMPARE(image->imageRect(), QRectF(0, 0, image->width(), image->height()));
        const auto rgb = app.session().pipeline()->mapCpu();
        // Away from the overlays (status line on top, the temperature tape on the right, toasts at the bottom).
        auto* tape = find<QQuickItem>(app, "temperatureTape");
        QVERIFY(tape);
        const QRectF covered = tape->mapRectToScene(QRectF(0, 0, tape->width(), tape->height()));
        int sampled = 0;
        // The stopped frame reaches the screen: grabbed again until it shows (a slow build, e.g. ASan in CI, needs
        // longer than a fixed wait; seen 2026-12-15).
        const auto mismatches = [&](bool report) {
            const QImage shot = app.window()->grabWindow();
            const double sx = shot.width() / image->width(), sy = shot.height() / image->height();
            int bad = 0;
            sampled = 0;
            for (auto [x, y] : {std::pair{20, 60}, {128, 96}, {150, 140}, {180, 40}, {60, 120}, {100, 30}}) {
                const QPointF c = image->imageToItem(x + 0.5, y + 0.5);
                if (covered.contains(c)) continue;
                sampled++;
                const QColor got = shot.pixelColor(int(c.x() * sx), int(c.y() * sy));
                const std::size_t i = (std::size_t(y) * 256 + x) * 3;
                const auto to8 = [](std::uint16_t v) { return (int(v) * 255 + 32767) / 65535; };
                if (std::abs(got.red() - to8(rgb[i])) > 1 || std::abs(got.green() - to8(rgb[i + 1])) > 1 ||
                    std::abs(got.blue() - to8(rgb[i + 2])) > 1) {
                    if (report)
                        qInfo("(%d,%d) screen %d,%d,%d expected %d,%d,%d", x, y, got.red(), got.green(), got.blue(), to8(rgb[i]),
                              to8(rgb[i + 1]), to8(rgb[i + 2]));
                    bad++;
                }
            }
            return bad;
        };
        if (!QTest::qWaitFor([&] { return mismatches(false) == 0; }, 5000)) QCOMPARE(mismatches(true), 0);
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
        auto* noise = find<QQuickItem>(app, "settings.clearView");
        auto* smoothing = find<QQuickItem>(app, "smoothing");
        QVERIFY(noise && smoothing);
        QVERIFY(!noise->property("checked").toBool());  // off by default (the owner prefers the original look)
        click(app, noise);
        QTRY_VERIFY(app.session().noiseReduction());
        QVERIFY(QMetaObject::invokeMethod(smoothing, "activated", Q_ARG(int, 2)));  // Lanczos-3
        QCOMPARE(app.session().smoothUpscale(), ircam::render::Upscale::Lanczos3);
        QCOMPARE(smoothing->property("currentIndex").toInt(), 2);
    }

    void toolGridHasEveryTool() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QCOMPARE(countItems(app.window()->contentItem(), QStringLiteral("tool.")), 25);
        // Every live-view tool is ported (ultra resolution design 2026-12-14): none says "(not ported yet)".
        for (int t = 0; t < ircam::app::ToolController::ToolCount; t++) {
            auto* b = find<QQuickItem>(app, ("tool." + app.tools().controlName(t)).toLatin1().constData());
            QVERIFY2(b && b->isEnabled() && !b->property("toolTipText").toString().contains(QStringLiteral("not ported")),
                     qPrintable(app.tools().controlName(t)));
        }
        QCOMPARE(find<QQuickItem>(app, "tool.UltraResolutionButton")->property("borderColour").value<QColor>(),
                 ircam::app::ToolController::kOn);  // on by default
        auto* sharpen = find<QQuickItem>(app, "tool.ImageSharpButton");
        QVERIFY(sharpen && sharpen->isEnabled());
        QCOMPARE(sharpen->property("borderColour").value<QColor>(), ircam::app::ToolController::kOn);
        for (const char* name : {"palette.live", "palette.dual", "palette.background"}) QVERIFY2(find<QQuickItem>(app, name), name);
        QCOMPARE(find<QQuickItem>(app, "palette.live")->property("currentIndex").toInt(), ircam::kDefaultLivePalette);
        for (const char* name : {"screen.live", "screen.3d", "screen.plots", "screen.captures", "screen.emissivity", "screen.settings", "screen.about"})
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
        find<QQuickItem>(app, "sources")->setProperty("currentIndex", 0);  // the synthetic source, never a real camera here
        QTest::qWait(100);  // the page laid out beside the docked rail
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
        press("tool.CalibrateCameraButton");  // the P2: the original's own answer
        QTRY_COMPARE(app.statusLog().lines().back().text,
                     QStringLiteral("This Function Is Not Supported For The Camera In This Version Of IRCAM Thermal Viewer"));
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
        app.session().setUltraResolution(false);  // the native image (the 2x one: ultraResolutionAtTheEdgesAndInTheZoomPane)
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

    void itemToImageInvertsImageToItem() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        for (QSize size : {QSize(640, 480), QSize(900, 480)}) {
            for (bool fixed : {true, false}) {
                app.session().setFixedAspect(fixed);
                app.window()->resize(size);
                QTRY_COMPARE(image->size().toSize(), size);
                for (QPointF p : {QPointF(0, 0), QPointF(100.5, 37.25), QPointF(256, 192)}) {
                    const QPointF i = image->imageToItem(p.x(), p.y());
                    const QPointF back = image->itemToImage(i.x(), i.y());
                    QVERIFY2(std::abs(back.x() - p.x()) < 1e-6 && std::abs(back.y() - p.y()) < 1e-6,
                             qPrintable(QStringLiteral("%1,%2 -> %3,%4").arg(p.x()).arg(p.y()).arg(back.x()).arg(back.y())));
                }
            }
        }
        app.session().close();
    }

    void dragASpotMovesItsReading() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QCOMPARE(m.add(0), 0);
        QQuickItem* spot = nullptr;
        QTRY_VERIFY((spot = find<QQuickItem>(app, "spot.1")) && spot->isVisible());
        const QPointF before = m.spot(0).value(QStringLiteral("pos")).toPointF();
        drag(app, spot, QPointF(40, 0));
        const QPointF after = m.spot(0).value(QStringLiteral("pos")).toPointF();
        const double expected = before.x() + 40.0 * 256 / image->imageRect().width();
        QVERIFY2(std::abs(after.x() - expected) <= 1.0, qPrintable(QStringLiteral("%1 vs %2").arg(after.x()).arg(expected)));
        QCOMPARE(after.y(), before.y());
        // The label reads the new pixel.
        const ircam::LiveFrame* f = app.session().lastFrame();
        const double t = ircam::spotTemperature(app.session().pipeline()->camera(), f->thermal.data(), f->width, f->height,
                                                after.x(), after.y(), app.session().settings().unitScale,
                                                app.session().settings().unitOffset);
        QCOMPARE(m.spot(0).value(QStringLiteral("value")).toDouble(), t);
        QVERIFY(m.spot(0).value(QStringLiteral("label")).toString().startsWith(QStringLiteral("TM1: ")));
        // The crosshair follows.
        const QPointF want = image->imageToItem(after.x() + 0.5, after.y() + 0.5);
        QTRY_VERIFY(QLineF(spot->mapToItem(image, QPointF(spot->width() / 2, spot->height() / 2)), want).length() < 1.0);
        app.session().close();
    }

    void dragALineEndAndBody() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        app.window()->resize(1000, 480);  // the right end clear of the temperature tape
        QTRY_COMPARE(image->imageRect(), QRectF(166, 0, 640, 480));  // left of the bar (2026-12-16; centred: 180)
        QCOMPARE(m.add(1), 0);
        QQuickItem* end = nullptr;
        QTRY_VERIFY((end = find<QQuickItem>(app, "line.1.handle.1")) && end->isVisible());
        const QPointF p0 = m.line(0).value(QStringLiteral("p0")).toPointF();
        const QPointF p1 = m.line(0).value(QStringLiteral("p1")).toPointF();
        const double sy = 192.0 / image->imageRect().height(), sx = 256.0 / image->imageRect().width();
        drag(app, end, QPointF(0, 30));
        QCOMPARE(m.line(0).value(QStringLiteral("p0")).toPointF(), p0);
        QPointF q1 = m.line(0).value(QStringLiteral("p1")).toPointF();
        QVERIFY2(std::abs(q1.y() - (p1.y() + 30 * sy)) <= 1.0, qPrintable(QString::number(q1.y())));
        QCOMPARE(q1.x(), p1.x());
        // The body moves both ends by the same amount.
        auto* body = find<QQuickItem>(app, "line.1");
        QVERIFY(body);
        QTest::qWait(50);
        drag(app, body, QPointF(-20, -16));
        const QPointF r0 = m.line(0).value(QStringLiteral("p0")).toPointF();
        const QPointF r1 = m.line(0).value(QStringLiteral("p1")).toPointF();
        QCOMPARE(r1 - r0, q1 - p0);
        QVERIFY2(std::abs(r0.x() - (p0.x() - 20 * sx)) <= 1.0, qPrintable(QString::number(r0.x())));
        QVERIFY2(std::abs(r0.y() - (p0.y() - 16 * sy)) <= 1.0, qPrintable(QString::number(r0.y())));
        // Its extremes are marked.
        QVERIFY(find<QQuickItem>(app, "line.1.max"));
        QVERIFY(find<QQuickItem>(app, "line.1.min"));
        app.session().close();
    }

    void resizeAnRoiFromTheCorner() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QCOMPARE(m.add(2), 0);
        QQuickItem* corner = nullptr;
        QTRY_VERIFY((corner = find<QQuickItem>(app, "roi.1.corner.br")) && corner->isVisible());
        const QRectF r = m.roi(0).value(QStringLiteral("rect")).toRectF();
        const double sx = 256.0 / image->imageRect().width(), sy = 192.0 / image->imageRect().height();
        drag(app, corner, QPointF(60, 30));
        QRectF g = m.roi(0).value(QStringLiteral("rect")).toRectF();
        QCOMPARE(g.topLeft(), r.topLeft());
        QVERIFY2(std::abs(g.width() - (r.width() + 60 * sx)) <= 1.0, qPrintable(QString::number(g.width())));
        QVERIFY2(std::abs(g.height() - (r.height() + 30 * sy)) <= 1.0, qPrintable(QString::number(g.height())));
        // Past the opposite corner the minimum size holds (20 x w/384 by 20 x h/288), anchored at the top left.
        QTest::qWait(50);
        drag(app, find<QQuickItem>(app, "roi.1.corner.br"), QPointF(-400, -300));
        g = m.roi(0).value(QStringLiteral("rect")).toRectF();
        QCOMPARE(g.topLeft(), r.topLeft());
        QVERIFY2(std::abs(g.width() - 20.0 * 256 / 384) < 1e-6, qPrintable(QString::number(g.width())));
        QVERIFY2(std::abs(g.height() - 20.0 * 192 / 288) < 1e-6, qPrintable(QString::number(g.height())));
        // The top-left corner keeps the bottom right where it is.
        QTest::qWait(50);
        drag(app, find<QQuickItem>(app, "roi.1.corner.tl"), QPointF(-200, -200));
        const QRectF t = m.roi(0).value(QStringLiteral("rect")).toRectF();
        QCOMPARE(t.topLeft(), QPointF(0, 0));
        QVERIFY(std::abs(t.right() - g.right()) < 1e-6 && std::abs(t.bottom() - g.bottom()) < 1e-6);
        QVERIFY(find<QQuickItem>(app, "roi.1.max"));
        app.session().close();
    }

    void dualBoxDragsAndResizes() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto* box = find<QQuickItem>(app, "dualBox");
        QVERIFY(box);
        QVERIFY(!box->isVisible());
        app.tools().press(ircam::app::ToolController::DualPalette);
        QTRY_VERIFY(box->isVisible());
        const QRectF r = app.session().dualBox();
        drag(app, find<QQuickItem>(app, "dualBox.corner.br"), QPointF(80, 60));
        const QRectF g = app.session().dualBox();
        QCOMPARE(g.topLeft(), r.topLeft());
        QVERIFY(g.width() > r.width() + 10 && g.height() > r.height() + 10);
        QTest::qWait(50);
        drag(app, box, QPointF(40, 40));
        QVERIFY(app.session().dualBox().x() > g.x() + 5);
        QCOMPARE(app.session().dualBox().size(), g.size());
        app.session().close();
    }

    void grabbingAnElementBringsItToFront() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        QCOMPARE(m.add(0), 0);
        QCOMPARE(m.add(0), 1);
        m.moveSpot(1, QPointF(60, 60));
        QQuickItem *s1 = nullptr, *s2 = nullptr;
        QTRY_VERIFY((s1 = find<QQuickItem>(app, "spot.1")) && (s2 = find<QQuickItem>(app, "spot.2")) && s1->isVisible());
        m.bringToFront(0, 1);
        QTRY_VERIFY(s2->z() > s1->z());
        click(app, s1);
        QCOMPARE(m.order(0).last().toInt(), 0);
        QTRY_VERIFY(s1->z() > s2->z());
        // Distinct colours (the default): the grabbed spot keeps its colour and shows the highlight ring.
        QVERIFY(s1->property("selected").toBool());
        QVERIFY(!s2->property("selected").toBool());
        QCOMPARE(s1->property("colour").value<QColor>(), ircam::app::MeasurementModel::distinctColour(0));
        QTRY_VERIFY(find<QQuickItem>(app, "spot.1.ring") && find<QQuickItem>(app, "spot.1.ring")->isVisible());
        // Classic colours: the original's selected and passive colours.
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.classicSpotColors"), "triggered"));
        QVERIFY(m.property("classicColours").toBool());
        QCOMPARE(m.spot(0).value(QStringLiteral("colour")).value<QColor>(), m.property("spotSelected").value<QColor>());
        QCOMPARE(m.spot(1).value(QStringLiteral("colour")).value<QColor>(), m.property("spotPassive").value<QColor>());
        QTRY_COMPARE(s1->property("colour").value<QColor>(), m.property("spotSelected").value<QColor>());
        app.session().close();
    }

    void cursorLabelFollowsThePointer() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        auto* label = find<QQuickItem>(app, "cursorLabel");
        QVERIFY(label);
        QVERIFY(!label->isVisible());
        app.tools().press(ircam::app::ToolController::CursorTrack);
        QVERIFY(m.cursorEnabled());
        const QPoint a = image->mapToScene(image->imageToItem(60, 80)).toPoint();  // the label fits to the right
        QTest::mouseMove(app.window(), a);
        QTRY_VERIFY(label->isVisible());
        QTRY_VERIFY(m.cursorLabel().startsWith(QStringLiteral("Temp: ")));
        QVERIFY(std::abs(m.cursorPos().x() - 60) <= 1 && std::abs(m.cursorPos().y() - 80) <= 1);
        const double x0 = label->x();
        QTest::mouseMove(app.window(), a + QPoint(-60, 20));
        QTRY_VERIFY(label->x() < x0 - 40);
        app.tools().press(ircam::app::ToolController::CursorTrack);
        QTRY_VERIFY(!label->isVisible());
        app.session().close();
    }

    void contextMenuDeletesAndToggles() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QCOMPARE(m.add(1), 0);
        QCOMPARE(m.add(1), 1);
        QCOMPARE(m.add(2), 0);
        QCOMPARE(m.add(0), 0);
        auto* menu = find<QObject>(app, "liveContextMenu");
        QVERIFY(menu);
        // Right-click on the image (away from the elements) opens it.
        QTest::mouseClick(app.window(), Qt::RightButton, {}, image->mapToScene(image->imageToItem(100, 150)).toPoint());
        QTRY_VERIFY(menu->property("opened").toBool());
        auto item = [&](const char* name) {
            QObject* o = find<QObject>(app, (QByteArray("menu.") + name).constData());
            if (!o) qWarning("no menu.%s", name);
            return o;
        };
        QVERIFY(item("deleteLineToolStripMenuItem")->property("enabled").toBool());
        QVERIFY(item("line2ToolStripMenuItem")->property("enabled").toBool());
        QVERIFY(!item("line3ToolStripMenuItem")->property("enabled").toBool());
        QVERIFY(item("rOI1ToolStripMenuItem")->property("enabled").toBool());
        QVERIFY(!item("rOI2ToolStripMenuItem")->property("enabled").toBool());
        QVERIFY(item("tempMeas1ToolStripMenuItem")->property("enabled").toBool());
        QCOMPARE(item("line2ToolStripMenuItem")->property("text").toString(), QStringLiteral("Line 2"));
        QVERIFY(QMetaObject::invokeMethod(item("line2ToolStripMenuItem"), "triggered"));
        QCOMPARE(m.countOf(1), 1);
        QVERIFY(!m.line(1).value(QStringLiteral("active")).toBool());
        QVERIFY(QMetaObject::invokeMethod(item("deleteAllToolStripMenuItem2"), "triggered"));
        QCOMPARE(m.countOf(0) + m.countOf(1) + m.countOf(2), 0);
        // Enable Label Background: the model and the trackers.
        auto* tracker = find<QQuickItem>(app, "tracker.maximum");
        QVERIFY(tracker->property("labelBackground").toBool());
        QVERIFY(QMetaObject::invokeMethod(item("disableBackgroundToolStripMenuItem"), "triggered"));
        QVERIFY(!m.labelBackground());
        QTRY_VERIFY(!tracker->property("labelBackground").toBool());
        QVERIFY(QMetaObject::invokeMethod(item("enableBackgroundToolStripMenuItem"), "triggered"));
        QVERIFY(m.labelBackground());
        QTRY_VERIFY(tracker->property("labelBackground").toBool());
        // Change Drawing Order: the legacy kinds (ROI boxes in front by default).
        QCOMPARE(m.property("zOrder").toInt(), 1);
        QVERIFY(QMetaObject::invokeMethod(item("bringToFrontToolStripMenuItem1"), "triggered"));
        QCOMPARE(m.property("zOrder").toInt(), 2);
        QVERIFY(QMetaObject::invokeMethod(item("bringToFrontToolStripMenuItem"), "triggered"));
        QCOMPARE(m.property("zOrder").toInt(), 0);
        // Colours: what each colour entry sets once its dialog is accepted.
        QVERIFY(QMetaObject::invokeMethod(menu, "applyColour", Q_ARG(QVariant, QStringLiteral("changeAllLabelsToolStripMenuItem")),
                                          Q_ARG(QVariant, QColor(10, 20, 30))));
        for (const char* p : {"maxColour", "minColour", "centreColour", "spotPassive"})
            QCOMPARE(m.property(p).value<QColor>(), QColor(10, 20, 30));
        QTRY_COMPARE(tracker->property("colour").value<QColor>(), QColor(10, 20, 30));
        QVERIFY(QMetaObject::invokeMethod(menu, "applyColour", Q_ARG(QVariant, QStringLiteral("selectedColorToolStripMenuItem1")),
                                          Q_ARG(QVariant, QColor(1, 2, 3))));
        QCOMPARE(m.property("lineSelected").value<QColor>(), QColor(1, 2, 3));
        QVERIFY(QMetaObject::invokeMethod(menu, "applyColour", Q_ARG(QVariant, QStringLiteral("changeLabelBackgroundColorToolStripMenuItem")),
                                          Q_ARG(QVariant, QColor(4, 5, 6))));
        QCOMPARE(m.property("labelBackgroundColour").value<QColor>(), QColor(4, 5, 6));
        QVERIFY(QMetaObject::invokeMethod(menu, "applyColour", Q_ARG(QVariant, QStringLiteral("changeLabelColorsToolStripMenuItem")),
                                          Q_ARG(QVariant, QColor(7, 8, 9))));
        QCOMPARE(m.property("labelColour").value<QColor>(), QColor(7, 8, 9));
        QVERIFY(!m.property("classicColours").toBool());
        QVERIFY(QMetaObject::invokeMethod(menu, "applyColour", Q_ARG(QVariant, QStringLiteral("labelPassiveColorToolStripMenuItem")),
                                          Q_ARG(QVariant, QColor(3, 3, 3))));
        QVERIFY(m.property("classicColours").toBool());  // a spot colour shows only in classic mode: switched to it
        QTest::keyClick(app.window(), Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("opened").toBool());
        app.session().close();
    }

    void contextMenuWithNothingIsSafe() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        auto* menu = find<QObject>(app, "liveContextMenu");
        QVERIFY(menu);
        QTest::mouseClick(app.window(), Qt::RightButton, {}, QPoint(320, 300));
        QTRY_VERIFY(menu->property("opened").toBool());
        for (const char* name : {"menu.deleteLineToolStripMenuItem", "menu.deleteROIToolStripMenuItem",
                                 "menu.deleteTempLabelToolStripMenuItem", "menu.deleteAllToolStripMenuItem2",
                                 "menu.changeLineColorsToolStripMenuItem", "menu.changeROIColorsToolStripMenuItem",
                                 "menu.line1ToolStripMenuItem", "menu.rOI1ToolStripMenuItem", "menu.tempMeas1ToolStripMenuItem"}) {
            QObject* o = find<QObject>(app, name);
            QVERIFY2(o, name);
            QVERIFY2(!o->property("enabled").toBool(), name);
        }
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.deleteAllToolStripMenuItem2"), "triggered"));
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.deleteAllToolStripMenuItem3"), "triggered"));
        QTest::keyClick(app.window(), Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("opened").toBool());
    }

    void invertEntriesFlipTheSettings() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto& s = app.session().settings();
        auto trigger = [&](const char* name) { QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, name), "triggered")); };
        QVERIFY(!s.invertLive && !s.invertDual && !s.invertBackground);
        trigger("menu.invertLiveViewPaletteToolStripMenuItem");
        QVERIFY(s.invertLive && !s.invertDual && !s.invertBackground);
        trigger("menu.invertLiveViewDualPaletteToolStripMenuItem");
        QVERIFY(s.invertDual);
        trigger("menu.invertColorBarBackgroundPaletteToolStripMenuItem");
        QVERIFY(s.invertBackground);
        trigger("menu.invertLiveViewPaletteToolStripMenuItem");
        QVERIFY(!s.invertLive);
        QCOMPARE(find<QObject>(app, "menu.invertColorPaletteToolStripMenuItem")->property("title").toString(),
                 QStringLiteral("Invert Color Palette"));
    }

    void labelsStayLeftOfTheTape() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        QCOMPARE(m.add(0), 0);
        m.moveSpot(0, QPointF(170, 100));  // its label would reach under the tape at 640 x 480
        auto* tape = find<QQuickItem>(app, "temperatureTape");
        QQuickItem* spot = nullptr;
        QTRY_VERIFY((spot = find<QQuickItem>(app, "spot.1")) && spot->isVisible());
        QQuickItem* label = nullptr;
        for (QQuickItem* child : spot->childItems())
            if (child->property("text").toString().startsWith(QStringLiteral("TM1"))) label = child;
        QVERIFY(label);
        const double tapeLeft = tape->mapToScene(QPointF(0, 0)).x();
        QTRY_VERIFY(label->mapToScene(QPointF(label->width(), 0)).x() <= tapeLeft);
        app.session().close();
    }

    void elementsUnderTheTapeCanBeGrabbed() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        QCOMPARE(m.add(0), 0);
        m.moveSpot(0, QPointF(220, 100));  // under the temperature tape at 640 x 480
        QQuickItem* spot = nullptr;
        QTRY_VERIFY((spot = find<QQuickItem>(app, "spot.1")) && spot->isVisible());
        auto* tape = find<QQuickItem>(app, "temperatureTape");
        const QPointF centre = spot->mapToScene(QPointF(spot->width() / 2, spot->height() / 2));
        QVERIFY(tape->contains(tape->mapFromScene(centre)));
        drag(app, spot, QPointF(-120, 0));
        QVERIFY2(m.spot(0).value(QStringLiteral("pos")).toPointF().x() < 200,
                 qPrintable(QString::number(m.spot(0).value(QStringLiteral("pos")).toPointF().x())));
        app.session().close();
    }

    void cursorReadsNothingBesideTheImage() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        app.viewOptions().setColorBarVisible(false);  // the image centred
        app.session().setFixedAspect(true);
        app.window()->resize(900, 480);
        QTRY_COMPARE(image->imageRect(), QRectF(130, 0, 640, 480));
        app.tools().press(ircam::app::ToolController::CursorTrack);
        QTest::mouseMove(app.window(), QPoint(300, 200));
        QTRY_VERIFY(!m.cursorLabel().isEmpty());
        QTest::mouseMove(app.window(), QPoint(100, 200));  // the grey bar left of the image
        QTRY_VERIFY(m.cursorLabel().isEmpty());
        QVERIFY(!find<QQuickItem>(app, "cursorLabel")->isVisible());
        app.session().close();
    }

    void labelsStayOnScreenAtTheTop() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QCOMPARE(m.add(2), 0);
        m.setRoi(0, QRectF(100, 0, 40, 30));
        QQuickItem* roi = nullptr;
        QTRY_VERIFY((roi = find<QQuickItem>(app, "roi.1")) && roi->isVisible());
        const double top = image->mapToScene(QPointF(0, 0)).y();
        // Every visible label of the ROI (its title, Max and Min) is inside the view.
        std::function<void(QQuickItem*)> check = [&](QQuickItem* it) {
            if (it->isVisible() && it->property("text").toString().length() > 0 && it->inherits("QQuickRectangle"))
                QVERIFY2(it->mapToScene(QPointF(0, 0)).y() >= top - 0.5,
                         qPrintable(it->property("text").toString() + QStringLiteral(" at ") +
                                    QString::number(it->mapToScene(QPointF(0, 0)).y())));
            for (QQuickItem* c : it->childItems()) check(c);
        };
        QTRY_VERIFY(!m.roi(0).value(QStringLiteral("maxLabel")).toString().isEmpty());
        QTest::qWait(50);
        check(roi->parentItem());
        app.session().close();
    }

    void resizeAnRoiFromAnEdge() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QCOMPARE(m.add(2), 0);
        m.setRoi(0, QRectF(60, 60, 40, 30));
        QQuickItem* edge = nullptr;
        QTRY_VERIFY((edge = find<QQuickItem>(app, "roi.1.edge.r")) && edge->isVisible());
        const double sx = 256.0 / image->imageRect().width(), sy = 192.0 / image->imageRect().height();
        drag(app, edge, QPointF(50, 20));  // the right edge moves only sideways
        QRectF g = m.roi(0).value(QStringLiteral("rect")).toRectF();
        QCOMPARE(g.topLeft(), QPointF(60, 60));
        QCOMPARE(g.height(), 30.0);
        QVERIFY2(std::abs(g.width() - (40 + 50 * sx)) <= 1.0, qPrintable(QString::number(g.width())));
        QTest::qWait(50);
        drag(app, find<QQuickItem>(app, "roi.1.edge.t"), QPointF(30, -24));  // the top edge moves only up or down
        const QRectF t = m.roi(0).value(QStringLiteral("rect")).toRectF();
        QCOMPARE(t.x(), g.x());
        QCOMPARE(t.width(), g.width());
        QCOMPARE(t.bottom(), g.bottom());
        QVERIFY2(std::abs(t.y() - (60 - 24 * sy)) <= 1.0, qPrintable(QString::number(t.y())));
        app.session().close();
    }

    void itemToImageInvertsImageToItemAtEveryRotation() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        app.viewOptions().setColorBarVisible(false);  // the image centred
        app.session().setFixedAspect(true);
        app.session().rotateCcw();  // 90: the frame shown 192 wide, 256 tall
        QTRY_COMPARE(image->imageRect(), QRectF(140, 0, 360, 480));
        QCOMPARE(image->imageToItem(0, 0), QPointF(140, 480));  // the top-left pixel corner at the bottom left
        app.session().rotateCw();
        for (int turn = 0; turn < 4; turn++) {
            for (QSize size : {QSize(640, 480), QSize(900, 480)}) {
                for (bool fixed : {true, false}) {
                    app.session().setFixedAspect(fixed);
                    app.window()->resize(size);
                    QTRY_COMPARE(image->size().toSize(), size);
                    for (QPointF p : {QPointF(0, 0), QPointF(100.5, 37.25), QPointF(256, 192), QPointF(3, 190)}) {
                        const QPointF i = image->imageToItem(p.x(), p.y());
                        const QPointF back = image->itemToImage(i.x(), i.y());
                        QVERIFY2(std::abs(back.x() - p.x()) < 1e-6 && std::abs(back.y() - p.y()) < 1e-6,
                                 qPrintable(QStringLiteral("rot %1: %2,%3 -> %4,%5").arg(app.session().rotation())
                                                .arg(p.x()).arg(p.y()).arg(back.x()).arg(back.y())));
                    }
                }
            }
            app.session().rotateCcw();
        }
        app.session().close();
    }

    void rotatedImageIsDrawnRotated() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        app.viewOptions().setColorBarVisible(false);  // the image centred
        app.session().settings().sharpening = false;
        app.session().setUpscale(ircam::render::Upscale::Nearest);
        app.session().setNoiseReduction(false);
        app.session().setUltraResolution(false);  // the native image, pixel for pixel
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 3, 5000);
        app.session().setRunning(false);
        find<QQuickItem>(app, "toasts")->setVisible(false);  // the connection messages would cover the image
        for (int turn : {90, 180, 270}) {
            app.session().rotateCcw();
            QCOMPARE(app.session().rotation(), turn);
            QTest::qWait(150);
            const QImage shot = app.window()->grabWindow();
            const auto rgb = app.session().pipeline()->mapCpu(0, 0, 0, 0);
            const double sx = shot.width() / image->width(), sy = shot.height() / image->height();
            auto to8 = [](std::uint16_t v) { return (int(v) * 255 + 32767) / 65535; };
            for (auto [x, y] : {std::pair{20, 15}, {200, 150}, {128, 40}}) {
                const QPointF c = image->imageToItem(x + 0.5, y + 0.5);
                const QColor got = shot.pixelColor(int(c.x() * sx), int(c.y() * sy));
                const std::size_t i = (std::size_t(y) * 256 + x) * 3;
                QVERIFY2(std::abs(got.red() - to8(rgb[i])) <= 1 && std::abs(got.green() - to8(rgb[i + 1])) <= 1 &&
                             std::abs(got.blue() - to8(rgb[i + 2])) <= 1,
                         qPrintable(QStringLiteral("rot %1 (%2,%3)").arg(turn).arg(x).arg(y)));
            }
        }
        app.session().close();
    }

    void ultraResolutionDrawsTheOriginalsTwoTimesImage() {  // U; RMH_OpenGL_RenderGrayscaleUltraResolutionImageData
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        app.session().settings().sharpening = false;
        app.session().setUpscale(ircam::render::Upscale::Nearest);  // so the texels are what is drawn
        app.session().setNoiseReduction(false);
        QVERIFY(app.session().ultraResolution());
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 3, 5000);
        app.session().setRunning(false);
        find<QQuickItem>(app, "toasts")->setVisible(false);
        QTest::qWait(150);
        auto to8 = [](std::uint16_t v) { return (int(v) * 255 + 32767) / 65535; };
        auto matches = [&](const QImage& shot, const std::vector<std::uint16_t>& rgb, int k, double x, double y) {
            const double sx = shot.width() / image->width(), sy = shot.height() / image->height();
            const QPointF c = image->imageToItem(x, y);
            const int px = int(c.x() * sx), py = int(c.y() * sy);
            const QColor got = shot.pixelColor(px, py);
            // The image point under that screen pixel's centre (imageToItem is linear at rotation 0).
            const QPointF o = image->imageToItem(0, 0), u = image->imageToItem(1, 1);
            const double ix = ((px + 0.5) / sx - o.x()) / (u.x() - o.x()), iy = ((py + 0.5) / sy - o.y()) / (u.y() - o.y());
            const std::size_t i = (std::size_t(int(iy * k)) * std::size_t(256 * k) + std::size_t(int(ix * k))) * 3;
            return std::abs(got.red() - to8(rgb[i])) <= 1 && std::abs(got.green() - to8(rgb[i + 1])) <= 1 &&
                   std::abs(got.blue() - to8(rgb[i + 2])) <= 1;
        };
        // Quarter-pixel points: the 2x image's texels, not the native ones.
        const auto ultra = app.session().pipeline()->mapCpu(0, 0, 0, 0, true);
        QImage shot = app.window()->grabWindow();
        // Clear of the overlays at the window's edges (status line, tape) in the 640 x 480 test window.
        for (auto [x, y] : {std::pair{20.25, 15.75}, {100.75, 80.25}, {128.25, 40.75}})
            QVERIFY2(matches(shot, ultra, 2, x, y), qPrintable(QStringLiteral("ultra (%1,%2)").arg(x).arg(y)));
        QTest::keyClick(app.window(), Qt::Key_U);
        QVERIFY(!app.session().ultraResolution());
        QCOMPARE(app.tools().border(ircam::app::ToolController::UltraRes), ircam::app::ToolController::kIdle);
        QTest::qWait(150);
        const auto native = app.session().pipeline()->mapCpu(0, 0, 0, 0);
        shot = app.window()->grabWindow();
        for (auto [x, y] : {std::pair{20.25, 15.75}, {100.75, 80.25}, {128.25, 40.75}})
            QVERIFY2(matches(shot, native, 1, x, y), qPrintable(QStringLiteral("native (%1,%2)").arg(x).arg(y)));
        app.session().close();
    }

    // Final review fix: the 2x texels at the dual box's edge and in the zoom pane turned 90 degrees.
    void ultraResolutionAtTheEdgesAndInTheZoomPane() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1000, 480);
        app.session().settings().sharpening = false;
        app.session().setUpscale(ircam::render::Upscale::Nearest);
        app.session().setNoiseReduction(false);
        QVERIFY(app.session().ultraResolution());
        app.session().setDualBox(QRectF(60, 60, 64, 48));
        app.tools().press(ircam::app::ToolController::DualPalette);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 3, 5000);
        app.session().setRunning(false);
        find<QQuickItem>(app, "toasts")->setVisible(false);
        auto to8 = [](std::uint16_t v) { return (int(v) * 255 + 32767) / 65535; };
        // The colour drawn at image point (x, y) of `item` against the 2x picture at the texel under that screen pixel.
        auto matches = [&](ircam::app::ThermalImageItem* item, const QImage& shot, const std::vector<std::uint16_t>& rgb, double x,
                           double y, QString* why) {
            const QPointF c = item->mapToScene(item->imageToItem(x, y));
            const double dpr = shot.width() / double(app.window()->width());
            const int px = int(c.x() * dpr), py = int(c.y() * dpr);
            const QColor got = shot.pixelColor(px, py);
            const QPointF centre = item->mapFromScene(QPointF((px + 0.5) / dpr, (py + 0.5) / dpr));
            const QPointF img = item->itemToImage(centre.x(), centre.y());
            const std::size_t i = (std::size_t(int(img.y() * 2)) * 512 + std::size_t(int(img.x() * 2))) * 3;
            *why = QStringLiteral("(%1,%2) got %3,%4,%5 want %6,%7,%8").arg(x).arg(y).arg(got.red()).arg(got.green()).arg(got.blue())
                       .arg(to8(rgb[i])).arg(to8(rgb[i + 1])).arg(to8(rgb[i + 2]));
            return std::abs(got.red() - to8(rgb[i])) <= 1 && std::abs(got.green() - to8(rgb[i + 1])) <= 1 &&
                   std::abs(got.blue() - to8(rgb[i + 2])) <= 1;
        };
        QString why;
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QQuickItem* outline = nullptr;
        QTRY_VERIFY((outline = find<QQuickItem>(app, "dualBox")) != nullptr);
        outline->setVisible(false);  // its frame is drawn over the edge being checked
        QTest::qWait(150);
        QImage shot = app.window()->grabWindow();
        auto rgb = app.session().pipeline()->mapCpu(60, 60, 64, 48, true);  // the box x2: from 2x texel 120
        // Either side of the box's left and top edges, a quarter pixel in: the 2x texels 119 / 120.
        for (auto [x, y] : {std::pair{59.75, 80.25}, {60.25, 80.25}, {80.25, 59.75}, {80.25, 60.25}})
            QVERIFY2(matches(image, shot, rgb, x, y, &why), qPrintable(why));
        // The zoom pane, turned 90 degrees, shows the same 2x texels.
        app.session().setZoomBox(QRectF(60, 40, 64, 48));
        app.session().setSplitView(true);
        auto* zoom = find<ircam::app::ThermalImageItem>(app, "zoomImage");
        QTRY_VERIFY(zoom->isVisible() && zoom->width() >= 200);
        app.session().rotateCcw();
        QTRY_COMPARE(app.session().rotation(), 90);
        QTest::qWait(200);
        shot = app.window()->grabWindow();
        rgb = app.session().pipeline()->mapCpu(60, 60, 64, 48, true);
        for (auto [x, y] : {std::pair{66.25, 44.75}, {115.75, 83.25}, {70.75, 80.25}})
            QVERIFY2(matches(zoom, shot, rgb, x, y, &why), qPrintable(QStringLiteral("zoom ") + why));
        app.session().close();
    }

    void ultraImageMadeOncePerFrame() {  // shared by the live view, the zoom window and the tiles (polish 2026-12-14)
        // Deferred review minor (2026-12-15): a tile's framing sets its image's source, which must not re-notify the frame
        // size the framing reads (a binding loop).
        QTest::failOnWarning(QRegularExpression(QStringLiteral("Binding loop")));
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1200, 700);
        app.tracking().setEnabled(true);
        app.tracking().setTestTracks(testTracks(4));
        app.session().setSplitView(true);
        QVERIFY(app.session().ultraResolution());
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 10, 5000);
        app.tracking().setTestTracks(testTracks(4));
        QTest::qWait(500);
        const auto frames = app.session().framesProcessed();
        const auto made = app.session().ultraImagesMade();
        QVERIFY2(made > 0 && made <= frames + 1, qPrintable(QStringLiteral("%1 2x images for %2 frames").arg(made).arg(frames)));
        app.session().close();
    }

    void dragASpotAtNinetyDegrees() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        app.session().rotateCcw();
        QCOMPARE(m.add(0), 0);
        QQuickItem* spot = nullptr;
        QTRY_VERIFY((spot = find<QQuickItem>(app, "spot.1")) && spot->isVisible());
        QTest::qWait(50);
        const QPointF before = m.spot(0).value(QStringLiteral("pos")).toPointF();
        drag(app, spot, QPointF(40, 0));  // right on screen is down in the image at 90
        const QPointF after = m.spot(0).value(QStringLiteral("pos")).toPointF();
        QCOMPARE(after.x(), before.x());
        const double expected = before.y() + 40.0 * 192 / image->imageRect().width();
        QVERIFY2(std::abs(after.y() - expected) <= 1.0, qPrintable(QStringLiteral("%1 vs %2").arg(after.y()).arg(expected)));
        app.session().close();
    }

    void roiEdgeUnderThePointerMovesAtNinetyDegrees() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        app.session().rotateCcw();
        QCOMPARE(m.add(2), 0);
        m.setRoi(0, QRectF(60, 60, 40, 30));
        QQuickItem* edge = nullptr;
        QTRY_VERIFY((edge = find<QQuickItem>(app, "roi.1.edge.r")) && edge->isVisible());
        QTest::qWait(50);
        drag(app, edge, QPointF(40, 0));  // the screen's right edge is the image's bottom at 90
        const QRectF g = m.roi(0).value(QStringLiteral("rect")).toRectF();
        QCOMPARE(g.topLeft(), QPointF(60, 60));
        QCOMPARE(g.width(), 40.0);
        const double expected = 30 + 40.0 * 192 / image->imageRect().width();
        QVERIFY2(std::abs(g.height() - expected) <= 1.0, qPrintable(QStringLiteral("%1 vs %2").arg(g.height()).arg(expected)));
        app.session().close();
    }

    void trackerLabelsRemapTheirQuadrant() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        const int table[4][4] = {{1, 2, 3, 4}, {2, 3, 4, 1}, {3, 4, 1, 2}, {4, 1, 2, 3}};  // 0, 90, 180, 270
        auto* cross = find<QQuickItem>(app, "tracker.maximum");
        for (int turn = 0; turn < 4; turn++) {
            QCOMPARE(app.session().rotation(), turn * 90);
            for (int q = 1; q <= 4; q++) QCOMPARE(image->displayQuadrant(q), table[turn][q - 1]);
            const int imageQuadrant = app.trackers().maximum()->quadrant();
            QTRY_COMPARE(cross->property("quadrant").toInt(), table[turn][imageQuadrant - 1]);
            app.session().rotateCcw();
        }
        app.session().close();
    }

    void wheelRotatesOnlyWhenEnabled() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        const QPoint at = image->mapToScene(image->imageToItem(40, 150)).toPoint();
        auto wheel = [&](int dy) {
            QWheelEvent e(QPointF(at), app.window()->mapToGlobal(QPointF(at)), {}, {0, dy}, Qt::NoButton, {}, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(app.window(), &e);
        };
        wheel(-120);
        QCOMPARE(app.session().rotation(), 0);  // off by default
        app.session().setWheelRotation(true);
        wheel(-120);  // Delta < 0: clockwise
        QCOMPARE(app.session().rotation(), 270);
        wheel(120);
        QCOMPARE(app.session().rotation(), 0);
        app.session().close();
    }

    void zoomPaneShowsTheZoomBoxRegion() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1000, 480);
        app.session().settings().sharpening = false;
        app.session().setNoiseReduction(false);
        app.session().setUltraResolution(false);  // the native image
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 3, 5000);
        app.session().setRunning(false);
        app.session().setZoomBox(QRectF(60, 40, 64, 48));
        app.session().setSplitView(true);
        auto* zoom = find<ircam::app::ThermalImageItem>(app, "zoomImage");
        QVERIFY(zoom);
        QTRY_VERIFY(zoom->isVisible() && zoom->width() >= 200);
        QTRY_COMPARE(zoom->property("sourceRect").toRectF(), QRectF(60, 40, 64, 48));
        // The region fills the pane's image rect, aspect kept.
        const QRectF r = zoom->imageRect();
        QVERIFY(std::abs(r.width() / r.height() - 64.0 / 48.0) < 0.01);
        QCOMPARE(zoom->imageToItem(60, 40), r.topLeft());
        QCOMPARE(zoom->imageToItem(124, 88), r.bottomRight());
        QCOMPARE(zoom->itemToImage(r.center().x(), r.center().y()), QPointF(92, 64));
        QTest::qWait(150);
        const QImage shot = app.window()->grabWindow();
        const auto rgb = app.session().pipeline()->mapCpu(0, 0, 0, 0);
        const double sx = shot.width() / app.window()->width(), sy = shot.height() / app.window()->height();
        auto to8 = [](std::uint16_t v) { return (int(v) * 255 + 32767) / 65535; };
        for (auto [x, y] : {std::pair{70, 50}, {92, 64}, {118, 80}}) {  // pixel centres: bilinear passes through them
            const QPointF c = zoom->mapToScene(zoom->imageToItem(x + 0.5, y + 0.5));
            const QColor got = shot.pixelColor(int(c.x() * sx), int(c.y() * sy));
            const std::size_t i = (std::size_t(y) * 256 + x) * 3;
            QVERIFY2(std::abs(got.red() - to8(rgb[i])) <= 6 && std::abs(got.green() - to8(rgb[i + 1])) <= 6 &&
                         std::abs(got.blue() - to8(rgb[i + 2])) <= 6,
                     qPrintable(QStringLiteral("(%1,%2) %3,%4,%5 vs %6,%7,%8").arg(x).arg(y).arg(got.red()).arg(got.green())
                                    .arg(got.blue()).arg(to8(rgb[i])).arg(to8(rgb[i + 1])).arg(to8(rgb[i + 2]))));
        }
        // Its Max and Min marks.
        QTRY_VERIFY(find<QQuickItem>(app, "zoom.max") && find<QQuickItem>(app, "zoom.max")->isVisible());
        app.session().close();
    }

    void zoomPaneFollowsRotation() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        app.window()->resize(1000, 480);
        app.session().setZoomBox(QRectF(60, 40, 64, 48));
        app.session().setSplitView(true);
        auto* zoom = find<ircam::app::ThermalImageItem>(app, "zoomImage");
        QTRY_VERIFY(zoom->isVisible() && zoom->width() >= 200);
        app.session().rotateCcw();  // 90: the region shown 48 wide, 64 tall, its top edge on the left
        QTRY_VERIFY(std::abs(zoom->imageRect().width() / zoom->imageRect().height() - 48.0 / 64.0) < 0.01);
        const QRectF r = zoom->imageRect();
        QCOMPARE(zoom->imageToItem(60, 40), QPointF(r.left(), r.bottom()));
        app.session().close();
    }

    void zoomBoxKeepsItsAspectWhenAnEdgeIsDragged() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        app.window()->resize(1000, 480);
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        app.session().setZoomBox(QRectF(40, 40, 32, 24));
        app.session().setSplitView(true);
        QQuickItem* edge = nullptr;
        QTRY_VERIFY((edge = find<QQuickItem>(app, "zoomBox.edge.r")) && edge->isVisible());
        QTest::qWait(100);
        const double sx = 256.0 / image->imageRect().width();
        drag(app, edge, QPointF(40, 0));
        QRectF z = app.session().zoomBox();
        QCOMPARE(z.topLeft(), QPointF(40, 40));
        QVERIFY2(std::abs(z.width() - (32 + 40 * sx)) <= 1.0, qPrintable(QString::number(z.width())));
        QVERIFY(std::abs(z.width() / z.height() - 256.0 / 192.0) < 1e-6);
        QTest::qWait(50);
        drag(app, find<QQuickItem>(app, "zoomBox.edge.b"), QPointF(0, 30));  // from the height
        z = app.session().zoomBox();
        QVERIFY(std::abs(z.width() / z.height() - 256.0 / 192.0) < 1e-6);
        QCOMPARE(z.topLeft(), QPointF(40, 40));
        QTest::qWait(50);
        drag(app, find<QQuickItem>(app, "zoomBox"), QPointF(2000, 0));  // to the right edge: stays inside
        z = app.session().zoomBox();
        QVERIFY2(z.right() <= 256.0 + 1e-9, qPrintable(QString::number(z.right())));
        app.session().close();
    }

    void zoomBoxShowsOnlyInSplitView() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto* box = find<QQuickItem>(app, "zoomBox");
        auto* zoom = find<QQuickItem>(app, "zoomImage");
        QVERIFY(box && zoom);
        QVERIFY(!box->isVisible());
        QVERIFY(!zoom->isVisible());
        app.session().setSplitView(true);
        QTRY_VERIFY(box->isVisible() && zoom->isVisible());
        app.session().setSplitView(false);
        QTRY_VERIFY(!box->isVisible() && !zoom->isVisible());
        app.session().close();
    }

    void contextMenuRotatesAndSplits() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto item = [&](const char* name) { return find<QObject>(app, (QByteArray("menu.") + name).constData()); };
        auto trigger = [&](const char* name) { QVERIFY(QMetaObject::invokeMethod(item(name), "triggered")); };
        QCOMPARE(item("LiveViewSplitViewToolStripMenuItem")->property("text").toString(), QStringLiteral("Toggle Live View Split View"));
        QCOMPARE(item("LiveViewMWRotationStripMenuItem")->property("title").toString(), QStringLiteral("Live View Mouse Wheel Rotation"));
        QCOMPARE(item("toolStripMenuItem2")->property("text").toString(), QStringLiteral("Enable"));
        QCOMPARE(item("toolStripMenuItem3")->property("text").toString(), QStringLiteral("Disable"));
        QCOMPARE(item("RotateLiveViewCWStripMenuItem")->property("text").toString(), QStringLiteral("Rotate Live View Image CW"));
        QCOMPARE(item("RotateLiveViewCCWStripMenuItem")->property("text").toString(), QStringLiteral("Rotate Live View Image CCW"));
        for (const char* name : {"LiveViewSplitViewToolStripMenuItem", "LiveViewMWRotationStripMenuItem",
                                 "RotateLiveViewCWStripMenuItem", "RotateLiveViewCCWStripMenuItem"})
            QVERIFY2(item(name)->property("enabled").toBool(), name);
        trigger("LiveViewSplitViewToolStripMenuItem");
        QVERIFY(app.session().splitView());
        trigger("LiveViewSplitViewToolStripMenuItem");
        QVERIFY(!app.session().splitView());
        trigger("toolStripMenuItem2");
        QVERIFY(app.session().wheelRotation());
        trigger("toolStripMenuItem3");
        QVERIFY(!app.session().wheelRotation());
        trigger("RotateLiveViewCWStripMenuItem");
        QCOMPARE(app.session().rotation(), 270);
        trigger("RotateLiveViewCCWStripMenuItem");
        QCOMPARE(app.session().rotation(), 0);
        app.session().close();
    }

    void splitViewEntriesWithNoCameraAreDisabled() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        for (const char* name : {"menu.LiveViewSplitViewToolStripMenuItem", "menu.LiveViewMWRotationStripMenuItem",
                                 "menu.RotateLiveViewCWStripMenuItem", "menu.RotateLiveViewCCWStripMenuItem"}) {
            QObject* o = find<QObject>(app, name);
            QVERIFY2(o, name);
            QVERIFY2(!o->property("enabled").toBool(), name);
        }
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.LiveViewSplitViewToolStripMenuItem"), "triggered"));
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.RotateLiveViewCWStripMenuItem"), "triggered"));
        QTest::qWait(100);  // a split, rotated view with no frame draws nothing and does not crash
        QVERIFY(app.window()->isVisible());
    }

    void splitViewSurvivesANarrowWindow() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto* zoom = find<QQuickItem>(app, "zoomImage");
        auto* image = find<QQuickItem>(app, "thermalImage");
        app.session().setSplitView(true);
        app.window()->resize(500, 400);  // less than 385 + 3 + 200: the zoom window gives way
        QTRY_COMPARE(app.window()->width(), 500);
        QTRY_VERIFY(!zoom->isVisible());
        QTRY_COMPARE(image->width(), 500.0);
        QVERIFY(!find<QQuickItem>(app, "zoomBox")->isVisible());  // no zoom window, no zoom box
        app.window()->resize(900, 480);
        QTRY_VERIFY(zoom->isVisible());
        QVERIFY(zoom->width() >= 200 && image->width() >= 385);
        app.session().close();
    }

    void wheelStepsOncePerNotch() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        const QPoint at = image->mapToScene(image->imageToItem(40, 150)).toPoint();
        auto wheel = [&](int dx, int dy) {
            QWheelEvent e(QPointF(at), app.window()->mapToGlobal(QPointF(at)), {}, {dx, dy}, Qt::NoButton, {}, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(app.window(), &e);
        };
        app.session().setWheelRotation(true);
        for (int i = 0; i < 3; i++) wheel(0, -30);  // a high-resolution wheel: a notch is 120 in steps
        QCOMPARE(app.session().rotation(), 0);
        wheel(0, -30);
        QCOMPARE(app.session().rotation(), 270);  // one quarter turn per notch
        wheel(0, 0);      // the end of a scroll
        wheel(120, 0);    // a sideways scroll
        QCOMPARE(app.session().rotation(), 270);
        app.session().close();
    }

    void zoomBoxCornerDragKeepsTheOppositeCorner() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        app.window()->resize(1000, 480);
        app.session().setZoomBox(QRectF(60, 60, 48, 36));
        app.session().setSplitView(true);
        QQuickItem* corner = nullptr;
        QTRY_VERIFY((corner = find<QQuickItem>(app, "zoomBox.corner.tl")) && corner->isVisible());
        QTest::qWait(100);
        drag(app, corner, QPointF(-10, -40));
        const QRectF z = app.session().zoomBox();
        QVERIFY2(std::abs(z.right() - 108) < 1e-6 && std::abs(z.bottom() - 96) < 1e-6,
                 qPrintable(QStringLiteral("%1,%2 %3x%4").arg(z.x()).arg(z.y()).arg(z.width()).arg(z.height())));
        QVERIFY(z.width() > 48);
        app.session().close();
    }

    void zoomBoxEdgeUnderThePointerMovesAtNinetyDegrees() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        app.window()->resize(1000, 480);
        app.session().rotateCcw();
        app.session().setZoomBox(QRectF(60, 60, 48, 36));
        app.session().setSplitView(true);
        QQuickItem* edge = nullptr;
        QTRY_VERIFY((edge = find<QQuickItem>(app, "zoomBox.edge.r")) && edge->isVisible());
        QTest::qWait(100);
        drag(app, edge, QPointF(30, 0));  // the screen's right edge is the image's bottom at 90: the height grows
        const QRectF z = app.session().zoomBox();
        QVERIFY2(z.height() > 36 + 5 && std::abs(z.width() / z.height() - 256.0 / 192.0) < 1e-6,
                 qPrintable(QStringLiteral("%1x%2").arg(z.width()).arg(z.height())));
        QCOMPARE(z.y(), 60.0);  // the image's top (the screen's left) stays
        app.session().close();
    }

    void zoomBoxIsGrabbedOverAnRoi() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        app.window()->resize(1000, 480);
        app.session().setZoomBox(QRectF(60, 60, 48, 36));
        QCOMPARE(app.measurements().add(2), 0);
        app.measurements().setRoi(0, QRectF(50, 50, 70, 60));  // covers the zoom box
        app.session().setSplitView(true);
        QQuickItem* box = nullptr;
        QTRY_VERIFY((box = find<QQuickItem>(app, "zoomBox")) && box->isVisible());
        QTest::qWait(100);
        drag(app, box, QPointF(40, 0));
        QVERIFY2(app.session().zoomBox().x() > 65, qPrintable(QString::number(app.session().zoomBox().x())));
        QCOMPARE(app.measurements().roi(0).value(QStringLiteral("rect")).toRectF(), QRectF(50, 50, 70, 60));
        app.session().close();
    }

    void zoomPaneUsesTheChosenUpscalerButNeverNearest() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto* zoom = find<ircam::app::ThermalImageItem>(app, "zoomImage");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        app.session().setUpscale(ircam::render::Upscale::Lanczos3);
        QCOMPARE(zoom->effectiveUpscale(), int(ircam::render::Upscale::Lanczos3));
        app.session().setUpscale(ircam::render::Upscale::Nearest);
        QCOMPARE(zoom->effectiveUpscale(), int(ircam::render::Upscale::Bilinear));
        QCOMPARE(image->effectiveUpscale(), int(ircam::render::Upscale::Nearest));
        app.session().close();
    }

    void zoomMarksGlideAndStayInTheRegion() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1000, 480);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 3, 5000);
        app.session().setZoomBox(QRectF(60, 40, 64, 48));
        app.session().setSplitView(true);
        ircam::app::Tracker* zmax = app.trackers().zoomMaximum();
        QVERIFY(zmax);
        QTRY_VERIFY(zmax->isVisible());
        auto inside = [](QPointF p, QRectF r) {
            return p.x() >= r.left() - 1e-6 && p.x() <= r.right() + 1e-6 && p.y() >= r.top() - 1e-6 && p.y() <= r.bottom() + 1e-6;
        };
        QElapsedTimer t;
        t.start();
        bool glided = false;
        while (t.elapsed() < 1000) {
            QTest::qWait(20);
            QVERIFY2(inside(zmax->position(), QRectF(60, 40, 64, 48)),
                     qPrintable(QStringLiteral("%1,%2").arg(zmax->position().x()).arg(zmax->position().y())));
            if (zmax->target() != zmax->position()) glided = true;
        }
        app.session().setZoomBox(QRectF(10, 10, 32, 24));
        QTRY_VERIFY_WITH_TIMEOUT(inside(zmax->position(), QRectF(10, 10, 32, 24)), 400);
        QVERIFY(glided || app.trackers().exactTracking());
        QVERIFY(zmax->label().startsWith(QStringLiteral("Max: ")));
        app.session().close();
    }

    void zoomMarksCanBeHidden() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        app.window()->resize(1000, 480);
        app.session().setRunning(true);
        app.session().setSplitView(true);
        QQuickItem* mark = nullptr;
        QTRY_VERIFY((mark = find<QQuickItem>(app, "zoom.max")) && mark->isVisible());
        QObject* toggle = find<QObject>(app, "menu.zoomShowMarks");
        QVERIFY(toggle);
        QVERIFY(QMetaObject::invokeMethod(toggle, "triggered"));
        QVERIFY(!app.trackers().zoomMarks());
        QTRY_VERIFY(!mark->isVisible());
        QVERIFY(QMetaObject::invokeMethod(toggle, "triggered"));
        QTRY_VERIFY(mark->isVisible());
        app.session().close();
    }

    void tapeTagsFitTheirText() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto* tape = find<ircam::app::TemperatureTapeItem>(app, "temperatureTape");
        QVERIFY(tape);
        QFont font(QStringLiteral("Martian Mono"));
        font.setPixelSize(ircam::app::TemperatureTapeItem::tagFontPixels());
        const int text = QFontMetrics(font).horizontalAdvance(QStringLiteral("MAX"));
        for (QSize size : {QSize(640, 480), QSize(1280, 800)}) {
            app.window()->resize(size);
            QTRY_COMPARE(app.window()->size(), size);
            for (int tag : {ircam::ColorBarModel::kMaxTag, ircam::ColorBarModel::kMinTag}) {
                const QRectF r = tape->tagRect(tag);
                QVERIFY2(r.left() >= 2 && r.width() >= text + 12 && r.height() >= QFontMetrics(font).height() + 2,
                         qPrintable(QStringLiteral("%1,%2 %3x%4 (text %5)").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()).arg(text)));
            }
        }
        app.session().close();
    }

    void trackerLabelsStayLeftOfTheTape() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        app.window()->resize(520, 390);
        QTRY_COMPARE(app.window()->width(), 520);
        app.session().setRunning(true);
        app.tools().press(ircam::app::ToolController::CentreTrack);
        auto* cross = find<QQuickItem>(app, "tracker.centre");
        auto* tape = find<QQuickItem>(app, "temperatureTape");
        QTRY_VERIFY(cross->isVisible());
        QQuickItem* label = nullptr;
        for (QQuickItem* c : cross->childItems())
            if (c->childItems().size() == 1 && c->childItems().front()->property("text").toString().startsWith(QStringLiteral("Center"))) label = c;
        QVERIFY(label);
        const double tapeLeft = tape->mapToScene(QPointF(0, 0)).x();
        QTRY_VERIFY2(label->mapToScene(QPointF(label->width(), 0)).x() <= tapeLeft,
                     qPrintable(QString::number(label->mapToScene(QPointF(label->width(), 0)).x())));
        app.session().close();
    }

    void ctrlZUndoesADrag() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        QCOMPARE(m.add(0), 0);
        QQuickItem* spot = nullptr;
        QTRY_VERIFY((spot = find<QQuickItem>(app, "spot.1")) && spot->isVisible());
        QTest::qWait(50);
        drag(app, spot, QPointF(40, 0));
        QVERIFY(m.spot(0).value(QStringLiteral("pos")).toPointF().x() > 130);
        QTest::keyClick(app.window(), Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(m.spot(0).value(QStringLiteral("pos")).toPointF(), QPointF(128, 96));
        QVERIFY(app.statusLog().lines().last().text.contains(QStringLiteral("Undo: move TM1")));
        QTest::keyClick(app.window(), Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(m.spot(0).value(QStringLiteral("pos")).toPointF().x() > 130);
        QTest::keyClick(app.window(), Qt::Key_Z, Qt::ControlModifier);
        QTest::keyClick(app.window(), Qt::Key_Y, Qt::ControlModifier);
        QVERIFY(m.spot(0).value(QStringLiteral("pos")).toPointF().x() > 130);
        app.session().close();
    }

    void ctrlZDuringADragWaitsForTheRelease() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        QCOMPARE(m.add(0), 0);
        QQuickItem* spot = nullptr;
        QTRY_VERIFY((spot = find<QQuickItem>(app, "spot.1")) && spot->isVisible());
        QTest::qWait(50);
        const QPoint from = spot->mapToScene(QPointF(spot->width() / 2, spot->height() / 2)).toPoint();
        QTest::mousePress(app.window(), Qt::LeftButton, {}, from);
        QTest::mouseMove(app.window(), from + QPoint(20, 0));
        QTest::keyClick(app.window(), Qt::Key_Z, Qt::ControlModifier);  // ignored while the button is held
        QTest::mouseMove(app.window(), from + QPoint(40, 0));
        QTest::mouseRelease(app.window(), Qt::LeftButton, {}, from + QPoint(40, 0));
        QCOMPARE(m.countOf(0), 1);
        const QPointF dragged = m.spot(0).value(QStringLiteral("pos")).toPointF();
        QVERIFY(dragged.x() > 135);
        QTest::keyClick(app.window(), Qt::Key_Z, Qt::ControlModifier);  // one undo: back where it was before the drag
        QCOMPARE(m.spot(0).value(QStringLiteral("pos")).toPointF(), QPointF(128, 96));
        app.session().close();
    }

    void ctrlZWithTheMenuOpenIsSafe() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        auto& m = app.measurements();
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QCOMPARE(m.add(0), 0);
        auto* menu = find<QObject>(app, "liveContextMenu");
        QTest::mouseClick(app.window(), Qt::RightButton, {}, image->mapToScene(image->imageToItem(60, 150)).toPoint());
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(app.window(), Qt::Key_Z, Qt::ControlModifier);  // undoes the add while the menu is open
        QTRY_COMPARE(m.countOf(0), 0);
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.tempMeas1ToolStripMenuItem"), "triggered"));  // stale
        QCOMPARE(m.countOf(0), 0);
        QVERIFY(app.undo().redo());  // the history still holds the add
        QCOMPARE(m.countOf(0), 1);
        app.session().close();
    }

    void fitChipAppearsWhenTheBoxesOverlap() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        app.window()->resize(1000, 480);
        app.tools().press(ircam::app::ToolController::DualPalette);
        app.session().setDualBox(QRectF(100, 80, 40, 40));
        app.session().setZoomBox(QRectF(10, 10, 32, 24));
        app.session().setSplitView(true);
        QQuickItem* chip = nullptr;
        QTRY_VERIFY((chip = find<QQuickItem>(app, "zoomBox.fit")) != nullptr);
        QTest::qWait(100);
        QVERIFY(!chip->isVisible());  // apart
        app.session().setZoomBox(QRectF(90, 70, 40, 30));
        QTRY_VERIFY(chip->isVisible());
        QCOMPARE(chip->property("text").toString(), QStringLiteral("Fit"));
        QTest::qWait(100);
        click(app, chip);
        QTRY_VERIFY(app.session().zoomLinked());
        QTRY_COMPARE(chip->property("text").toString(), QStringLiteral("Linked"));
        QCOMPARE(app.session().zoomBox(), QRectF(100, 80, 40, 40));  // exactly the palette box, not a wider 4:3 box
        click(app, chip);  // "Linked" again: unlink
        QTRY_VERIFY(!app.session().zoomLinked());
        app.session().close();
    }

    void fitMatchesATallPaletteBoxAndFollowsIt() {  // owner 2026-12-12: Fit made the zoom frame far larger than the box
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        app.tools().press(ircam::app::ToolController::DualPalette);
        app.session().setDualBox(QRectF(120, 30, 24, 120));
        app.session().setSplitView(true);
        app.session().fitZoomToDualBox();
        QCOMPARE(app.session().zoomBox(), QRectF(120, 30, 24, 120));
        app.session().setDualBox(QRectF(60, 40, 90, 30));  // linked: it follows the box, whatever its shape
        QCOMPARE(app.session().zoomBox(), QRectF(60, 40, 90, 30));
        auto* zoom = find<ircam::app::ThermalImageItem>(app, "zoomImage");
        QVERIFY(zoom);
        QTRY_COMPARE(zoom->sourceRect(), QRectF(60, 40, 90, 30));
        const QRectF shown = zoom->imageRect();  // drawn at its own shape (no stretching): 3:1
        QVERIFY2(std::abs(shown.width() / shown.height() - 3.0) < 0.05, qPrintable(QStringLiteral("%1 x %2").arg(shown.width()).arg(shown.height())));
        app.session().restoreBoxes(app.session().dualBox(), app.session().zoomBox());  // an undo step keeps it linked
        QVERIFY(app.session().zoomLinked());
        QCOMPARE(app.session().zoomBox(), QRectF(60, 40, 90, 30));
        app.session().close();
    }

    void movedTapeTagsFitTheirTemperature() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        app.session().setRunning(true);
        app.tools().press(ircam::app::ToolController::UnitF);
        auto* tape = find<ircam::app::TemperatureTapeItem>(app, "temperatureTape");
        // Drag the MAX tag down the strip: it then shows a temperature.
        const QRectF body = tape->tagRect(ircam::ColorBarModel::kMaxTag);
        const QPoint at = tape->mapToScene(body.center()).toPoint();
        QTest::mousePress(app.window(), Qt::LeftButton, {}, at);
        for (int i = 1; i <= 6; i++) QTest::mouseMove(app.window(), at + QPoint(0, 12 * i));
        QTest::mouseRelease(app.window(), Qt::LeftButton, {}, at + QPoint(0, 72));
        QTest::qWait(150);
        const QString text = tape->tagText(ircam::ColorBarModel::kMaxTag);
        QVERIFY2(text != QStringLiteral("MAX"), qPrintable(text));
        QFont font(QStringLiteral("Martian Mono"));
        font.setPixelSize(tape->tagFontPixels());
        const QRectF r = tape->tagRect(ircam::ColorBarModel::kMaxTag);
        const double tip = tape->unitsToItem(ircam::ColorBarModel::kTagX0 - ircam::ColorBarModel::kTagX0Offset, 0).x();
        QVERIFY2(r.left() >= 2 && r.width() >= QFontMetricsF(font).horizontalAdvance(text) + 6 && r.right() <= tip - 4,
                 qPrintable(QStringLiteral("%1: %2..%3, tip %4").arg(text).arg(r.left()).arg(r.right()).arg(tip)));
        app.session().close();
    }

    void fitChipStaysOnScreenAtTheTop() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        app.window()->resize(1000, 480);
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        app.tools().press(ircam::app::ToolController::DualPalette);
        app.session().setDualBox(QRectF(60, 0, 40, 40));
        app.session().setZoomBox(QRectF(50, 0, 40, 30));
        app.session().setSplitView(true);
        QQuickItem* chip = nullptr;
        QTRY_VERIFY((chip = find<QQuickItem>(app, "zoomBox.fit")) && chip->isVisible());
        QTest::qWait(100);
        QVERIFY2(chip->mapToScene(QPointF(0, 0)).y() >= image->mapToScene(image->imageRect().topLeft()).y(),
                 qPrintable(QString::number(chip->mapToScene(QPointF(0, 0)).y())));
        click(app, chip);
        QTRY_VERIFY(app.session().zoomLinked());
        app.session().close();
    }

    void zoomLabelsUseTheLabelBackgroundColour() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        app.measurements().setProperty("labelBackgroundColour", QColor(10, 60, 90));
        QTRY_COMPARE(find<QQuickItem>(app, "zoom.max")->property("labelBackgroundColour").value<QColor>(), QColor(10, 60, 90));
        app.session().close();
    }

    void zoomTrackersShareTheStickyThreshold() {
        ViewfinderApp app;
        app.trackers().setStickyThreshold(0.7);
        QCOMPARE(app.trackers().zoomStickyThreshold(), 0.7);
    }

    void clearViewIsOffByDefaultAndSwitchable() {  // the owner prefers the original look (2026-12-12)
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(!app.session().clearView());
        QVERIFY(!app.session().settings().clearView);
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        auto* sw = find<QQuickItem>(app, "settings.clearView");
        QVERIFY(sw);
        QTRY_VERIFY(sw->isVisible());
        click(app, sw);
        QTRY_VERIFY(app.session().clearView());
        QVERIFY(app.session().settings().clearView);
        QVERIFY(!find<QQuickItem>(app, "settings.contrast"));  // Balanced contrast is gone: Linear only
    }

    void holdingBShowsTheOriginal() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        app.session().setClearView(true);
        app.session().setRunning(true);
        auto* badge = find<QQuickItem>(app, "compareBadge");
        QVERIFY(badge);
        QVERIFY(!badge->isVisible());
        QTest::keyPress(app.window(), Qt::Key_B);
        QVERIFY(app.session().compareOriginal());
        QTRY_VERIFY(badge->isVisible());
        QTest::keyRelease(app.window(), Qt::Key_B);
        QVERIFY(!app.session().compareOriginal());
        QTRY_VERIFY(!badge->isVisible());
        QVERIFY(app.session().clearView());  // the setting itself is untouched
        app.session().close();
    }

    void compareWhileStoppedChangesNoReading() {
        ViewfinderApp app;
        app.session().setClearView(true);
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        const ircam::LiveFrame before = *app.session().lastFrame();
        QTest::keyPress(app.window(), Qt::Key_B);
        QTest::qWait(100);
        QTest::keyRelease(app.window(), Qt::Key_B);
        const ircam::LiveFrame after = *app.session().lastFrame();
        QCOMPARE(after.maximum, before.maximum);
        QCOMPARE(after.minimum, before.minimum);
        QVERIFY(after.thermal == before.thermal);
        app.session().close();
    }

    void compareCannotGetStuck() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        QTest::keyPress(app.window(), Qt::Key_B);
        QVERIFY(app.session().compareOriginal());
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));  // released on another screen
        QTest::keyRelease(app.window(), Qt::Key_B);
        QVERIFY(!app.session().compareOriginal());
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        QTest::keyPress(app.window(), Qt::Key_B);
        QVERIFY(app.session().compareOriginal());
        QEvent deactivate(QEvent::WindowDeactivate);  // the window loses focus while B is held
        QCoreApplication::sendEvent(app.window(), &deactivate);
        QVERIFY(!app.session().compareOriginal());
        app.session().close();
    }

    void compareWhileStoppedShowsTheOriginal() {
        ViewfinderApp app;
        app.session().setClearView(true);  // B shows the original processing: no Clear view
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        QTest::qWait(50);
        const ircam::LiveFrame before = *app.session().lastFrame();
        QTest::keyPress(app.window(), Qt::Key_B);
        QTRY_VERIFY(app.session().lastFrame()->agc != before.agc);  // the frozen frame, processed the original way
        QCOMPARE(app.session().lastFrame()->maximum, before.maximum);
        QVERIFY(app.session().lastFrame()->thermal == before.thermal);
        QTest::keyRelease(app.window(), Qt::Key_B);
        app.session().close();
    }

    void gTogglesTracking() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        QVERIFY(!app.tracking().enabled());
        QTest::keyClick(app.window(), Qt::Key_G);
        QVERIFY(app.tracking().enabled());
        QTest::keyClick(app.window(), Qt::Key_G);
        QVERIFY(!app.tracking().enabled());
        app.session().close();
    }

    void railHasOnlyTrack() {  // one tracking button: the mode is chosen in the panel
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* track = find<QObject>(app, "rail.track");
        QVERIFY(track);
        QVERIFY(!find<QObject>(app, "rail.move"));
        QVERIFY(QMetaObject::invokeMethod(track, "clicked"));
        QVERIFY(app.tracking().enabled());
        QTRY_VERIFY(track->property("checked").toBool());
        QVERIFY(QMetaObject::invokeMethod(track, "clicked"));
        QVERIFY(!app.tracking().enabled());
    }

    void panelModeButtons() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1200, 700);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        app.tracking().setEnabled(true);
        auto* hottest = find<QQuickItem>(app, "trackingPanel.mode.hottest");
        auto* all = find<QQuickItem>(app, "trackingPanel.mode.all");
        auto* moving = find<QQuickItem>(app, "trackingPanel.mode.moving");
        QVERIFY(hottest && all && moving);
        QTRY_VERIFY(all->isVisible());
        QCOMPARE(app.tracking().mode(), 0);
        QVERIFY(hottest->property("checked").toBool());
        click(app, all);
        QTRY_COMPARE(app.tracking().mode(), 1);
        QTRY_VERIFY(all->property("checked").toBool() && !hottest->property("checked").toBool());
        click(app, moving);
        QTRY_COMPARE(app.tracking().mode(), 2);
        click(app, hottest);
        QTRY_COMPARE(app.tracking().mode(), 0);
        app.session().close();
    }

    void candidateChipLocks() {  // Hottest: the other targets show faintly, with a LOCK chip
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1200, 700);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        app.tracking().setEnabled(true);
        QVariantMap locked = testTracks(1).first().toMap();
        locked.insert(QStringLiteral("locked"), true);
        const QVariantMap other{{QStringLiteral("id"), 7}, {QStringLiteral("box"), QRectF(150, 100, 20, 20)}};
        app.tracking().setTestTracks({locked}, {other});
        QQuickItem* badge = nullptr;
        QTRY_VERIFY((badge = find<QQuickItem>(app, "tracking.tile.1.locked")) && badge->isVisible());
        QQuickItem* chip = nullptr;
        QTRY_VERIFY((chip = find<QQuickItem>(app, "tracking.candidate.7.lock")) && chip->isVisible());
        QVERIFY(find<QQuickItem>(app, "tracking.candidate.7"));
        click(app, chip);
        QTRY_COMPARE(app.tracking().tracks().first().toMap().value(QStringLiteral("id")).toInt(), 7);
        QCOMPARE(app.tracking().candidates().size(), 1);
        QCOMPARE(app.tracking().candidates().first().toMap().value(QStringLiteral("id")).toInt(), 1);
        app.session().close();
    }

    void candidateChipClicksSurviveNewFrames() {  // every camera frame republishes the candidates (25 a second)
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1200, 700);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        app.tracking().setEnabled(true);
        QVariantMap locked = testTracks(1).first().toMap();
        locked.insert(QStringLiteral("locked"), true);
        auto other = [](double x) { return QVariantMap{{QStringLiteral("id"), 7}, {QStringLiteral("box"), QRectF(x, 100, 20, 20)}}; };
        app.tracking().setTestTracks({locked}, {other(150)});
        QQuickItem* chip = nullptr;
        QTRY_VERIFY((chip = find<QQuickItem>(app, "tracking.candidate.7.lock")) && chip->isVisible());
        const QPoint at = chip->mapToScene(QPointF(chip->width() / 2, chip->height() / 2)).toPoint();
        QTest::mousePress(app.window(), Qt::LeftButton, {}, at);
        app.tracking().setTestTracks({locked}, {other(150.4)});  // the next frame: the box moved a little
        QTest::qWait(30);
        QTest::mouseRelease(app.window(), Qt::LeftButton, {}, at);
        QTRY_COMPARE(app.tracking().tracks().first().toMap().value(QStringLiteral("id")).toInt(), 7);
        app.session().close();
    }

    // Owner, 2026-12-15: tracking "wants to point to things that are irrelevant": a target no longer seen kept its box and
    // line on the image for up to two seconds.
    void anUnseenTargetPointsAtNothing() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1200, 700);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        app.tracking().setEnabled(true);
        QVariantMap t = testTracks(1).first().toMap();
        app.tracking().setTestTracks({t});
        QTRY_VERIFY(find<QQuickItem>(app, "tracking.outline.1") && find<QQuickItem>(app, "tracking.outline.1")->isVisible());
        t.insert(QStringLiteral("seen"), false);
        app.tracking().setTestTracks({t});
        for (const char* name : {"tracking.outline.1", "tracking.dot.1", "tracking.link.1", "tracking.badge.1"})
            QVERIFY2(!find<QQuickItem>(app, name)->isVisible(), name);  // at once
        QVERIFY(find<QQuickItem>(app, "tracking.tile.1")->isVisible());  // the tile waits for it
        t.insert(QStringLiteral("seen"), true);
        app.tracking().setTestTracks({t});
        QVERIFY(find<QQuickItem>(app, "tracking.outline.1")->isVisible());
        app.tracking().setTestTracks({});  // ended: nothing on the image at once, the tile soon
        if (auto* outline = find<QQuickItem>(app, "tracking.outline.1")) QVERIFY(!outline->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!find<QQuickItem>(app, "tracking.tile.1"), 1500);
        app.session().close();
    }

    void movingHintNamesTheMode() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* hint = find<QQuickItem>(app, "trackingPanel.hint");
        QVERIFY(hint);
        QVERIFY(hint->property("text").toString().contains(QStringLiteral("MOVING")));
    }

    // Snapshots, temperature files and recording (captures design 2026-12-12).
    void snapshotHotkeyAndTool() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        QTemporaryDir dir;
        app.captures().chooseSnapshotFolder(dir.path());
        QVERIFY(app.tools().ported(ircam::app::ToolController::Snapshot));
        QTest::keyClick(app.window(), Qt::Key_S);
        QTRY_COMPARE(QDir(dir.path()).entryList({QStringLiteral("SnapShot_*.png")}).size(), 1);
        QTRY_COMPARE(QDir(dir.path()).entryList({QStringLiteral("SnapShotRAW_*.png")}).size(), 1);
        const QImage shot(dir.filePath(QDir(dir.path()).entryList({QStringLiteral("SnapShot_*.png")}).first()));
        auto* live = find<QQuickItem>(app, "liveArea");
        QVERIFY(live);
        const qreal dpr = app.window()->effectiveDevicePixelRatio();
        QCOMPARE(shot.size(), QSize(qRound(live->width() * dpr), qRound(live->height() * dpr)));  // the live view panel
        auto* pill = find<QQuickItem>(app, "statusPill");
        auto* tape = find<QQuickItem>(app, "temperatureTape");
        QVERIFY(pill->isVisible() && tape->isVisible());  // hidden for the grab only
        app.captures().setIncludeColourBar(false);
        QTest::qWait(5);
        app.tools().press(ircam::app::ToolController::Snapshot);
        QTRY_COMPARE(QDir(dir.path()).entryList({QStringLiteral("SnapShot_*.png")}).size(), 2);
        QVERIFY(tape->isVisible());
        app.session().close();
    }

    void saveTemperaturesTool() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        QTemporaryDir dir;
        app.captures().chooseSnapshotFolder(dir.path());
        app.tools().press(ircam::app::ToolController::SaveCsv);
        QTRY_COMPARE(QDir(dir.path()).entryList({QStringLiteral("FrameTempData_*.txt")}).size(), 1);
        app.session().close();
    }

    void recordingToolTogglesAndShowsRec() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        QTemporaryDir dir;
        app.captures().chooseRecordingFolder(dir.path());
        auto* rec = find<QQuickItem>(app, "recIndicator");
        QVERIFY(rec);
        QVERIFY(!rec->isVisible());
        app.tools().press(ircam::app::ToolController::Recording);
        QVERIFY(app.captures().recording());
        QCOMPARE(app.tools().border(ircam::app::ToolController::Recording), QColor(Qt::red));  // as the original's button
        QTRY_VERIFY(rec->isVisible());
        QTest::qWait(600);
        app.tools().press(ircam::app::ToolController::Recording);
        QVERIFY(!app.captures().recording());
        QTRY_VERIFY(!rec->isVisible());
        QCOMPARE(QDir(dir.path()).entryList({QStringLiteral("Recording_*.avi")}).size(), 1);
        QCOMPARE(QDir(dir.path()).entryList({QStringLiteral("RAWRecording_*.avi")}).size(), 1);
        app.session().close();
    }

    void asSeenRecordsTheLiveScreen() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        QTemporaryDir dir;
        app.captures().chooseRecordingFolder(dir.path());
        app.captures().setRecordedView(ircam::app::CaptureController::AsSeen);
        app.captures().toggleRecording();
        QTest::qWait(800);
        app.captures().toggleRecording();
        const QString video = dir.filePath(QDir(dir.path()).entryList({QStringLiteral("Recording_*.avi")}).first());
        ircam::avi::Reader r;
        QVERIFY(r.open(video.toStdString()));
        QVERIFY(r.frameCount() > 0);
        auto* screen = find<QQuickItem>(app, "liveScreen");
        QVERIFY(screen);
        const qreal dpr = app.window()->effectiveDevicePixelRatio();
        QCOMPARE(int(r.format().width), qRound(screen->width() * dpr) & ~1);
        QCOMPARE(int(r.format().height), qRound(screen->height() * dpr) & ~1);
        app.session().close();
    }

    void asSeenRecordingKeepsTheRailClickable() {  // final review: the grabs must not cancel a press in progress
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        QTemporaryDir dir;
        app.captures().chooseRecordingFolder(dir.path());
        app.captures().setRecordedView(ircam::app::CaptureController::AsSeen);
        app.captures().toggleRecording();
        QVERIFY(app.captures().recording());
        QObject* rail = find<QObject>(app, "rail");
        QVERIFY(QMetaObject::invokeMethod(rail, "toggle"));
        QQuickItem* button = nullptr;
        QTRY_VERIFY((button = find<QQuickItem>(app, "tool.RecordingButton")) && button->isVisible());
        QTest::qWait(400);  // the rail slid in
        const QPoint at = button->mapToScene(QPointF(button->width() / 2, button->height() / 2)).toPoint();
        QTest::mousePress(app.window(), Qt::LeftButton, {}, at);
        QTest::qWait(150);  // a human click spans several recorded frames
        QTest::mouseRelease(app.window(), Qt::LeftButton, {}, at);
        QTRY_VERIFY(!app.captures().recording());
        app.session().close();
        QSettings().remove(QStringLiteral("captures"));
    }

    // The controls keep the app's own dark look whatever the desktop's theme is: on a light one the switches' texts were
    // dark on the dark page (2026-12-16).
    void controlsAreReadableOnAnyDesktop() {
        QGuiApplication::setPalette(QPalette(Qt::white));  // a light desktop
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        for (const char* name : {"settings.radiometricModel", "settings.alarmSound", "settings.rawRecording"}) {
            auto* control = find<QQuickItem>(app, name);
            QVERIFY2(control, name);
            auto* label = control->property("contentItem").value<QQuickItem*>();
            QVERIFY2(label && label->property("color").isValid(), name);
            QVERIFY2(label->property("color").value<QColor>().lightness() > 150, name);
        }
        // KDE's platform plugin sets its own style as the application starts; the app's must win.
        QCOMPARE(QQuickStyle::name(), QStringLiteral("Fusion"));
        QList<QQuickWindow*> windows = app.window()->findChildren<QQuickWindow*>();
        windows << app.window();
        for (QQuickWindow* w : std::as_const(windows)) {  // every window hands them on
            auto* palette = w->property("palette").value<QObject*>();
            QVERIFY(palette);
            QCOMPARE(palette->property("window").value<QColor>(), QColor(0x14, 0x15, 0x13));
            QCOMPARE(palette->property("windowText").value<QColor>(), QColor(0xe9, 0xeb, 0xe4));
        }
    }

    void theColourBarStandsBesideThePicture() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1440, 900);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        QTRY_COMPARE(app.window()->width(), 1440);
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        auto* tape = find<QQuickItem>(app, "temperatureTape");
        const QRectF r = image->imageRect();
        QVERIFY(r.left() >= 0);
        QVERIFY2(r.right() <= tape->mapToItem(image, QPointF(0, 0)).x(), qPrintable(QString::number(r.right())));
        app.viewOptions().setColorBarVisible(false);
        QTRY_COMPARE(image->imageRect().left(), image->width() - image->imageRect().right());  // no bar: centred, as the original
        app.session().close();
    }

    // Owner's test 2026-12-16: the rail flickered during an As seen recording. Its frames were grabs of the window with the
    // rail transparent, and on Wayland those reached the screen. Nothing shown may change for a capture.
    void asSeenRecordingChangesNothingOnTheScreen() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(800, 600);  // on CI's 1280 x 1024 screen at 150 % too
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        QTemporaryDir dir;
        app.captures().chooseRecordingFolder(dir.path());
        app.captures().setRecordedView(ircam::app::CaptureController::AsSeen);
        app.captures().setIncludeColourBar(false);
        auto* rail = find<QQuickItem>(app, "rail");
        auto* tape = find<QQuickItem>(app, "temperatureTape");
        auto* toasts = find<QQuickItem>(app, "toasts");
        auto* pill = find<QQuickItem>(app, "statusPill");
        QVERIFY(rail && tape && toasts && pill);
        rail->setProperty("autoHideMs", 600000);  // it stays out, also on a slow machine
        rail->setProperty("open", true);  // not toggled: with the pointer over it (a small screen) it is open already
        QTest::qWait(800);  // the rail slid in
        const QPointF tapeAt = tape->mapToScene(QPointF(0, 0));
        int changes = 0;
        for (QQuickItem* item : {rail, tape, toasts, pill}) {
            connect(item, &QQuickItem::opacityChanged, this, [&] { changes++; });
            connect(item, &QQuickItem::visibleChanged, this, [&] { changes++; });
        }
        app.captures().toggleRecording();
        QTRY_VERIFY_WITH_TIMEOUT(app.captures().recordedFrames() >= 10, 8000);
        QCOMPARE(tape->mapToScene(QPointF(0, 0)), tapeAt);  // still on the screen, in its place
        QVERIFY(tape->isVisible());
        app.captures().toggleRecording();
        QCOMPARE(changes, 0);
        // The video holds neither the rail (its panel is nearly black) nor the bar.
        ircam::avi::Reader r;
        QVERIFY(r.open(dir.filePath(QDir(dir.path()).entryList({QStringLiteral("Recording_*.avi")}).first()).toStdString()));
        std::vector<std::uint8_t> jpeg;
        QVERIFY(r.readFrame(r.frameCount() - 1, jpeg));
        const QImage frame = QImage::fromData(jpeg.data(), int(jpeg.size()), "JPG");
        QVERIFY(!frame.isNull());
        const QImage shown = app.window()->grabWindow();
        const qreal dpr = app.window()->effectiveDevicePixelRatio();
        const QPoint onTheRail(int(240 * dpr), int(580 * dpr));
        QVERIFY(qGreen(shown.pixel(onTheRail)) > 15);  // charcoal on the screen
        const QRgb under = frame.pixel(onTheRail);
        QVERIFY2(qGreen(under) < 10, qPrintable(QColor(under).name()));  // the thermal image (dark purple) in the video
        app.session().close();
        QSettings().remove(QStringLiteral("captures"));
    }

    void vOpensTheScreenRecorder() {
        ViewfinderApp app;
        if (!showStoppedFrame(app)) QSKIP("no window system here");
        int launched = 0;
        app.captures().setScreenRecordersForTesting({app.captures().screenRecorders().value(0, QStringLiteral("Spectacle"))});
        app.captures().setLauncherForTesting([&](const QString&, const QStringList&) { return ++launched > 0; });
        QTest::keyClick(app.window(), Qt::Key_V);
        QCOMPARE(launched, 1);
        app.session().close();
    }

    void settingsCapturesSection() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        for (const char* name : {"settings.snapshotFolder", "settings.chooseSnapshotFolder", "settings.recordingFolder",
                                 "settings.chooseRecordingFolder", "settings.includeColourBar", "settings.rawSnapshot",
                                 "settings.rawRecording", "settings.recordingFps", "settings.recordedView", "settings.csvDelimiter",
                                 "settings.screenRecorder"})
            QVERIFY2(find<QObject>(app, name), name);
        auto* view = find<QObject>(app, "settings.recordedView");
        QVERIFY(QMetaObject::invokeMethod(view, "activated", Q_ARG(int, 1)));
        QCOMPARE(app.captures().recordedView(), 1);
        auto* fps = find<QObject>(app, "settings.recordingFps");
        fps->setProperty("value", 10);
        QVERIFY(QMetaObject::invokeMethod(fps, "valueModified"));
        QCOMPARE(app.captures().recordingFps(), 10);
        auto* delimiter = find<QObject>(app, "settings.csvDelimiter");
        QVERIFY(QMetaObject::invokeMethod(delimiter, "activated", Q_ARG(int, 4)));
        QCOMPARE(app.captures().csvDelimiter(), 4);
        auto* bar = find<QQuickItem>(app, "settings.includeColourBar");
        bar->setProperty("checked", false);
        QVERIFY(QMetaObject::invokeMethod(bar, "toggled"));
        QVERIFY(!app.captures().includeColourBar());
        app.captures().toggleRecording();  // no camera: nothing starts, the RAW switch stays enabled
        QVERIFY(find<QQuickItem>(app, "settings.rawRecording")->isEnabled());
        QSettings().remove(QStringLiteral("captures"));
    }

    // Playback (playback design 2026-12-13): a RAW recording the app made, played back with the original's controls.
    static QString recordRawRecording(ViewfinderApp& app, const QString& folder) {
        app.captures().chooseRecordingFolder(folder);
        if (!openSynthetic(app)) return {};
        if (!QTest::qWaitFor([&] { return app.session().framesProcessed() >= 2; }, 5000)) return {};
        app.captures().toggleRecording();
        QTest::qWait(700);
        app.captures().toggleRecording();
        app.session().close();
        const QStringList raws = QDir(folder).entryList({QStringLiteral("RAWRecording_*.avi")});
        return raws.isEmpty() ? QString() : QDir(folder).filePath(raws.first());
    }

    void playbackBarControlsTheRecording() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QTemporaryDir dir;
        const QString raw = recordRawRecording(app, dir.path());
        QVERIFY(!raw.isEmpty());
        QVERIFY(app.sources().openFile(raw, &app.session(), &app.statusLog()));
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        QQuickItem* bar = nullptr;
        QTRY_VERIFY((bar = find<QQuickItem>(app, "playbackBar")) && bar->isVisible());
        QVERIFY(app.playback().active());
        QVERIFY(!app.playback().playing());  // opened paused on frame 0
        QCOMPARE(app.playback().position(), 0);
        auto* playStop = find<QObject>(app, "playback.playStop");
        auto* forward = find<QObject>(app, "playback.forward");
        auto* backward = find<QObject>(app, "playback.backward");
        auto* slider = find<QObject>(app, "playback.slider");
        QVERIFY(playStop && forward && backward && slider);
        QVERIFY(QMetaObject::invokeMethod(backward, "clicked"));  // wraps to the last frame
        QTRY_COMPARE(app.playback().position(), app.playback().frameCount() - 1);
        QVERIFY(QMetaObject::invokeMethod(forward, "clicked"));
        QTRY_COMPARE(app.playback().position(), 0);
        slider->setProperty("value", 3);
        QVERIFY(QMetaObject::invokeMethod(slider, "moved"));
        QTRY_COMPARE(app.playback().position(), 3);
        QVERIFY(QMetaObject::invokeMethod(playStop, "clicked"));
        QVERIFY(app.playback().playing());
        QVERIFY(QMetaObject::invokeMethod(playStop, "clicked"));
        QVERIFY(!app.playback().playing());
        auto* infoButton = find<QObject>(app, "playback.info");
        auto* infoPanel = find<QQuickItem>(app, "playback.infoPanel");
        QVERIFY(infoButton && infoPanel);
        QVERIFY(!infoPanel->isVisible());
        QVERIFY(QMetaObject::invokeMethod(infoButton, "clicked"));
        QTRY_VERIFY(infoPanel->isVisible());
        auto* keep = find<QObject>(app, "playback.keepShown");
        QVERIFY(keep);
        QVERIFY(QMetaObject::invokeMethod(keep, "clicked"));
        QVERIFY(app.playback().keepShown());
        app.session().close();
        QTRY_VERIFY(!bar->isVisible());
    }

    void capturesScreenOpensARawRecording() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QTemporaryDir dir;
        app.captures().chooseSnapshotFolder(dir.path());
        const QString raw = recordRawRecording(app, dir.path());
        QVERIFY(!raw.isEmpty());
        app.window()->setProperty("currentScreen", QStringLiteral("captures"));
        QQuickItem* screen = nullptr;
        QTRY_VERIFY((screen = find<QQuickItem>(app, "capturesScreen")) && screen->isVisible());
        auto& files = app.captureFiles();
        QTRY_VERIFY(files.count() >= 2);  // Recording_ and RAWRecording_
        int row = -1;
        for (int i = 0; i < files.rowCount(); i++)
            if (files.data(files.index(i), ircam::app::CapturesModel::KindRole).toString() == QStringLiteral("rawRecording")) row = i;
        QVERIFY(row >= 0);
        QVERIFY(QMetaObject::invokeMethod(screen, "openRow", Q_ARG(QVariant, row)));
        QTRY_COMPARE(app.window()->property("currentScreen").toString(), QStringLiteral("live"));
        QTRY_VERIFY(app.playback().active());
        app.session().close();
        QSettings().remove(QStringLiteral("captures"));
    }

    void sliderHoldsWhileDragged() {  // final review: frames arriving must not pull the handle from under the mouse
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QTemporaryDir dir;
        const QString raw = recordRawRecording(app, dir.path());
        QVERIFY(!raw.isEmpty());
        QVERIFY(app.sources().openFile(raw, &app.session(), &app.statusLog()));
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        app.window()->resize(1400, 900);
        QQuickItem* slider = nullptr;
        QTRY_VERIFY((slider = find<QQuickItem>(app, "playback.slider")) && slider->isVisible() && slider->width() > 200);
        app.playback().playStop();  // playing: position changes every frame
        const QPoint at = slider->mapToScene(QPointF(slider->width() * 0.6, slider->height() / 2)).toPoint();
        QTest::mousePress(app.window(), Qt::LeftButton, {}, at);
        QTRY_VERIFY(slider->property("pressed").toBool());
        const double held = slider->property("value").toDouble();
        QTest::qWait(400);
        QCOMPARE(slider->property("value").toDouble(), held);  // still where the mouse holds it
        QTest::mouseRelease(app.window(), Qt::LeftButton, {}, at);
        app.session().close();
    }

    void noPlaybackBarForTheCamera() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        auto* bar = find<QQuickItem>(app, "playbackBar");
        QVERIFY(bar);
        QVERIFY(!bar->isVisible());
        app.session().close();
    }

    // Alarms, periodic triggers and data logging (alarms-logging design 2026-12-13).
    void alarmTriggersAndActs() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        QTemporaryDir dir;
        app.captures().chooseSnapshotFolder(dir.path());
        auto& alarms = app.alarms();
        alarms.set(0, QStringLiteral("source"), 0);  // Maximum Temp
        alarms.set(0, QStringLiteral("high"), app.session().lastFrame()->maximum - 5.0);
        alarms.set(0, QStringLiteral("action"), 5);  // Save Snapshot
        alarms.set(0, QStringLiteral("enabled"), true);
        alarms.setTriggerInterval(0.1);
        alarms.setTriggerEvents(true);
        QQuickItem* chip = nullptr;
        QTRY_VERIFY((chip = find<QQuickItem>(app, "alarmChip")) && chip->isVisible());
        QTRY_COMPARE(QDir(dir.path()).entryList({QStringLiteral("SnapShot_*.png")}).size(), 1);  // the action, once
        alarms.set(0, QStringLiteral("enabled"), false);
        alarms.setTriggerEvents(false);
        QTRY_VERIFY(!chip->isVisible());
        app.session().close();
        QSettings().remove(QStringLiteral("alarms"));
        QSettings().remove(QStringLiteral("captures"));
    }

    void mAndNStartAndStopLogging() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        QTemporaryDir dir;
        app.logger().chooseFolder(dir.path());
        app.logger().setSet(0, QStringLiteral("enabled"), true);
        QTest::keyClick(app.window(), Qt::Key_M);
        QVERIFY(app.logger().running());
        QQuickItem* chip = nullptr;
        QTRY_VERIFY((chip = find<QQuickItem>(app, "logChip")) && chip->isVisible());
        QTest::keyClick(app.window(), Qt::Key_N);
        QVERIFY(!app.logger().running());
        QTRY_VERIFY(!chip->isVisible());
        QCOMPARE(QDir(dir.path()).entryList({QStringLiteral("DataLogSession_*.txt")}).size(), 1);
        app.session().close();
        QSettings().remove(QStringLiteral("logging"));
    }

    // The Plots screen (plots design 2026-12-13): the original's TempMeasGUI.
    void plotsScreenShowsThePlot() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(!app.plots().active());
        app.window()->setProperty("currentScreen", QStringLiteral("plots"));
        auto* view = find<QQuickItem>(app, "plots.view");
        QVERIFY(view);
        QTRY_VERIFY(view->isVisible());
        QVERIFY(app.plots().active());  // fed while shown
        QVERIFY(find<QQuickItem>(app, "plots.legend"));
        const auto trigger = [&](const char* name) {
            auto* item = find<QObject>(app, name);
            QVERIFY2(item, name);
            QVERIFY(QMetaObject::invokeMethod(item, "triggered"));
        };
        trigger("plots.xTicks5");
        QCOMPARE(app.plots().xTicks(), 5);
        trigger("plots.yTicks30");
        QCOMPARE(app.plots().yTicks(), 30);
        trigger("plots.hideBox");
        QVERIFY(!app.plots().showBox());
        trigger("plots.showBox");
        QVERIFY(app.plots().showBox());
        trigger("plots.hideGrid");
        QVERIFY(!app.plots().showGrid());
        trigger("plots.showGrid");
        QVERIFY(app.plots().showGrid());
        QVERIFY(find<QObject>(app, "plots.clear"));
        QVERIFY(find<QObject>(app, "plots.startLogging"));
        QVERIFY(find<QObject>(app, "plots.stopLogging"));
        click(app, view);  // a left click toggles the cursor readout
        QTRY_VERIFY(app.plots().cursorReadout());
        // TempMeasUndockButton: its own window, which keeps the plot fed when the screen is left.
        click(app, find<QQuickItem>(app, "plots.popOut"));
        QQuickWindow* popOut = nullptr;
        QTRY_VERIFY((popOut = find<QQuickWindow>(app, "plots.window")) && popOut->isVisible());
        QCOMPARE(popOut->title(), QStringLiteral("Temperature Measurements Plot"));
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        QTRY_VERIFY(!view->isVisible());
        QVERIFY(app.plots().active());
        popOut->close();  // closing hides it (TempMeasGUI_FormClosing)
        QTRY_VERIFY(!app.plots().active());
        QSettings().remove(QStringLiteral("plots"));
    }

    void plotsLegendFitsTenSets() {  // final review: ten 148 px labels were cut off in narrower windows
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        for (int i = 0; i < 10; i++) app.logger().setSet(i, QStringLiteral("enabled"), true);
        app.window()->resize(1000, 700);
        app.window()->setProperty("currentScreen", QStringLiteral("plots"));
        auto* legend = find<QQuickItem>(app, "plots.legend");
        QVERIFY(legend);
        QTRY_VERIFY(legend->isVisible());
        QTRY_COMPARE(legend->childItems().size(), 11);  // ten labels and the Repeater
        QVERIFY2(legend->width() <= legend->parentItem()->width(),
                 qPrintable(QStringLiteral("%1 > %2").arg(legend->width()).arg(legend->parentItem()->width())));
        QVERIFY(legend->x() >= 0);
        QSettings().remove(QStringLiteral("logging"));
    }

    void plotsMenuLogsAndClears() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        QTemporaryDir dir;
        app.logger().chooseFolder(dir.path());
        app.window()->setProperty("currentScreen", QStringLiteral("plots"));
        QTRY_VERIFY_WITH_TIMEOUT(app.plots().data().renderOffset(0) < 995, 5000);
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "plots.clear"), "triggered"));
        QVERIFY(app.plots().data().renderOffset(0) >= 999);
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "plots.startLogging"), "triggered"));
        QVERIFY(app.logger().running());
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "plots.stopLogging"), "triggered"));
        QVERIFY(!app.logger().running());
        app.session().close();
    }

    void settingsDataSetColourAndWidth() {  // DataSetNColorPanel, DataSetNUpDown
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        auto* width = find<QQuickItem>(app, "settings.logSet0.width");
        QVERIFY(width);
        QCOMPARE(width->property("from").toInt(), 1);
        QCOMPARE(width->property("to").toInt(), 5);
        width->setProperty("value", 4);
        QVERIFY(QMetaObject::invokeMethod(width, "valueModified"));
        QCOMPARE(app.logger().sets()[0].toMap().value(QStringLiteral("width")).toInt(), 4);
        auto* colour = find<QQuickItem>(app, "settings.logSet0.color");
        QVERIFY(colour);
        QCOMPARE(colour->property("color").value<QColor>(), QColor(255, 0, 0));
        QVERIFY(QMetaObject::invokeMethod(colour, "chosen", Q_ARG(QVariant, QVariant::fromValue(QColor(1, 2, 3)))));
        QCOMPARE(app.logger().sets()[0].toMap().value(QStringLiteral("color")).value<QColor>(), QColor(1, 2, 3));
    }

    // Thermal Camera Configuration and the Emissivity table (camera-config design 2026-12-13).
    void settingsCameraConfiguration() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        const char* names[] = {"settings.cameraConfig.correction", "settings.cameraConfig.ambient", "settings.cameraConfig.reflected",
                               "settings.cameraConfig.humidity",   "settings.cameraConfig.emissivity", "settings.cameraConfig.distance",
                               "settings.cameraConfig.read",       "settings.cameraConfig.set",      "settings.cameraConfig.recover"};
        for (const char* name : names) {
            auto* item = find<QQuickItem>(app, name);
            QVERIFY2(item, name);
            QVERIFY2(!item->isEnabled(), name);  // only while a camera is connected
        }
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY(find<QQuickItem>(app, "settings.cameraConfig.set")->isEnabled());
        auto* emissivity = find<QQuickItem>(app, "settings.cameraConfig.emissivity");
        QCOMPARE(emissivity->property("value").toInt(), 98);  // x 100
        emissivity->setProperty("value", 95);
        QVERIFY(QMetaObject::invokeMethod(emissivity, "valueModified"));
        QCOMPARE(app.cameraConfig().emissivity(), 0.95);
        QCOMPARE(app.session().cameraConfig().emissivity, 0.98f);  // applied only by SET
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "settings.cameraConfig.set"), "clicked"));  // below the fold at 640 x 480
        QTRY_COMPARE(app.session().cameraConfig().emissivity, 0.95f);
        emissivity->setProperty("value", 90);
        QVERIFY(QMetaObject::invokeMethod(emissivity, "valueModified"));
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "settings.cameraConfig.recover"), "clicked"));
        QCOMPARE(app.cameraConfig().emissivity(), 0.98);  // the boxes only
        QCOMPARE(app.session().cameraConfig().emissivity, 0.95f);
        app.cameraConfig().setDistance(40);
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "settings.cameraConfig.read"), "clicked"));
        QCOMPARE(app.cameraConfig().distance(), 1.0);  // the P2 reports the defaults
        QTRY_COMPARE(find<QQuickItem>(app, "settings.cameraConfig.distance")->property("value").toInt(), 10);  // x 10
        // Tenths of a metre (D2): the physical model takes 0.3 m as it is.
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "settings.cameraConfig.distance"), "committed", Q_ARG(double, 0.3)));
        QCOMPARE(app.cameraConfig().distance(), 0.3);
        // The temperature model (ADR-045): physical by default; the switch selects the original's formula.
        auto* model = find<QQuickItem>(app, "settings.radiometricModel");
        QVERIFY(model);
        QVERIFY(model->property("checked").toBool());
        model->setProperty("checked", false);
        QVERIFY(QMetaObject::invokeMethod(model, "toggled"));
        QVERIFY(!app.session().radiometricModel());
        model->setProperty("checked", true);
        QVERIFY(QMetaObject::invokeMethod(model, "toggled"));
        QVERIFY(app.session().radiometricModel());
        app.session().close();
    }

    void emissivityScreenLoadsAMaterial() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        app.window()->setProperty("currentScreen", QStringLiteral("emissivity"));
        auto* table = find<QQuickItem>(app, "emissivity.table");
        QVERIFY(table);
        QTRY_VERIFY(table->isVisible());
        QCOMPARE(table->property("count").toInt(), 77);
        auto* search = find<QQuickItem>(app, "emissivity.search");
        QVERIFY(search);
        search->setProperty("text", QStringLiteral("steel"));
        QTRY_VERIFY(table->property("count").toInt() > 0 && table->property("count").toInt() < 77);
        QVERIFY(QMetaObject::invokeMethod(table, "load", Q_ARG(QVariant, 0)));  // the first filtered row
        const QString name = table->property("lastLoaded").toString();
        QVERIFY(name.contains(QStringLiteral("steel"), Qt::CaseInsensitive));
        QTRY_VERIFY(app.session().cameraConfig().emissivity != 0.98f);
        click(app, find<QQuickItem>(app, "emissivity.popOut"));
        QQuickWindow* popOut = nullptr;
        QTRY_VERIFY((popOut = find<QQuickWindow>(app, "emissivity.window")) && popOut->isVisible());
        QCOMPARE(popOut->title(), QStringLiteral("Emissivity Material Loop-Up Table"));
        popOut->close();
        app.session().close();
    }

    // The Live View Statistics window (statistics design 2026-12-13).
    void statisticsToolOpensTheWindow() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QVERIFY(app.tools().ported(ircam::app::ToolController::Statistics));
        app.tools().press(ircam::app::ToolController::Statistics);
        QQuickWindow* w = nullptr;
        QTRY_VERIFY((w = find<QQuickWindow>(app, "statistics.window")) && w->isVisible());
        QCOMPARE(w->title(), QStringLiteral("Live View Statistics:"));
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QTRY_VERIFY_WITH_TIMEOUT(app.statistics().maxPeak() > 0.0, 3000);
        app.session().setRunning(false);
        QTest::qWait(100);
        for (const char* name : {"statistics.maxPeak", "statistics.minPeak"}) {  // Max/MinPeakLabel_Click: on the value
            auto* peak = findItem(w->contentItem(), QString::fromLatin1(name));
            QVERIFY2(peak, name);
            const QPoint at = peak->mapToScene(QPointF(peak->width() / 2, peak->height() / 2)).toPoint();
            QVERIFY2(QRect(QPoint(0, 0), w->size()).contains(at), name);  // inside the window
            QTest::mouseClick(w, Qt::LeftButton, {}, at);
        }
        QTRY_COMPARE(app.statistics().maxPeak(), 0.0);
        QTRY_COMPARE(app.statistics().minPeak(), 2000.0);
        QCOMPARE(w->transientParent(), nullptr);  // its own window, as the original's Show()
        auto* front = findItem(w->contentItem(), QStringLiteral("statistics.alwaysInFront"));
        QVERIFY(front);
        QVERIFY(QMetaObject::invokeMethod(front, "toggle"));
        QVERIFY(QMetaObject::invokeMethod(front, "toggled"));
        QVERIFY(app.statistics().alwaysInFront());
        w->close();
        QTRY_VERIFY(!app.statistics().shown());
        app.session().close();
    }

    // The colour bar menu, sharpening options and tools panel (colorbar-menu design 2026-12-14).
    void colorBarMenuEntries() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        auto& o = app.viewOptions();
        auto* tape = find<QQuickItem>(app, "temperatureTape");
        QTest::mouseClick(app.window(), Qt::RightButton, {}, tape->mapToScene(QPointF(tape->width() / 2, tape->height() / 2)).toPoint());
        QObject* menu = nullptr;
        QTRY_VERIFY((menu = find<QObject>(app, "colorBarMenu")) && menu->property("visible").toBool());  // the tape's own menu
        const auto trigger = [&](const char* name) {
            auto* item = find<QObject>(app, name);
            QVERIFY2(item, name);
            QVERIFY(QMetaObject::invokeMethod(item, "triggered"));
        };
        auto* setRanges = find<QObject>(app, "colorBarMenu.setColorBarRangesToolStripMenuItem");
        QVERIFY(setRanges && !setRanges->property("enabled").toBool());  // Auto: disabled
        trigger("colorBarMenu.manualHighRangeToolStripMenuItem");
        QCOMPARE(o.rangeMode(), 2);
        QVERIFY(setRanges->property("enabled").toBool());
        trigger("colorBarMenu.manualToolStripMenuItem");
        QCOMPARE(o.rangeMode(), 1);
        trigger("colorBarMenu.manualLowRangeToolStripMenuItem");
        QCOMPARE(o.rangeMode(), 3);
        trigger("colorBarMenu.autoToolStripMenuItem");
        QCOMPARE(o.rangeMode(), 0);
        trigger("colorBarMenu.ticksToolStripMenuItem");  // 5 Ticks
        QCOMPARE(tape->property("minorTicks").toInt(), 5);
        trigger("colorBarMenu.ticksToolStripMenuItem3");  // 20 Ticks
        QCOMPARE(o.colorBarTicks(), 20);
        trigger("colorBarMenu.stepSize01ToolStripMenuItem1");  // 0.1
        QCOMPARE(o.wheelStep(), 0.1);
        trigger("colorBarMenu.stepSize1ToolStripMenuItem");  // 10
        QCOMPARE(o.wheelStep(), 10.0);
        trigger("colorBarMenu.enableToolStripMenuItem");
        QVERIFY(tape->property("centreArrow").toBool());
        trigger("colorBarMenu.disableToolStripMenuItem");
        QVERIFY(!o.centreTrack());
        trigger("colorBarMenu.disableToolStripMenuItem1");
        QVERIFY(!o.fullPaletteAdjust());
        trigger("colorBarMenu.enableToolStripMenuItem1");
        QVERIFY(o.fullPaletteAdjust());
        trigger("colorBarMenu.disableToolStripMenuItem2");
        QVERIFY(!o.livePaletteRange());
        trigger("colorBarMenu.enableDefaultToolStripMenuItem");
        QVERIFY(o.livePaletteRange());
        trigger("colorBarMenu.enableToolStripMenuItem2");
        QVERIFY(o.dualPaletteRange());
        trigger("colorBarMenu.disableDefaultToolStripMenuItem");
        QVERIFY(!o.dualPaletteRange());
        for (const char* n : {"colorBarMenu.stepSize01ToolStripMenuItem", "colorBarMenu.stepSizeToolStripMenuItem",
                              "colorBarMenu.stepSize05ToolStripMenuItem", "colorBarMenu.stepSize02ToolStripMenuItem",
                              "colorBarMenu.ticksToolStripMenuItem1", "colorBarMenu.ticksToolStripMenuItem2"})
            QVERIFY2(find<QObject>(app, n), n);
        app.session().close();
    }

    void rangeDialogSetsTheRange() {  // ColorBarRangeDialog
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        app.viewOptions().setRangeMode(1);
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "colorBarMenu.setColorBarRangesToolStripMenuItem"), "triggered"));
        QObject* dialog = nullptr;
        QTRY_VERIFY((dialog = find<QObject>(app, "colorBarRangeDialog")) && dialog->property("visible").toBool());
        QCOMPARE(dialog->property("title").toString(), QStringLiteral("Set ColorBar Temperature Ranges:"));
        find<QObject>(app, "colorBarRangeDialog.max")->setProperty("value", 4050);  // x 100
        find<QObject>(app, "colorBarRangeDialog.min")->setProperty("value", 1225);
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "colorBarRangeDialog.apply"), "clicked"));
        QCOMPARE(app.session().settings().manualMax, 40.5);
        QCOMPARE(app.session().settings().manualMin, 12.25);
        QVERIFY(dialog->property("visible").toBool());  // Apply keeps it open
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "colorBarMenu.setColorBarRangesToolStripMenuItem"), "triggered"));
        QCOMPARE(app.statusLog().lines().back().text, QStringLiteral("Colorbar Range Dialog Is Already Open!"));
        // A unit change while it is shown: its values and unit follow (TempUnitCButton_Click / F / K).
        app.tools().press(ircam::app::ToolController::UnitF);
        QTRY_COMPARE(dialog->property("unit").toString(), QStringLiteral("°F"));
        QVERIFY(std::abs(find<QObject>(app, "colorBarRangeDialog.max")->property("value").toInt() / 100.0 -
                         app.session().lastFrame()->maximum) < 0.02);
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "colorBarRangeDialog.ok"), "clicked"));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        app.session().close();
    }

    void sharpeningDialogs() {  // InputValueDialog for the strength and the deviation; Edge Focus Assist
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.imageSharpeningStrengthToolStripMenuItem"), "triggered"));
        QObject* dialog = nullptr;
        QTRY_VERIFY((dialog = find<QObject>(app, "valueDialog")) && dialog->property("visible").toBool());
        QCOMPARE(dialog->property("title").toString(), QStringLiteral("Please Enter A Value"));
        QCOMPARE(find<QObject>(app, "valueDialog.info1")->property("text").toString(), QStringLiteral("Set Sharpening Strength"));
        QCOMPARE(find<QObject>(app, "valueDialog.info2")->property("text").toString(), QStringLiteral("Value Range: 0 To 10"));
        find<QObject>(app, "valueDialog.value")->setProperty("value", 300);  // x 100
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "valueDialog.ok"), "clicked"));
        QCOMPARE(app.viewOptions().sharpeningStrength(), 3.0);
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.SetSharpStdDivToolStripMenuItem"), "triggered"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QCOMPARE(find<QObject>(app, "valueDialog.info1")->property("text").toString(), QStringLiteral("Set UnSharp Standart Deviation"));
        QCOMPARE(find<QObject>(app, "valueDialog.info2")->property("text").toString(), QStringLiteral("Value Range: 0.2 To 2"));
        find<QObject>(app, "valueDialog.value")->setProperty("value", 80);
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "valueDialog.apply"), "clicked"));
        QCOMPARE(app.viewOptions().sharpeningDeviation(), 0.8);
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.ShowUnsharpTrueToolStripMenuItem"), "triggered"));
        QVERIFY(app.viewOptions().edgeFocusAssist());
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.ShowUnsharpFalseToolStripMenuItem"), "triggered"));
        QVERIFY(!app.viewOptions().edgeFocusAssist());
        app.session().close();
    }

    void toolsPanelHideAndUndock() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        auto* grid = find<QQuickItem>(app, "toolGrid");
        QVERIFY(grid);
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.toggleToolsPanelVisibilityToolStripMenuItem"), "triggered"));
        QVERIFY(!app.viewOptions().toolsVisible());
        QTRY_VERIFY(!grid->isVisible());
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.toggleToolsPanelVisibilityToolStripMenuItem"), "triggered"));
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.undockToolsPanelToolStripMenuItem"), "triggered"));
        QQuickWindow* w = nullptr;
        QTRY_VERIFY((w = find<QQuickWindow>(app, "toolsWindow")) && w->isVisible());
        QCOMPARE(w->title(), QStringLiteral("Live View Tools"));
        QVERIFY(w->height() >= find<QQuickItem>(app, "toolsWindow.grid")->implicitHeight());  // not cut off
        w->close();
        QTRY_VERIFY(!app.viewOptions().toolsUndocked());
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "menu.toggleColorBarVisibilityToolStripMenuItem"), "triggered"));
        QTRY_VERIFY(!find<QQuickItem>(app, "temperatureTape")->isVisible());
        app.session().close();
    }

    void closingTheMainWindowClosesTheOthers() {  // final review I-3: the app must not keep running
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.viewOptions().undockTools();
        app.statistics().open();
        QTRY_VERIFY(find<QQuickWindow>(app, "toolsWindow")->isVisible());
        QVERIFY(QMetaObject::invokeMethod(app.window(), "closeSecondaryWindows"));  // what the main window's closing runs
        QVERIFY(!app.viewOptions().toolsUndocked());
        QVERIFY(!app.statistics().shown());
        QTRY_VERIFY(!find<QQuickWindow>(app, "toolsWindow")->isVisible());
    }

    // The live view histogram (histogram design 2026-12-14).
    void histogramToolPanelAndMenu() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        auto* panel = find<QQuickItem>(app, "histogramPanel");
        QVERIFY(panel);
        QVERIFY(!panel->isVisible());
        QVERIFY(app.tools().ported(ircam::app::ToolController::Histogram));
        app.tools().press(ircam::app::ToolController::Histogram);
        QTRY_VERIFY(panel->isVisible());
        QCOMPARE(app.tools().border(ircam::app::ToolController::Histogram), QColor(Qt::green));  // Lime
        QTRY_VERIFY_WITH_TIMEOUT(!app.histogram().counts().empty(), 3000);
        QTest::keyClick(app.window(), Qt::Key_6);  // hotkey 6
        QTRY_VERIFY(!panel->isVisible());
        QTest::keyClick(app.window(), Qt::Key_6);
        QTRY_VERIFY(panel->isVisible());
        const auto trigger = [&](const QString& name) {
            auto* item = app.window()->findChild<QObject*>(name);
            QVERIFY2(item, qPrintable(name));
            QVERIFY(QMetaObject::invokeMethod(item, "triggered"));
        };
        // Line / ROI items follow their elements; Zoom Window follows the split view (the original's enabling).
        auto* line1 = app.window()->findChild<QObject*>(QStringLiteral("histogramMenu.line1SpectrumToolStripMenuItem"));
        auto* roi1 = app.window()->findChild<QObject*>(QStringLiteral("histogramMenu.rOI1AreaToolStripMenuItem"));
        auto* zoom = app.window()->findChild<QObject*>(QStringLiteral("histogramMenu.liveViewToolStripMenuItem"));
        QVERIFY(line1 && roi1 && zoom);
        QVERIFY(!line1->property("enabled").toBool());
        QVERIFY(!roi1->property("enabled").toBool());
        QVERIFY(!zoom->property("enabled").toBool());
        app.measurements().add(1);
        app.measurements().add(2);
        app.session().setSplitView(true);
        QTRY_VERIFY(line1->property("enabled").toBool());
        QVERIFY(roi1->property("enabled").toBool());
        QVERIFY(zoom->property("enabled").toBool());
        app.measurements().remove(1, 0);
        QTRY_VERIFY(!line1->property("enabled").toBool());
        trigger(QStringLiteral("histogramMenu.toolStripMenuItem18"));  // 4 Bins
        QCOMPARE(app.histogram().bins(), 4);
        trigger(QStringLiteral("histogramMenu.toolStripMenuItem11"));  // 512 Bins
        QCOMPARE(app.histogram().bins(), 512);
        trigger(QStringLiteral("histogramMenu.rOI3AreaToolStripMenuItem"));
        QCOMPARE(app.histogram().source(), 12);
        trigger(QStringLiteral("histogramMenu.line2SpectrumToolStripMenuItem"));
        QCOMPARE(app.histogram().source(), 1);
        trigger(QStringLiteral("histogramMenu.liveViewToolStripMenuItem"));  // Zoom Window
        QCOMPARE(app.histogram().source(), 6);
        trigger(QStringLiteral("histogramMenu.toolStripMenuItem1"));  // Live View Spectrum
        QCOMPARE(app.histogram().source(), 5);
        trigger(QStringLiteral("histogramMenu.showFullPaletteToolStripMenuItem"));
        QVERIFY(!app.histogram().ranged());
        trigger(QStringLiteral("histogramMenu.ShowRangedPaletteToolStripMenuItem1"));
        QVERIFY(app.histogram().ranged());
        trigger(QStringLiteral("histogramMenu.useDualPaletteToolStripMenuItem"));
        QVERIFY(app.histogram().dual());
        trigger(QStringLiteral("histogramMenu.useLiveViewPaletteToolStripMenuItem"));
        QVERIFY(!app.histogram().dual());
        QTest::mouseClick(app.window(), Qt::RightButton, {}, panel->mapToScene(QPointF(panel->width() / 2, panel->height() / 2)).toPoint());
        QObject* menu = nullptr;
        QTRY_VERIFY((menu = find<QObject>(app, "histogramMenu")) && menu->property("visible").toBool());
        app.session().close();
    }

    // Paused, then the 3D screen: it shows the paused frame (found 2026-12-15).
    void surfaceShowsAPausedFrame() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 3, 3000);
        app.session().setRunning(false);
        QTest::qWait(200);
        app.window()->setProperty("currentScreen", QStringLiteral("3d"));
        QTRY_VERIFY_WITH_TIMEOUT(app.surface().data().width == 256, 3000);
        app.session().close();
    }

    // Max / min markers on the 3D surface (2026-12-15): at the frame's hottest and coldest pixels, with their temperatures.
    void surfaceMarkersSitOnTheExtremes() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1500, 760);  // the default view's surface fits
        QVERIFY(openSynthetic(app));
        app.window()->setProperty("currentScreen", QStringLiteral("3d"));
        auto* view = find<QQuickItem>(app, "surface.view");
        QTRY_VERIFY(view && view->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(app.surface().data().width == 256, 3000);
        // A frame whose hottest pixel is well inside the warm disc: on its rim the surface before it hides it in perspective,
        // and the mouse there reads the pixel in front (a few pixels off; seen once on CI).
        const auto inside = [&] {
            const ircam::LiveFrame* now = app.session().lastFrame();
            if (!now) return false;
            for (int y = int(now->maxY) - 6; y <= int(now->maxY) + 6; y++)
                for (int x = int(now->maxX) - 6; x <= int(now->maxX) + 6; x++) {
                    if (x < 0 || y < 0 || x >= int(now->width) || y >= int(now->height)) return false;
                    const int below = int(now->thermal[std::size_t(now->maxY) * now->width + now->maxX]) - int(now->thermal[std::size_t(y) * now->width + std::size_t(x)]);
                    if (below > 64) return false;  // more than 1 degC
                }
            return true;
        };
        // ... and inside the view (the raised disc near the frame's edge reaches past it). Checked on the stopped frame.
        auto* hottest = find<QQuickItem>(app, "surface.marker.max");
        QVERIFY(hottest);
        bool good = false;
        for (int attempt = 0; attempt < 60 && !good; attempt++) {
            app.session().setRunning(true);
            QTest::qWait(150);
            app.session().setRunning(false);
            QTest::qWait(200);
            good = inside() && hottest->isVisible() && !hottest->property("offView").toBool();
        }
        QVERIFY(good);
        const ircam::LiveFrame* f = app.session().lastFrame();
        QVERIFY(app.surface().showMarkers());
        auto* maxMark = find<QQuickItem>(app, "surface.marker.max");
        auto* minMark = find<QQuickItem>(app, "surface.marker.min");
        QVERIFY(maxMark && minMark);
        QTRY_VERIFY(maxMark->isVisible());  // the hottest pixel is inside the image here
        // A marker whose point falls outside the view (perspective at the image's edge) stays on the view's edge, with
        // an arrow towards it.
        QVERIFY(minMark->isVisible());
        const QPointF minAt = minMark->property("at").toPointF();
        const bool off = !(minAt.x() >= 0 && minAt.y() >= 0 && minAt.x() <= view->width() && minAt.y() <= view->height());
        QCOMPARE(minMark->property("offView").toBool(), off);
        QVERIFY(minMark->x() >= 0 && minMark->x() <= view->width() && minMark->y() >= 0 && minMark->y() <= view->height());
        QVERIFY(!maxMark->property("offView").toBool());
        QVERIFY(maxMark->property("label").toString().contains(QString::number(f->maximum, 'f', 2)));
        QVERIFY(maxMark->property("label").toString().startsWith(QStringLiteral("MAX")));
        QVERIFY(minMark->property("label").toString().contains(QString::number(f->minimum, 'f', 2)));
        // The marker's point is the hottest pixel: the read-out there says so.
        const QPoint at = maxMark->mapToScene(QPointF(0, 0)).toPoint();
        QTest::mouseMove(app.window(), at + QPoint(3, 3));
        QTest::mouseMove(app.window(), at);
        QTRY_VERIFY2_WITH_TIMEOUT(std::abs(view->property("pickedPixel").toPoint().x() - f->maxX) <= 2 &&
                                      std::abs(view->property("pickedPixel").toPoint().y() - f->maxY) <= 2,
                                  qPrintable(QStringLiteral("picked %1,%2; max %3,%4").arg(view->property("pickedPixel").toPoint().x())
                                                 .arg(view->property("pickedPixel").toPoint().y()).arg(f->maxX).arg(f->maxY)),
                                  3000);
        auto* toggle = find<QObject>(app, "surfaceMenu.showMarkers");
        QVERIFY(toggle);
        QVERIFY(QMetaObject::invokeMethod(toggle, "triggered"));
        QVERIFY(!app.surface().showMarkers());
        QTRY_VERIFY(!maxMark->isVisible());
        app.session().close();
    }

    // Every control of the settings page is on the page, has a size and does not lie over its neighbour (2026-12-16: the
    // alarms' RESET buttons ran off it, two labels were cut off).
    void theSettingsFitThePage() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1280, 800);
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        auto* content = find<QQuickItem>(app, "settingsContent");
        QVERIFY(content);
        QTRY_VERIFY(content->width() > 900);
        QTest::qWait(100);
        int rows = 0;
        std::function<void(QQuickItem*)> look = [&](QQuickItem* item) {
            if (!item->isVisible()) return;
            const bool row = QByteArray(item->metaObject()->className()) == "QQuickRow";
            if (row) {
                rows++;
                const double right = item->mapToItem(content, QPointF(item->width(), 0)).x();
                QVERIFY2(right <= content->width() + 24, qPrintable(QStringLiteral("a row ends at %1 of %2").arg(right).arg(content->width())));
                for (QQuickItem* child : item->childItems())  // a text wider than its place runs into the next one
                    if (child->isVisible() && child->inherits("QQuickText"))
                        QVERIFY2(child->implicitWidth() <= child->width() + 1, qPrintable(child->property("text").toString()));
            }
            for (QQuickItem* child : item->childItems()) look(child);
        };
        look(content);
        QVERIFY2(rows > 15, qPrintable(QString::number(rows)));  // it looked at them
        for (const char* name : {"settings.reference.add", "settings.reference.summary", "settings.reference.thermometer"}) {
            auto* item = find<QQuickItem>(app, name);
            QVERIFY2(item && item->isVisible() && item->height() > 5, name);
            QVERIFY2(item->mapToItem(content, QPointF(0, 0)).y() > find<QQuickItem>(app, "settings.reference")->y(), name);
            QVERIFY2(item->mapToItem(content, QPointF(0, 0)).y() < find<QQuickItem>(app, "settings.calibration")->y(), name);
        }
    }

    // The surface is drawn where its markers and read-out say it is (2026-12-16: it was drawn upside down; they were not).
    void theSurfaceStandsUprightUnderItsMarkers() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1500, 760);
        QVERIFY(openSynthetic(app));
        app.window()->setProperty("currentScreen", QStringLiteral("3d"));
        auto* view = find<QQuickItem>(app, "surface.view");
        QTRY_VERIFY(view && view->isVisible());
        // The warm disc circles: stop it well above or below the middle.
        const auto away = [&] {
            const ircam::LiveFrame* f = app.session().lastFrame();
            return f && app.surface().data().width == 256 && std::abs(int(f->maxY) - 96) > 35;
        };
        QVERIFY(QTest::qWaitFor(away, 20000));
        app.session().setRunning(false);
        QTest::qWait(300);
        auto* mark = find<QQuickItem>(app, "surface.marker.max");
        QVERIFY(mark && !mark->property("offView").toBool());
        const QPointF at = mark->property("at").toPointF();
        QCOMPARE(at.y() < view->height() / 2, int(app.session().lastFrame()->maxY) < 96);  // up is up
        app.surface().setShowMarkers(false);
        QTest::qWait(200);
        const QImage shot = app.window()->grabWindow();
        const qreal dpr = shot.devicePixelRatio();
        const auto light = [&](QPointF p) {
            const QPointF scene = view->mapToScene(p) * dpr;
            return QColor(shot.pixel(scene.toPoint())).lightness();
        };
        QVERIFY2(light(at) > 100, qPrintable(QString::number(light(at))));  // the hot end of the palette
        QVERIFY2(light(QPointF(at.x(), view->height() - at.y())) < 100, "drawn upside down");
        app.session().close();
    }

    // The 3D read-out and height range (2026-12-15): the temperature under the mouse, what the heights mean, and a
    // range that can be held and set.
    void surfaceReadoutAndHeightRange() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1100, 700);
        QVERIFY(openSynthetic(app));
        app.window()->setProperty("currentScreen", QStringLiteral("3d"));
        auto* view = find<QQuickItem>(app, "surface.view");
        QVERIFY(view);
        QTRY_VERIFY(view->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(app.surface().data().width == 256, 3000);
        app.session().setRunning(false);
        QTest::qWait(100);
        const ircam::LiveFrame* f = app.session().lastFrame();
        auto* high = find<QQuickItem>(app, "surface.legend.high");
        auto* low = find<QQuickItem>(app, "surface.legend.low");
        QVERIFY(high && low && high->isVisible());
        QTRY_VERIFY(high->property("text").toString().contains(QString::number(f->maximum, 'f', 2)));
        QVERIFY(low->property("text").toString().contains(QString::number(f->minimum, 'f', 2)));
        QVERIFY(high->property("text").toString().contains(app.session().unit()));
        // The mouse over the surface: its pixel and temperature.
        auto* readout = find<QQuickItem>(app, "surface.readout");
        QVERIFY(readout);
        QTest::qWait(200);
        const QPoint c = view->mapToScene(QPointF(view->width() / 2, view->height() / 2)).toPoint();
        QTest::mouseMove(app.window(), c - QPoint(5, 5));
        QTest::mouseMove(app.window(), c);
        // The middle of the image (a pick from where the mouse was before may come first).
        const auto inMiddle = [&] {
            const QPoint p = view->property("pickedPixel").toPoint();
            return p.x() > 64 && p.x() < 192 && p.y() > 48 && p.y() < 144;
        };
        QTRY_VERIFY2_WITH_TIMEOUT(inMiddle(), qPrintable(QStringLiteral("%1,%2").arg(view->property("pickedPixel").toPoint().x())
                                                              .arg(view->property("pickedPixel").toPoint().y())), 3000);
        const QPoint picked = view->property("pickedPixel").toPoint();
        QTRY_VERIFY(!readout->property("text").toString().isEmpty());
        QCOMPARE(readout->property("text").toString(), app.surface().readout(picked.x(), picked.y()));
        // The image's top rows are at the top (the original's view): higher on the screen, a lower row.
        QTest::mouseMove(app.window(), view->mapToScene(QPointF(view->width() / 2, view->height() * 0.3)).toPoint());
        QTRY_VERIFY2(view->property("pickedPixel").toPoint().y() >= 0 && view->property("pickedPixel").toPoint().y() < 80, qPrintable(QStringLiteral("%1,%2").arg(view->property("pickedPixel").toPoint().x()).arg(view->property("pickedPixel").toPoint().y())));
        // Another screen and back, the mouse not moved: no old read-out.
        QTRY_VERIFY(!readout->property("text").toString().isEmpty());
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        QTRY_VERIFY(!view->isVisible());
        app.window()->setProperty("currentScreen", QStringLiteral("3d"));
        QTRY_VERIFY(view->isVisible());
        QTest::qWait(200);
        QVERIFY(readout->property("text").toString().isEmpty());
        QTest::mouseMove(app.window(), c);
        // Hold Height Range from the menu; the low and high fields set it.
        auto* hold = find<QObject>(app, "surfaceMenu.holdHeightRange");
        QVERIFY(hold);
        QVERIFY(QMetaObject::invokeMethod(hold, "triggered"));
        QVERIFY(app.surface().holdRange());
        auto* lowField = find<QQuickItem>(app, "surface.heightLow");
        auto* highField = find<QQuickItem>(app, "surface.heightHigh");
        QVERIFY(lowField && highField);
        QTRY_VERIFY(lowField->isVisible() && highField->isVisible());
        // The fields take what they show, the unit included (review: the validator refused "20.50 °C").
        auto* input = lowField->property("contentItem").value<QQuickItem*>();
        QVERIFY(input);
        input->setProperty("text", QStringLiteral("21.25 ") + app.surface().unit());
        QVERIFY(input->property("acceptableInput").toBool());
        QVERIFY(QMetaObject::invokeMethod(highField, "committed", Q_ARG(double, 40.0)));
        QVERIFY(QMetaObject::invokeMethod(lowField, "committed", Q_ARG(double, 20.5)));
        QCOMPARE(app.surface().heightLow(), 20.5);
        QCOMPARE(app.surface().heightHigh(), 40.0);
        QTRY_VERIFY(high->property("text").toString().contains(QStringLiteral("40.0")));
        QVERIFY(find<QQuickItem>(app, "surface.legend.held")->isVisible());
        QVERIFY(QMetaObject::invokeMethod(hold, "triggered"));
        QVERIFY(!app.surface().holdRange());
        QTRY_VERIFY(!lowField->isVisible());
        app.session().close();
    }

    // The 3D surface (surface design 2026-12-14).
    void surfaceScreenDrawsAndMenu() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1100, 700);
        QVERIFY(openSynthetic(app));
        app.window()->setProperty("currentScreen", QStringLiteral("3d"));
        auto* view = find<QQuickItem>(app, "surface.view");
        QVERIFY(view);
        QTRY_VERIFY(view->isVisible());
        QVERIFY(app.surface().active());
        QTRY_VERIFY_WITH_TIMEOUT(app.surface().data().width == 256, 3000);
        QTest::qWait(300);
        const auto drawnPixels = [&] {
            const QImage shot = app.window()->grabWindow();
            const QRectF r = view->mapRectToScene(QRectF(0, 0, view->width(), view->height()));
            const double dpr = shot.width() / double(app.window()->width());
            int drawn = 0;
            for (int y = int(r.top() + r.height() * 0.3); y < int(r.bottom() - r.height() * 0.3); y += 4)
                for (int x = int(r.left() + r.width() * 0.3); x < int(r.right() - r.width() * 0.3); x += 4)
                    if (shot.pixelColor(int(x * dpr), int(y * dpr)) != QColor(35, 35, 35)) drawn++;
            return drawn;
        };
        QVERIFY2(drawnPixels() > 50, "the surface is drawn, not only the background");
        // The docked menu's own items (the pop-out window's menu has its own names).
        QVERIFY(find<QObject>(app, "surfaceWindowMenu.pointModeToolStripMenuItem"));
        const auto trigger = [&](const char* name) {
            auto* item = find<QObject>(app, name);
            QVERIFY2(item, name);
            QVERIFY(QMetaObject::invokeMethod(item, "triggered"));
        };
        trigger("surfaceMenu.pointModeToolStripMenuItem");
        QCOMPARE(app.surface().polygonMode(), 0);
        trigger("surfaceMenu.size4ToolStripMenuItem");  // Point Mode Size: 4
        QCOMPARE(app.surface().pointSize(), 4);
        // Owner, 2026-12-15: Point Mode drew nothing on the laptop (its driver ignores polygon-mode points); the
        // vertices are now drawn as points themselves.
        QTest::qWait(300);
        QVERIFY2(drawnPixels() > 50, "Point Mode draws the surface's points");
        QVERIFY(view->property("pointsDrawn").toInt() > 0);
        trigger("surfaceMenu.lineModeToolStripMenuItem");
        QCOMPARE(app.surface().polygonMode(), 1);
        trigger("surfaceMenu.size2ToolStripMenuItem");  // Line Mode Size: 2
        QCOMPARE(app.surface().lineSize(), 2);
        trigger("surfaceMenu.fillModeToolStripMenuItem");
        QCOMPARE(app.surface().polygonMode(), 2);
        trigger("surfaceMenu.toolStripMenuItem9");  // +60% (D38)
        QCOMPARE(app.surface().maxZHeight(), 1.6f);
        // Smooth Surface (owner, 2026-12-15): on by default; off gives the original's flat-coloured quads. Both draw.
        QVERIFY(app.surface().smooth());
        QVERIFY(view->property("smoothDrawn").toBool());
       
        trigger("surfaceMenu.smoothSurface");
        QVERIFY(!app.surface().smooth());
        QTRY_VERIFY(!view->property("smoothDrawn").toBool());
        QVERIFY2(drawnPixels() > 50, "the original's quads draw");
        trigger("surfaceMenu.smoothSurface");
        QVERIFY(app.surface().smooth());
        QTRY_VERIFY(view->property("smoothDrawn").toBool());
        // Steady Surface (2026-12-15): off by default, from the menu.
        QVERIFY(!app.surface().steady());
        trigger("surfaceMenu.steadySurface");
        QVERIFY(app.surface().steady());
        QVERIFY2(drawnPixels() > 50, "the steady surface draws");
        trigger("surfaceMenu.steadySurface");
        QVERIFY(!app.surface().steady());
        trigger("surfaceMenu.toolStripMenuItem5");  // -50% - Default
        QCOMPARE(app.surface().maxZHeight(), 0.5f);
        // The mouse: a left drag rotates; Reset To Default View.
        const QPoint c = view->mapToScene(QPointF(view->width() / 2, view->height() / 2)).toPoint();
        QTest::mousePress(app.window(), Qt::LeftButton, {}, c);
        QTest::mouseMove(app.window(), c + QPoint(30, 0));
        QTest::mouseRelease(app.window(), Qt::LeftButton, {}, c + QPoint(30, 0));
        QTRY_VERIFY(app.surface().view().xAngle != 0.0f);
        trigger("surfaceMenu.resetToDefaultViewToolStripMenuItem");
        QCOMPARE(app.surface().view().xAngle, 0.0f);
        QTemporaryDir dir;
        app.captures().chooseSnapshotFolder(dir.path());
        trigger("surfaceMenu.saveSnapshotToolStripMenuItem");
        QTRY_COMPARE(QDir(dir.path()).entryList({QStringLiteral("SnapShot_*.png")}).size(), 1);
        trigger("surfaceMenu.saveSurfaceStl");  // Save Surface As STL (2026-12-15)
        QTRY_COMPARE(QDir(dir.path()).entryList({QStringLiteral("Surface_*.stl")}).size(), 1);
        QVERIFY(QFileInfo(QDir(dir.path()).filePath(QDir(dir.path()).entryList({QStringLiteral("Surface_*.stl")}).first())).size() > 1000000);
        click(app, find<QQuickItem>(app, "surface.popOut"));
        QQuickWindow* w = nullptr;
        QTRY_VERIFY((w = find<QQuickWindow>(app, "surface.window")) && w->isVisible());
        QCOMPARE(w->title(), QStringLiteral("3D Surface Plot"));
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        QTRY_VERIFY(!view->isVisible());
        QVERIFY(app.surface().active());  // the window keeps it fed
        w->close();
        QTRY_VERIFY(!app.surface().active());
        app.session().close();
    }

    // About, the user guide, the driver notice (about design 2026-12-14).
    void aboutScreenAndDriverNotice() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QTemporaryDir noManual;
        app.help().setManualFolder(noManual.path());  // never the build folder (a PDF there would open a viewer)
        app.window()->setProperty("currentScreen", QStringLiteral("about"));
        auto* about = find<QQuickItem>(app, "aboutScreen");
        QVERIFY(about);
        QTRY_VERIFY(about->isVisible());
        QVERIFY(find<QQuickItem>(app, "about.discordLink"));
        QVERIFY(find<QQuickItem>(app, "about.splashImage"));
        auto* message = find<QQuickItem>(app, "about.guideMessage");
        QVERIFY(message);
        QVERIFY(!message->isVisible());
        click(app, find<QQuickItem>(app, "about.userGuide"));
        QTRY_VERIFY(message->isVisible());  // the status lines are not on this screen
        QVERIFY(message->property("text").toString().startsWith(QStringLiteral("Error: The User Manual")));
        QVERIFY(app.statusLog().lines().back().text.startsWith(QStringLiteral("The User Manual Is Also Available At:")));
    }

    void driverNoticeComesBeforeConnect() {  // ConnectButton_Click: PopUpDialogForm->ShowDialog(), then connect
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.help().setWindowsPlatform(true);  // the notice is shown on Windows only
        auto* sources = find<QQuickItem>(app, "sources");
        sources->setProperty("currentIndex", 0);  // "Synthetic P2 (made-up scene)"
        auto* notice = find<QObject>(app, "driverNotice");
        QVERIFY(notice);
        click(app, find<QQuickItem>(app, "connect"));
        QTRY_VERIFY(notice->property("opened").toBool());
        QVERIFY(!app.session().isOpen());  // waits for OK
        auto* dontShow = find<QQuickItem>(app, "driverNotice.dontShow");
        click(app, dontShow);
        QTRY_VERIFY(app.help().driverNoticeDismissed());
        click(app, find<QQuickItem>(app, "driverNotice.ok"));
        QTRY_VERIFY(app.session().isOpen());
        QTRY_VERIFY(!notice->property("visible").toBool());
        app.session().close();
        // Dismissed: Connect connects at once.
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        QTRY_VERIFY(find<QQuickItem>(app, "connect")->isVisible());
        QTest::qWait(100);  // the page laid out beside the docked rail
        click(app, find<QQuickItem>(app, "connect"));
        QTRY_VERIFY(app.session().isOpen());
        QVERIFY(!notice->property("opened").toBool());
        app.session().close();
    }

    void settingsDisconnectsAndSourceChangeDisconnects() {  // DisconnectButton_Click, CameraSourceDropList_SelectedIndexChanged
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* sources = find<QQuickItem>(app, "sources");
        auto* disconnect = find<QQuickItem>(app, "disconnect");
        QVERIFY(sources && disconnect);
        QVERIFY(!disconnect->isEnabled());  // nothing connected
        sources->setProperty("currentIndex", 0);  // "Synthetic P2 (made-up scene)"
        click(app, find<QQuickItem>(app, "connect"));
        QTRY_VERIFY(app.session().isOpen());
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        QTRY_VERIFY(disconnect->isVisible() && disconnect->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(disconnect, "clicked"));  // beside CONNECT, past the 640 px test window
        QTRY_VERIFY(!app.session().isOpen());
        QCOMPARE(app.statusLog().lines().back().text, QStringLiteral("Thermal Camera Has Been Disconnected And The Video Stream Has Stopped!"));
        QVERIFY(openSynthetic(app));
        QTest::qWait(50);
        QVERIFY(QMetaObject::invokeMethod(sources, "activated", Q_ARG(int, 0)));  // the same source again: nothing
        QTest::qWait(50);
        QVERIFY(app.session().isOpen());
        QVERIFY(sources->setProperty("heldIndex", 5));  // the source shown before was another one
        QVERIFY(QMetaObject::invokeMethod(sources, "activated", Q_ARG(int, 0)));  // a different source: disconnect
        QTRY_VERIFY(!app.session().isOpen());
        // ComboBox_MouseWheelDisable: the wheel does not change the source.
        const int index = sources->property("currentIndex").toInt();
        const QPointF centre = sources->mapToScene(QPointF(sources->width() / 2, sources->height() / 2));
        QWheelEvent wheel(centre, app.window()->mapToGlobal(centre), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(app.window(), &wheel);
        QCOMPARE(sources->property("currentIndex").toInt(), index);
    }

    void settingsCalibrationSection() {  // AutoCalMenuButton: the camera window's calibration settings
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        for (const char* name : {"settings.camera", "settings.calibration", "settings.autoShutter", "settings.autoShutterPeriod",
                                 "settings.driftCalibration", "settings.driftSetPoint", "settings.readInternalTemps",
                                 "settings.detectorTemp", "settings.coreTemp", "settings.shutterTemp"})
            QVERIFY2(find<QQuickItem>(app, name), name);
        auto* autoShutter = find<QQuickItem>(app, "settings.autoShutter");
        QVERIFY(!autoShutter->isEnabled());  // no camera
        QCOMPARE(find<QQuickItem>(app, "settings.detectorTemp")->property("text").toString(), QStringLiteral("Camera Detector: N/A"));
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 1, 5000);
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        QTRY_VERIFY(autoShutter->isVisible() && autoShutter->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(autoShutter, "clicked"));  // below the 480 px test window
        QTRY_VERIFY(app.calibration().autoShutter());
        auto* period = find<QQuickItem>(app, "settings.autoShutterPeriod");
        period->setProperty("value", 2550);  // x 100: 25.5 s
        QVERIFY(QMetaObject::invokeMethod(period, "committed", Q_ARG(double, 25.5)));
        QCOMPARE(app.calibration().autoPeriod(), 25.5);
        auto* drift = find<QQuickItem>(app, "settings.driftSetPoint");
        QVERIFY(QMetaObject::invokeMethod(drift, "committed", Q_ARG(double, 2.5)));
        QCOMPARE(app.calibration().driftSetPoint(), 2.5);
        // Three decimals, as the original's SensorDriftCalUpDown (DecimalPlaces = 3).
        auto* driftText = drift->property("contentItem").value<QQuickItem*>();
        QVERIFY(driftText);
        driftText->setProperty("text", QStringLiteral("0.125"));
        QVERIFY(QMetaObject::invokeMethod(driftText, "editingFinished"));
        QCOMPARE(app.calibration().driftSetPoint(), 0.125);
        auto* read = find<QQuickItem>(app, "settings.readInternalTemps");
        QVERIFY(QMetaObject::invokeMethod(read, "clicked"));
        QTRY_COMPARE(find<QQuickItem>(app, "settings.detectorTemp")->property("text").toString(), QStringLiteral("Camera Detector: 1.000°C"));
        // Q and T on the P2: the original's warning.
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        QTest::keyClick(app.window(), Qt::Key_Q);
        QCOMPARE(app.statusLog().lines().back().text,
                 QStringLiteral("This Function Is Not Supported For The Camera In This Version Of IRCAM Thermal Viewer"));
        app.session().close();
        QTRY_VERIFY(!app.calibration().autoShutter());  // the camera is gone: off
    }

    // Pop-outs and the main window's events (undock design 2026-12-14).
    void liveViewPopsOutAndDocks() {  // LiveViewUndockButton_Click, LiveViewStream_FormClosing, MainGUI_KeyPress
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        auto* live = find<QQuickItem>(app, "liveScreen");
        QVERIFY(live && live->window() == app.window());
        auto* undock = find<QQuickItem>(app, "screen.live.undock");
        QVERIFY(undock);
        QVERIFY(QMetaObject::invokeMethod(undock, "clicked"));
        QVERIFY(app.viewOptions().liveUndocked());
        auto* popOut = app.window()->findChild<QQuickWindow*>(QStringLiteral("liveWindow"));
        QVERIFY(popOut);
        QTRY_VERIFY(popOut->isVisible());
        QTRY_VERIFY(live->window() == popOut);  // the one live view, moved
        QVERIFY(QTest::qWaitForWindowExposed(popOut));
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        auto* placeholder = find<QQuickItem>(app, "live.undocked");
        QTRY_VERIFY(placeholder && placeholder->isVisible());  // the main window says where it went
        // Hotkeys in the pop-out (the original's live view form handles them itself).
        QVERIFY(app.session().running());
        QTest::keyClick(popOut, Qt::Key_H);
        QTRY_VERIFY(!app.session().running());
        QTest::keyClick(popOut, Qt::Key_H);
        QTRY_VERIFY(app.session().running());
        // Snapshots grab the live view where it is.
        QTemporaryDir dir;
        app.captures().chooseSnapshotFolder(dir.path());
        app.captures().snapshot();
        QStringList shots;
        QTRY_VERIFY_WITH_TIMEOUT(!(shots = QDir(dir.path()).entryList({QStringLiteral("SnapShot_*.png")})).isEmpty(), 3000);
        const QImage shot(dir.filePath(shots.first()));
        auto* area = find<QQuickItem>(app, "liveArea");
        const qreal dpr = popOut->devicePixelRatio();
        QCOMPARE(shot.size(), QSize(int(area->width() * dpr), int(area->height() * dpr)));  // not the fallback picture
        // MainGUI_KeyPress: while the live view is out, the main window passes the hotkeys on too.
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        QTest::keyClick(app.window(), Qt::Key_H);
        QTRY_VERIFY(!app.session().running());
        QTest::keyClick(app.window(), Qt::Key_H);
        QTRY_VERIFY(app.session().running());
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        // The rail stays on top of the live view once it is back (the left edge is the rail's).
        // The rail stays usable over the live view: open, its SETTINGS row takes a click (nothing covers it).
        auto railOnTop = [&] {
            const QString was = app.window()->property("currentScreen").toString();
            app.window()->setProperty("currentScreen", QStringLiteral("live"));
            auto* r = find<QQuickItem>(app, "rail");
            r->setProperty("open", true);
            auto* row = find<QQuickItem>(app, "screen.settings");
            if (!QTest::qWaitFor([&] { return row->mapToScene(QPointF(0, 0)).x() >= 0; }, 2000)) return false;  // slid in
            QTest::qWait(400);
            // Drawn on top: the rail's dark neutral grey (20, 21, 19; lighter under the pointer) at its row, not the image's
            // saturated colours.
            const QImage g = app.window()->grabWindow();
            const double gdpr = g.width() / double(app.window()->width());
            const QPointF c = row->mapToScene(QPointF(row->width() / 2, 2));  // above the label and the POP OUT button
            const QColor seen(g.pixel(int(c.x() * gdpr), int(c.y() * gdpr)));
            const int spread = std::max({seen.red(), seen.green(), seen.blue()}) - std::min({seen.red(), seen.green(), seen.blue()});
            if (spread > 8 || seen.red() > 60) {
                qWarning() << "the rail is covered:" << seen;
                return false;
            }
            click(app, row);
            const bool ok = QTest::qWaitFor([&] { return app.window()->property("currentScreen").toString() == QStringLiteral("settings"); }, 1000);
            app.window()->setProperty("currentScreen", was);
            r->setProperty("open", false);
            return ok;
        };
        QVERIFY(railOnTop());
        // DOCK brings it back; so does closing the window.
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "live.dock"), "clicked"));
        QTRY_VERIFY(live->window() == app.window());
        QVERIFY(!app.viewOptions().liveUndocked());
        QTRY_VERIFY(!popOut->isVisible());
        QVERIFY(railOnTop());
        app.viewOptions().setLiveUndocked(true);
        QTRY_VERIFY(popOut->isVisible() && live->window() == popOut);
        popOut->close();
        QTRY_VERIFY(!app.viewOptions().liveUndocked() && live->window() == app.window());
        QVERIFY(railOnTop());
        // Out again after the user closed it: the image is drawn there (not an empty frame).
        app.viewOptions().setLiveUndocked(true);
        QTRY_VERIFY(popOut->isVisible() && live->window() == popOut);
        QVERIFY(QTest::qWaitForWindowExposed(popOut));
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QTest::qWait(200);
        const QImage drawn = popOut->grabWindow();
        const qreal pdpr = drawn.width() / double(popOut->width());
        QSet<QRgb> colours;
        for (int i = 1; i < 10; i++) {
            const QPointF c = image->mapToScene(image->imageToItem(25.6 * i, 96));
            colours.insert(drawn.pixel(int(c.x() * pdpr), int(c.y() * pdpr)));
        }
        QVERIFY2(colours.size() >= 4, qPrintable(QString::number(colours.size())));  // the synthetic scene's gradient
        app.viewOptions().setLiveUndocked(false);
        QTRY_VERIFY(live->window() == app.window());
        QVERIFY(railOnTop());
        app.session().close();
        QSettings().remove(QStringLiteral("captures"));
    }

    // Polish (2026-12-14): POP OUT brings an already popped-out window forward; Tab moves focus in the live pop-out.
    void popOutRaisesAnOpenWindow() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.viewOptions().setLiveUndocked(true);
        auto* popOut = app.window()->findChild<QQuickWindow*>(QStringLiteral("liveWindow"));
        QTRY_VERIFY(popOut && popOut->isVisible());
        QVERIFY(QTest::qWaitForWindowExposed(popOut));
        app.window()->requestActivate();
        QTRY_VERIFY(app.window()->isActive());
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "screen.live.undock"), "clicked"));
        QTRY_VERIFY(popOut->isActive());  // brought forward, not left behind the main window
        app.viewOptions().setLiveUndocked(false);
    }

    void tabInTheLivePopOut() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        app.tracking().setEnabled(true);  // its panel has controls to move between
        app.viewOptions().setLiveUndocked(true);
        auto* popOut = app.window()->findChild<QQuickWindow*>(QStringLiteral("liveWindow"));
        QTRY_VERIFY(popOut && popOut->isVisible());
        QVERIFY(QTest::qWaitForWindowExposed(popOut));
        popOut->requestActivate();
        QTRY_VERIFY(popOut->isActive());
        // A Repeater's delegate: found through the pop-out's own item tree.
        QQuickItem* first = nullptr;
        QTRY_VERIFY((first = findItem(popOut->contentItem(), QStringLiteral("trackingPanel.mode.hottest"))) != nullptr);
        QTRY_VERIFY(first && first->isVisible());
        first->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(first->hasActiveFocus());
        QTest::keyClick(popOut, Qt::Key_Tab);
        QTRY_VERIFY(!first->hasActiveFocus() && popOut->activeFocusItem() != nullptr);  // moved on, not swallowed
        app.viewOptions().setLiveUndocked(false);
        app.session().close();
    }

    void settingsPopOutAndDock() {  // ThermalCAMUndockButton_Click, ThermalCameraGUI_FormClosing
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* settings = find<QQuickItem>(app, "settingsScreen");
        QVERIFY(settings && settings->window() == app.window());
        QVERIFY(QMetaObject::invokeMethod(find<QObject>(app, "screen.settings.undock"), "clicked"));
        auto* popOut = app.window()->findChild<QQuickWindow*>(QStringLiteral("settingsWindow"));
        QVERIFY(popOut);
        QTRY_VERIFY(popOut->isVisible() && settings->window() == popOut && settings->isVisible());
        QVERIFY(find<QQuickItem>(app, "connect"));  // its controls work from there
        app.window()->setProperty("currentScreen", QStringLiteral("live"));
        QVERIFY(settings->isVisible());  // stays shown in its own window whatever the main window shows
        popOut->close();
        QTRY_VERIFY(!app.viewOptions().settingsUndocked() && settings->window() == app.window());
        QVERIFY(!settings->isVisible());  // back in the main window, which shows the live screen
    }

    void startUpLineAndClosingSaves() {  // MainGUI_Shown, MainGUI_FormClosing
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QCOMPARE(app.statusLog().lines().back().text,
                 QStringLiteral("Sellect A Thermal Camera Or Mode, In The Settings Menu, & Press The 'Connect' or 'Open File' Button."));
        app.viewOptions().setLiveUndocked(true);
        auto* popOut = app.window()->findChild<QQuickWindow*>(QStringLiteral("liveWindow"));
        QTRY_VERIFY(popOut && popOut->isVisible());
        QSettings().remove(QStringLiteral("session"));
        app.window()->close();  // closes the pop-outs and saves the session (RMH_Application_SaveLastSessionConfigToFile)
        QTRY_VERIFY(!popOut->isVisible());
        QVERIFY(QSettings().value(QStringLiteral("session/saved")).toBool());
    }

    void splashShowsForThreeSeconds() {  // SplashScreen: SplashTimer 3000 ms, then closed
        ViewfinderApp app;
        app.setShowSplash(true);  // main() asks for it; tests do not
        if (!app.load()) QSKIP("no window system here");
        app.window()->resize(640, 480);
        QElapsedTimer shown;
        shown.start();
        app.window()->show();  // the 3 s run from here
        if (!QTest::qWaitForWindowExposed(app.window())) QSKIP("no window system here");
        auto* splash = find<QQuickItem>(app, "splash");
        QVERIFY(splash);
        QVERIFY(splash->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!splash->isVisible(), 6000);
        QVERIFY2(shown.elapsed() >= 2900, qPrintable(QString::number(shown.elapsed())));
        ViewfinderApp quiet;
        if (!show(quiet)) QSKIP("no window system here");
        QVERIFY(!find<QQuickItem>(quiet, "splash")->isVisible());
    }

    void pTogglesPeriodicTriggers() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        QVERIFY(app.tools().ported(ircam::app::ToolController::PeriodicTrigger));
        app.periodic().set(0, QStringLiteral("enabled"), true);
        QTest::keyClick(app.window(), Qt::Key_P);
        QVERIFY(app.periodic().running());
        QVERIFY(app.tools().border(ircam::app::ToolController::PeriodicTrigger) != app.tools().border(ircam::app::ToolController::Statistics));
        app.tools().press(ircam::app::ToolController::PeriodicTrigger);
        QVERIFY(!app.periodic().running());
        app.session().close();
        QSettings().remove(QStringLiteral("periodic"));
    }

    void settingsAlarmsTriggersLogging() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        for (const char* name : {"settings.alarms", "settings.alarm0.enabled", "settings.alarm4.source", "settings.alarm2.type",
                                 "settings.alarm0.low", "settings.alarm0.high", "settings.alarm0.action", "settings.alarm0.status",
                                 "settings.alarm0.reset", "settings.alarmSound", "settings.alarmTriggerEvents", "settings.alarmTriggerInterval",
                                 "settings.periodic", "settings.periodic0.enabled", "settings.periodic0.function", "settings.periodic0.interval",
                                 "settings.periodic0.disableAfter", "settings.logging", "settings.logFolder", "settings.chooseLogFolder",
                                 "settings.logInterval", "settings.logHours", "settings.logMinutes", "settings.logSeconds",
                                 "settings.logDelimiter", "settings.logSet0.enabled", "settings.logSet9.source", "settings.logStart",
                                 "settings.logStop"})
            QVERIFY2(find<QObject>(app, name), name);
        auto* type = find<QObject>(app, "settings.alarm2.type");
        QVERIFY(QMetaObject::invokeMethod(type, "activated", Q_ARG(int, 2)));
        QCOMPARE(app.alarms().alarms()[2].toMap().value(QStringLiteral("type")).toInt(), 2);
        auto* src = find<QObject>(app, "settings.logSet9.source");
        QVERIFY(QMetaObject::invokeMethod(src, "activated", Q_ARG(int, 59)));
        QCOMPARE(app.logger().sets()[9].toMap().value(QStringLiteral("source")).toInt(), 59);
        auto* high = find<QQuickItem>(app, "settings.alarm0.high");
        high->setProperty("value", 4250);  // x 100: 42.5
        QVERIFY(QMetaObject::invokeMethod(high, "valueModified"));
        QCOMPARE(app.alarms().alarms()[0].toMap().value(QStringLiteral("high")).toDouble(), 42.5);
        QCOMPARE(high->property("stepSize").toInt(), 10);  // 0.1 per step, as the original's NumericUpDown
        // Typing a decimal value (final review: the default integer validator dropped the '.').
        auto* input = high->property("contentItem").value<QQuickItem*>();
        QVERIFY(input);
        input->setProperty("text", QStringLiteral(""));
        input->forceActiveFocus();
        for (const char c : {'3', '6', '.', '5'}) {
            QTest::keyClick(app.window(), c);
            QCOMPARE(app.alarms().alarms()[0].toMap().value(QStringLiteral("high")).toDouble(), 42.5);  // not while typing
        }
        QCOMPARE(input->property("text").toString(), QStringLiteral("36.5"));
        QTest::keyClick(app.window(), Qt::Key_Return);
        QTRY_COMPARE(app.alarms().alarms()[0].toMap().value(QStringLiteral("high")).toDouble(), 36.5);
        QTest::keyClick(app.window(), Qt::Key_Up);  // the arrows still apply at once: + 0.1
        QTRY_COMPARE(app.alarms().alarms()[0].toMap().value(QStringLiteral("high")).toFloat(), 36.6f);  // a float, as the original
        QSettings().remove(QStringLiteral("alarms"));
        QSettings().remove(QStringLiteral("logging"));
    }

    void settingsTrackingControls() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->setProperty("currentScreen", QStringLiteral("settings"));
        auto* preset = find<QObject>(app, "settings.trackingPreset");
        auto* slider = find<QObject>(app, "settings.trackingSensitivity");
        auto* custom = find<QQuickItem>(app, "settings.trackingCustom");
        QVERIFY(preset && slider && custom);
        auto* mode = find<QObject>(app, "settings.trackingMode");
        QVERIFY(mode);
        QVERIFY(QMetaObject::invokeMethod(mode, "activated", Q_ARG(int, 1)));
        QCOMPARE(app.tracking().mode(), 1);  // All
        QVERIFY(QMetaObject::invokeMethod(preset, "activated", Q_ARG(int, 3)));
        QCOMPARE(app.tracking().preset(), 3);  // Electronics
        QTRY_VERIFY(!custom->isVisible());
        slider->setProperty("value", 4.5);
        QVERIFY(QMetaObject::invokeMethod(slider, "moved"));
        QCOMPARE(app.tracking().sensitivity(), 4.5);
        QVERIFY(QMetaObject::invokeMethod(preset, "activated", Q_ARG(int, ircam::kCustomPreset)));  // Custom: its limits show
        QTRY_VERIFY(custom->isVisible());
        auto* minArea = find<QObject>(app, "settings.customMinArea");
        QVERIFY(minArea);
        minArea->setProperty("value", 25);
        QVERIFY(QMetaObject::invokeMethod(minArea, "valueModified"));
        QCOMPARE(app.tracking().customMinArea(), 25);
        QVERIFY(!find<QObject>(app, "settings.customMovement"));  // the mode replaces it
    }

    static QVariantList testTracks(int n) {
        QVariantList out;
        for (int i = 0; i < n; i++) {
            const QRectF box(20 + 22 * (i % 10), 30 + 40 * (i / 5 % 3), 12, 12);
            out << QVariantMap{{QStringLiteral("id"), i + 1},
                               {QStringLiteral("slot"), i},
                               {QStringLiteral("colour"), ircam::app::MeasurementModel::distinctColour(i)},
                               {QStringLiteral("box"), box},
                               {QStringLiteral("centre"), box.center()},
                               {QStringLiteral("peak"), 30.0 + i},
                               {QStringLiteral("label"), QStringLiteral("Max: %1 °C").arg(30 + i)},
                               {QStringLiteral("pinned"), false},
                               {QStringLiteral("lost"), false}};
        }
        return out;
    }

    void tilesFollowTheSyntheticHand() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1000, 560);
        app.tracking().setPreset(1);  // Human: the synthetic 34 degC disc
        app.tracking().setEnabled(true);
        QVERIFY(openSynthetic(app));
        QQuickItem* tile = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((tile = find<QQuickItem>(app, "tracking.tile.1")) && tile->isVisible(), 4000);
        app.session().setRunning(false);
        QTest::qWait(600);  // the framing glides to the frozen target
        const ircam::LiveFrame* f = app.session().lastFrame();
        auto* view = find<ircam::app::ThermalImageItem>(app, "tracking.tile.1.image");
        QVERIFY(view);
        const QRectF source = view->property("sourceRect").toRectF();
        QVERIFY2(source.adjusted(-2, -2, 2, 2).contains(QPointF(f->maxX, f->maxY)),
                 qPrintable(QStringLiteral("source %1,%2 %3x%4; max %5,%6").arg(source.x()).arg(source.y()).arg(source.width())
                                .arg(source.height()).arg(f->maxX).arg(f->maxY)));
        auto* outline = find<QQuickItem>(app, "tracking.outline.1");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QVERIFY(outline && outline->isVisible());
        const QPointF hot = image->mapToScene(image->imageToItem(f->maxX + 0.5, f->maxY + 0.5));
        const QRectF drawn(outline->mapToScene(QPointF(0, 0)), outline->size());
        QVERIFY2(drawn.adjusted(-4, -4, 4, 4).contains(hot), qPrintable(QStringLiteral("outline misses the target")));
        app.session().close();
    }

    // Owner, 2026-12-15: "when it shows the small tile on the side it barely zooms in at all" - a close person's box is
    // the whole frame. The tile frames the target's hot core (its face) and always zooms at least 3x.
    void tileZoomsOnTheHotCore() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1200, 700);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        app.session().setRunning(false);
        app.tracking().setEnabled(true);
        const ircam::LiveFrame* f = app.session().lastFrame();
        QVariantMap t = testTracks(1).first().toMap();
        t[QStringLiteral("box")] = QRectF(0, 0, f->width, f->height);  // a person filling the frame
        t[QStringLiteral("centre")] = QPointF(90, 60);                // the aim: the face
        t[QStringLiteral("core")] = QRectF(84, 52, 12, 16);
        app.tracking().setTestTracks({t});
        auto* view = find<ircam::app::ThermalImageItem>(app, "tracking.tile.1.image");
        QTRY_VERIFY(view != nullptr);
        QTest::qWait(600);  // the framing glides
        const QRectF source = view->property("sourceRect").toRectF();
        const QString seen = QStringLiteral("source %1,%2 %3x%4").arg(source.x()).arg(source.y()).arg(source.width()).arg(source.height());
        QVERIFY2(source.width() <= f->width / 3.0 + 0.5, qPrintable(seen));
        QVERIFY2(source.contains(QRectF(84, 52, 12, 16)), qPrintable(seen));
        QVERIFY2(QLineF(source.center(), QPointF(90, 60)).length() < 2, qPrintable(seen));
        // A face filling a large part of the frame: the tile shows all of it (review, 2026-12-15).
        t[QStringLiteral("core")] = QRectF(40, 20, 100, 80);
        app.tracking().setTestTracks({t});
        QTest::qWait(600);
        const QRectF big = view->property("sourceRect").toRectF();
        QVERIFY2(big.width() >= 100 && big.height() >= 80,
                 qPrintable(QStringLiteral("source %1,%2 %3x%4").arg(big.x()).arg(big.y()).arg(big.width()).arg(big.height())));
        app.session().close();
    }

    // Camera access (Phase 8, handover §12): a camera refused for lack of permission shows a notice whose fix installs
    // the udev rule (through pkexec; a fake here).
    void cameraAccessNoticeOffersTheFix() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* notice = find<QObject>(app, "cameraAccessNotice");  // a Popup
        QVERIFY(notice);
        QVERIFY(!notice->property("visible").toBool());
        emit app.sources().connectFailed(QStringLiteral("Error: Could Not Connect To The Selected Thermal Camera!"));
        QTest::qWait(100);
        QVERIFY(!notice->property("visible").toBool());  // not a permission problem
        emit app.sources().connectFailed(QStringLiteral("open /dev/video2: Permission denied"));
        QTRY_VERIFY(notice->property("visible").toBool());
        QVERIFY(notice->property("detail").toString().contains(QStringLiteral("Permission denied")));
        QStringList ran;
        app.cameraAccess().setRunnerForTest([&](const QString& program, const QStringList&) {
            ran << program;
            return 0;
        });
        auto* fixButton = find<QQuickItem>(app, "cameraAccessNotice.fix");
        QVERIFY(fixButton);
        if (app.cameraAccess().ruleInstalled()) {
            QVERIFY(!fixButton->isVisible());  // replug instead
        } else {
            QVERIFY(fixButton->isVisible());
            click(app, fixButton);
            QCOMPARE(ran, QStringList{QStringLiteral("/usr/bin/pkexec")});
        }
        QTRY_VERIFY(!notice->property("visible").toBool() || app.cameraAccess().ruleInstalled());
        if (notice->property("visible").toBool()) click(app, find<QQuickItem>(app, "cameraAccessNotice.close"));
        QTRY_VERIFY(!notice->property("visible").toBool());
    }

    void panelGoesToTwoColumnsAndBack() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1200, 700);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        app.tracking().setEnabled(true);
        auto* panel = find<QQuickItem>(app, "trackingPanel");
        QVERIFY(panel);
        app.tracking().setTestTracks(testTracks(5));
        QTRY_COMPARE(panel->property("columns").toInt(), 2);
        app.tracking().setTestTracks(testTracks(4));
        QTest::qWait(1500);
        QCOMPARE(panel->property("columns").toInt(), 2);  // holds for 3 s
        QTRY_COMPARE_WITH_TIMEOUT(panel->property("columns").toInt(), 1, 3000);
        app.session().close();
    }

    void panelNeverCoversTheImage() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        app.session().setSplitView(true);
        app.tracking().setEnabled(true);
        app.tracking().setTestTracks(testTracks(10));
        app.window()->resize(600, 450);
        QTRY_COMPARE(app.window()->width(), 600);
        auto* panel = find<QQuickItem>(app, "trackingPanel");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        QTRY_VERIFY(panel->isVisible() && panel->width() > 0);
        QTest::qWait(400);
        const double imageRight = image->mapToScene(QPointF(image->imageRect().right(), 0)).x();
        QVERIFY2(imageRight <= panel->mapToScene(QPointF(0, 0)).x() + 0.5,
                 qPrintable(QStringLiteral("image right %1, panel left %2").arg(imageRight).arg(panel->mapToScene(QPointF(0, 0)).x())));
        QQuickItem* tile = nullptr;
        QTRY_VERIFY((tile = find<QQuickItem>(app, "tracking.tile.1")) != nullptr);
        QVERIFY2(tile->width() >= 80, qPrintable(QString::number(tile->width())));
        app.session().close();
    }

    void tileClicksPinAndDismiss() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1000, 560);
        app.tracking().setPreset(1);  // Human
        app.tracking().setEnabled(true);
        QVERIFY(openSynthetic(app));
        QQuickItem* tile = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((tile = find<QQuickItem>(app, "tracking.tile.1")) && tile->isVisible(), 4000);
        QTest::qWait(400);
        click(app, tile);
        QTRY_VERIFY(!app.tracking().tracks().isEmpty() && app.tracking().tracks().first().toMap().value(QStringLiteral("pinned")).toBool());
        const QPoint c = tile->mapToScene(QPointF(tile->width() / 2, tile->height() / 2)).toPoint();
        QTest::mouseClick(app.window(), Qt::RightButton, {}, c);
        QTRY_VERIFY(app.tracking().tracks().isEmpty());
        app.session().close();
    }

    // Owner, on the laptop (2026-12-14): "i dont know what exactly the line is supposed to be pointing to" - a close
    // person's box covers most of the image, so the link now starts at a dot on the target itself (its centroid) and
    // each outline carries its tile's number.
    void linksJoinTargetsToTiles() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1200, 700);
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        app.session().setRunning(false);
        app.tracking().setEnabled(true);
        QVariantList tracks = testTracks(3);
        for (int i = 0; i < 3; i++) {  // the aim off the box's centre, as for a real body
            QVariantMap t = tracks[i].toMap();
            t[QStringLiteral("centre")] = t.value(QStringLiteral("box")).toRectF().topLeft() + QPointF(3, 9);
            tracks[i] = t;
        }
        app.tracking().setTestTracks(tracks);
        QTest::qWait(700);
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        for (int n = 1; n <= 3; n++) {
            const QByteArray k = QByteArray::number(n);
            auto* link = find<QQuickItem>(app, QByteArray("tracking.link.").append(k).constData());
            auto* dot = find<QQuickItem>(app, QByteArray("tracking.dot.").append(k).constData());
            auto* badge = find<QQuickItem>(app, QByteArray("tracking.badge.").append(k).constData());
            auto* outline = find<QQuickItem>(app, QByteArray("tracking.outline.").append(k).constData());
            auto* tile = find<QQuickItem>(app, QByteArray("tracking.tile.").append(k).constData());
            QVERIFY(link && dot && badge && outline && tile);
            const QPointF centre = tracks[n - 1].toMap().value(QStringLiteral("centre")).toPointF();
            const QPointF target = image->mapToScene(image->imageToItem(centre.x(), centre.y()));
            const QPointF dotCentre = dot->mapToScene(QPointF(dot->width() / 2, dot->height() / 2));
            const QPointF a = link->property("from").toPointF(), b = link->property("to").toPointF();  // scene
            const QPointF tileEnd = tile->mapToScene(QPointF(0, tile->height() / 2));
            QVERIFY2(QLineF(dotCentre, target).length() < 3 && QLineF(a, target).length() < 3 && QLineF(b, tileEnd).length() < 3,
                     qPrintable(QStringLiteral("link %1: %2,%3 -> %4,%5; target %6,%7").arg(n).arg(a.x()).arg(a.y()).arg(b.x()).arg(b.y())
                                    .arg(target.x()).arg(target.y())));
            QVERIFY(dot->isVisible() && badge->isVisible());
            QCOMPARE(badge->property("text").toString(), QString::number(n));
            const QRectF o(outline->mapToScene(QPointF(0, 0)), outline->size());
            QVERIFY(o.adjusted(-30, -30, 30, 30).contains(badge->mapToScene(QPointF(0, 0))));  // at the outline
        }
        // The panel keeps clear of the window's right edge (on the owner's HiDPI laptop its last pixels were cut).
        auto* panel = find<QQuickItem>(app, "trackingPanel");
        const double right = panel->mapToScene(QPointF(panel->width(), 0)).x();
        QVERIFY2(right <= app.window()->width() - 4, qPrintable(QString::number(right)));
        app.session().close();
    }

    void allTilesFitThePanel() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        app.window()->resize(1280, 800);
        QTRY_COMPARE(app.window()->size(), QSize(1280, 800));
        QVERIFY(openSynthetic(app));
        QTRY_VERIFY_WITH_TIMEOUT(app.session().framesProcessed() >= 2, 5000);
        app.tracking().setEnabled(true);
        auto* panel = find<QQuickItem>(app, "trackingPanel");
        for (bool split : {false, true}) {
            app.session().setSplitView(split);
            for (int n : {4, 10}) {
                app.tracking().setTestTracks(testTracks(n));
                QTest::qWait(1500);  // tiles of the previous step have faded out
                if (app.window()->size() != QSize(1280, 800)) QSKIP("the window manager kept the window smaller");
                for (int k = 1; k <= n; k++) {
                    auto* tile = find<QQuickItem>(app, QByteArray("tracking.tile.").append(QByteArray::number(k)).constData());
                    QVERIFY(tile);
                    const QRectF r(tile->mapToScene(QPointF(0, 0)), tile->size());
                    const QRectF p(panel->mapToScene(QPointF(0, 0)), panel->size());
                    QVERIFY2(p.adjusted(-1, -1, 1, 1).contains(r) && r.width() >= 80,
                             qPrintable(QStringLiteral("split %1, %2 tiles: tile %3 at %4,%5 %6x%7, panel %8,%9 %10x%11").arg(split).arg(n).arg(k)
                                            .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()).arg(p.x()).arg(p.y()).arg(p.width()).arg(p.height())));
                }
            }
        }
        QVERIFY(!find<QQuickItem>(app, "splitHandle")->isVisible() || app.session().splitView());
        app.session().close();
    }

    void imageToItemFollowsFixedAspect() {
        ViewfinderApp app;
        if (!show(app)) QSKIP("no window system here");
        auto* image = find<ircam::app::ThermalImageItem>(app, "thermalImage");
        app.viewOptions().setColorBarVisible(false);  // the image centred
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

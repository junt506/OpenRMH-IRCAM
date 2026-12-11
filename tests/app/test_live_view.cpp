// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The app end to end, offscreen: synthetic P2 -> LivePipeline -> ThermalRenderer in the LiveView widget. The pixels
// on screen must be the legacy CPU palette lookup of the same frame (8-bit display of the 16-bit colours, nearest).

#include <cmath>
#include <cstdlib>

#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QPushButton>
#include <QSignalSpy>
#include <QOpenGLContext>
#include <QSurfaceFormat>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "ircam/palettes.h"
#include "colorbar_widget.h"
#include "live_view.h"
#include "live_view_tools.h"
#include "main_window.h"
#include "status_panel.h"

using ircam::app::LiveView;
using ircam::app::MainWindow;

class TestLiveView : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QSurfaceFormat f;
        f.setVersion(3, 3);
        f.setProfile(QSurfaceFormat::CoreProfile);
        QSurfaceFormat::setDefaultFormat(f);
    }

    void labelsAreFormattedAsTheLegacyApp() {
        QCOMPARE(LiveView::temperatureLabel("Max", 30.1234567, QStringLiteral("°C")), QStringLiteral("Max: 30.123 °C"));
        QCOMPARE(LiveView::temperatureLabel("Min", -0.0004, QStringLiteral("°C")), QStringLiteral("Min: 0.000 °C"));
    }

    void syntheticCameraReachesTheScreenWithTheLegacyColours() {
        LiveView view;
        view.resize(256 * 2, 192 * 2);  // 2x: each source pixel covers 2x2 screen pixels
        view.show();
        if (!QTest::qWaitForWindowExposed(&view) || !view.context() || !view.context()->isValid()) {
            if (qEnvironmentVariableIsSet("IRCAM_REQUIRE_GL")) QFAIL("no OpenGL context");
            QSKIP("no OpenGL context here");
        }
        view.settings().sharpening = false;
        view.setUpscale(ircam::render::Upscale::Nearest);  // the legacy default is GL_LINEAR (Enhanced Resolution on)
        view.setFixedAspect(false);  // the image fills the framebuffer (compositors may resize the window by a pixel)
        ircam::cam::SyntheticP2Backend::Options o;
        o.realtime = true;
        auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
        const auto device = backend->enumerate().front();
        QString error;
        QVERIFY2(view.openCamera(std::move(backend), device, &error), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(view.framesProcessed() >= 3, 5000);
        view.setRunning(false);  // freeze on the last processed frame
        view.update();
        QTest::qWait(50);
        const QImage shot = view.grabFramebuffer();
        const ircam::LiveFrame* frame = view.lastFrame();
        QVERIFY(frame);
        QCOMPARE(frame->width, 256u);
        QCOMPARE(frame->height, 192u);
        QVERIFY(frame->maximum > frame->minimum);
        QVERIFY(frame->maximum > 30.0 && frame->maximum < 40.0);  // the synthetic scene's warm disc (about 34 C)
        const auto rgb = view.pipeline()->mapCpu();
        int bad = 0;
        for (int y = 40; y < 192; y += 7)  // below the Max/Min/Center labels (top-left, about 60 logical pixels)
            for (int x = 0; x < 256; x += 7) {
                // The centre of source pixel (x, y) on screen, whatever the device pixel ratio (fractional on some
                // Wayland sessions): the framebuffer is shot.width() x shot.height() for the 256 x 192 image.
                const int sx = int((x + 0.5) * shot.width() / 256.0), sy = int((y + 0.5) * shot.height() / 192.0);
                const QColor c = shot.pixelColor(sx, sy);
                const std::size_t i = (std::size_t(y) * 256 + x) * 3;
                const auto to8 = [](std::uint16_t v) { return (int(v) * 255 + 32767) / 65535; };
                if (std::abs(c.red() - to8(rgb[i])) > 1 || std::abs(c.green() - to8(rgb[i + 1])) > 1 || std::abs(c.blue() - to8(rgb[i + 2])) > 1) {
                    if (bad < 3) qInfo("(%d,%d) screen %d,%d,%d expected %d,%d,%d", x, y, c.red(), c.green(), c.blue(), to8(rgb[i]), to8(rgb[i + 1]), to8(rgb[i + 2]));
                    bad++;
                }
            }
        QCOMPARE(bad, 0);
        view.closeCamera();
    }

    void colorBarMapsTheLegacyTextureUnits() {
        ircam::app::ColorBarWidget bar;
        bar.resize(171, 837);
        QCOMPARE(bar.toPixels(24, 272), QPointF(171, 837));
        QCOMPARE(bar.toPixels(12, 136), QPointF(85.5, 418.5));
        // RMH_OpenGL_TranslateOverlayPanelMouse*: scaled, clamped, rounded half up.
        QCOMPARE(bar.mouseToTexture(QPointF(85.5, 418.5)), QPointF(12, 136));
        QCOMPARE(bar.mouseToTexture(QPointF(-5, 2000)), QPointF(0, 272));
        QCOMPARE(bar.mouseToTexture(QPointF(10.6875, 3.0)), QPointF(2, 1));  // 1.5 -> 2, 0.975 -> 1
        // The strip spans y 8..264 units = 24.6..812.4 px; outside it there is no palette.
        QCOMPARE(bar.paletteIndexAtRow(10, false), -1);
        QCOMPARE(bar.paletteIndexAtRow(830, false), -1);
        QCOMPARE(bar.paletteIndexAtRow(811, false), 18);      // bottom: the low end of the palette
        QCOMPARE(bar.paletteIndexAtRow(25, false), 16349);    // top: never above 16368 (texture u = 16384/16400)
        QCOMPARE(bar.paletteIndexAtRow(25, true), 18);        // inverted swaps the ends
        QVERIFY(bar.paletteIndexAtRow(400, false) > bar.paletteIndexAtRow(401, false));
    }

    void colorBarDrawsThePaletteTagsAndBackground() {
        ircam::app::ColorBarWidget bar;
        bar.resize(171, 837);
        auto pal = ircam::paletteTable(1);  // Turbo: distinct ends
        QVERIFY(pal);
        ircam::app::ColorBarWidget::State st;
        st.livePalette = pal.get();
        bar.model().setRange(40.0f, 20.0f);
        bar.setState(st);
        const QImage img = bar.grab().toImage().convertToFormat(QImage::Format_RGB32);
        const double dpr = img.width() / 171.0;
        auto at = [&](double x, double y) { return img.pixelColor(int(x * dpr), int(y * dpr)); };
        // The strip is sampled per device pixel row: row r shows the palette at logical height (r + 0.5) / dpr.
        auto expected = [&](int deviceRow) {
            const int i = bar.paletteIndexAt((deviceRow + 0.5) / dpr, false);
            auto c = [&](int ch) { return int(std::lround(pal->rgb[ch][i] * 255.0 / 65535.0)); };
            return QColor(c(0), c(1), c(2));
        };
        const int stripX = int(11 * 171.0 / 24 * dpr);  // the middle of the strip (x 9..13 units)
        for (int y : {100, 400, 700, 800}) {
            const int row = int(y * dpr);
            QCOMPARE(img.pixelColor(stripX, row), expected(row));
        }
        QCOMPARE(at(2, 400), QColor(35, 35, 35));  // background (glClearColor 0.13725)
        // The tags point right from x 0..8 units at y 8 and 264 (their labels are written over the left part): grey 90.
        QCOMPARE(at(7 * 171.0 / 24, 8 * 837.0 / 272), QColor(90, 90, 90));
        QCOMPARE(at(7 * 171.0 / 24, 264 * 837.0 / 272), QColor(90, 90, 90));
    }

    void colorBarTagsAndWheelDriveTheModel() {
        ircam::app::ColorBarWidget bar;
        bar.resize(171, 837);
        bar.show();
        if (!QTest::qWaitForWindowExposed(&bar)) QSKIP("no window system");
        bar.model().setRange(40.0f, 20.0f);
        QSignalSpy changed(&bar, &ircam::app::ColorBarWidget::rangeChanged);
        // Drag the max tag (texture 4, 8) down by 64 units, a quarter of the strip.
        const QPoint from = bar.toPixels(4, 8).toPoint(), to = bar.toPixels(4, 72).toPoint();
        QTest::mousePress(&bar, Qt::LeftButton, {}, from);
        QTest::mouseMove(&bar, to);
        QTest::mouseRelease(&bar, Qt::LeftButton, {}, to);
        QVERIFY(changed.count() >= 1);
        QVERIFY(std::abs(bar.model().tagY(ircam::ColorBarModel::kMaxTag) - 72.0) <= 1.0);
        QVERIFY(std::abs(bar.model().tagPositions().maximum - 4096.0f) <= 64.0f);
        // The wheel over the upper half moves the maximum offset, over the lower half the minimum (step 1).
        auto wheel = [&](QPoint pos, int delta) {
            QWheelEvent e(QPointF(pos), bar.mapToGlobal(QPointF(pos)), {}, {0, delta}, Qt::NoButton, {}, Qt::NoScrollPhase, false);
            QApplication::sendEvent(&bar, &e);
        };
        wheel(bar.toPixels(12, 50).toPoint(), 120);
        QCOMPARE(bar.model().maxOffset(), 1.0f);
        wheel(bar.toPixels(12, 250).toPoint(), -120);
        QCOMPARE(bar.model().minOffset(), -1.0f);
    }

    void toolsPanelHasTheLegacyLayoutAndDefaults() {
        MainWindow w;
        w.show();
        if (!QTest::qWaitForWindowExposed(&w)) QSKIP("no window system");
        using T = ircam::app::LiveViewTools;
        T* tools = w.liveViewTools();
        QVERIFY(tools);
        QCOMPARE(tools->button(T::RunStop)->geometry(), QRect(9, 12, 134, 48));
        QCOMPARE(tools->button(T::TempRange)->geometry(), QRect(78, 195, 65, 48));
        QCOMPARE(tools->button(T::Statistics)->geometry(), QRect(79, 789, 64, 48));
        QCOMPARE(tools->button(T::UnitF)->toolTip(), QStringLiteral("Change Temperature Unit: Fahrenheit\nHotKey: F"));
        QVERIFY(tools->button(T::Calibrate)->toolTip().endsWith(QStringLiteral("(not ported yet)")));
        QVERIFY(!tools->button(T::Calibrate)->isEnabled());
        QCOMPARE(tools->livePaletteBox()->currentIndex(), ircam::kDefaultLivePalette);
        QCOMPARE(tools->livePaletteBox()->count(), ircam::kPaletteCount);
        // GlobalObjectsAndVariables.cpp defaults: sharpening, enhanced resolution, fixed aspect ratio on; Celsius.
        QCOMPARE(tools->borderColour(T::Sharpen), T::kOn);
        QCOMPARE(tools->borderColour(T::EnhancedRes), T::kOn);
        QCOMPARE(tools->borderColour(T::FixedAspect), T::kOn);
        QCOMPARE(tools->borderColour(T::UnitC), T::kOn);
        QCOMPARE(tools->borderColour(T::UnitF), T::kIdle);
        QCOMPARE(tools->borderColour(T::RunStop), T::kStopped);  // nothing connected yet
        QVERIFY(QFile::exists(QStringLiteral(":/liveviewtools/TempUnitCButton.Image.png")));
    }

    void hotkeysDriveTheToolsAsTheLegacyKeyPress() {
        MainWindow w;
        w.show();
        if (!QTest::qWaitForWindowExposed(&w)) QSKIP("no window system");
        using T = ircam::app::LiveViewTools;
        T* tools = w.liveViewTools();
        LiveView* view = w.liveView();
        view->settings().sharpening = false;
        QString error;
        QVERIFY2(w.connectSource(0, &error), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(view->framesProcessed() >= 2, 5000);
        QCOMPARE(tools->borderColour(T::RunStop), T::kOn);
        // H: Run/Stop.
        QTest::keyClick(&w, Qt::Key_H);
        QVERIFY(!view->running());
        QCOMPARE(tools->borderColour(T::RunStop), T::kStopped);
        // O: single trigger, yellow; exactly one more frame.
        const auto before = view->framesProcessed();
        QTest::keyClick(&w, Qt::Key_O);
        QCOMPARE(tools->borderColour(T::RunStop), T::kSingle);
        QTRY_VERIFY_WITH_TIMEOUT(view->framesProcessed() == before + 1, 3000);
        QTest::qWait(200);
        QCOMPARE(view->framesProcessed(), before + 1);
        QCOMPARE(tools->borderColour(T::RunStop), T::kSingle);  // stays yellow until H
        // 1 / 2 / 3: max, min and centre tracking.
        QTest::keyClick(&w, Qt::Key_1);
        QTest::keyClick(&w, Qt::Key_3);
        QVERIFY(view->tracking().maximum && !view->tracking().minimum && view->tracking().centre);
        QCOMPARE(tools->borderColour(T::MaxTrack), T::kOn);
        QCOMPARE(tools->borderColour(T::MinTrack), T::kIdle);
        // X / A: enhanced resolution and fixed aspect ratio toggle.
        QTest::keyClick(&w, Qt::Key_X);
        QCOMPARE(view->upscale(), ircam::render::Upscale::Nearest);
        QCOMPARE(tools->borderColour(T::EnhancedRes), T::kIdle);
        QTest::keyClick(&w, Qt::Key_A);
        QVERIFY(!view->fixedAspect());
        // F: Fahrenheit. The frame is re-read in the new unit and the manual range restarts from it.
        const double celsiusMax = view->lastFrame()->maximum;
        QTest::keyClick(&w, Qt::Key_F);
        QCOMPARE(tools->unit(), T::Unit::Fahrenheit);
        QCOMPARE(view->unit(), QStringLiteral("°F"));
        QVERIFY(std::abs(view->lastFrame()->maximum - (celsiusMax * 1.8 + 32.0)) < 1e-3);
        QCOMPARE(view->settings().manualMax, view->lastFrame()->maximum);
        QVERIFY(w.statusPanel()->toPlainText().contains(QStringLiteral("Temperature Measurement Unit Changed To: Fahrenheit.")));
        QCOMPARE(tools->borderColour(T::UnitF), T::kOn);
        QCOMPARE(tools->borderColour(T::UnitC), T::kIdle);
        // Pressing the selected unit again does nothing (no second message).
        const QString log = w.statusPanel()->toPlainText();
        QTest::keyClick(&w, Qt::Key_F);
        QCOMPARE(w.statusPanel()->toPlainText(), log);
        // Not on the settings page: the keys are not hotkeys there.
        w.showPage(MainWindow::SettingsPage);
        QTest::keyClick(&w, Qt::Key_K);
        QCOMPARE(tools->unit(), T::Unit::Fahrenheit);
        view->closeCamera();
    }

    void trackingCrosshairsSitOnTheFramesMaxMinAndCentre() {
        LiveView view;
        view.resize(512, 384);
        view.show();
        if (!QTest::qWaitForWindowExposed(&view) || !view.context() || !view.context()->isValid()) {
            if (qEnvironmentVariableIsSet("IRCAM_REQUIRE_GL")) QFAIL("no OpenGL context");
            QSKIP("no OpenGL context here");
        }
        view.setFixedAspect(false);
        view.labelBackground = false;
        ircam::cam::SyntheticP2Backend::Options o;
        auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
        const auto device = backend->enumerate().front();
        QString error;
        QVERIFY2(view.openCamera(std::move(backend), device, &error), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(view.framesProcessed() >= 2, 5000);
        view.setRunning(false);
        const ircam::LiveFrame* f = view.lastFrame();
        QVERIFY(f);
        // One unit added after scaling: the GL window was 4 x 1033 by 4 x 795 for a 256 x 192 frame.
        QCOMPARE(view.fixedUnit(), QPointF(4 * 1033.0 / 256, 4 * 795.0 / 192));
        QCOMPARE(view.imageToWidget(128, 96), QPointF(view.width() / 2.0, view.height() / 2.0));
        view.tracking().maximum = true;
        view.tracking().minimum = true;
        view.tracking().centre = true;
        view.update();
        QTest::qWait(50);
        const QImage shot = view.grabFramebuffer();
        const double dpr = shot.width() / double(view.width());
        // Each crosshair's vertical stroke, a little above its centre (crosshair size 2 * (256/384 + 192/288) / 2 units).
        auto stroke = [&](double x, double y) {
            const QPointF c = view.imageToWidget(x, y);
            return shot.pixelColor(int(c.x() * dpr), int((c.y() - 0.4 * view.fixedUnit().y()) * dpr));
        };
        QCOMPARE(stroke(f->maxX, f->maxY), QColor(255, 0, 0));
        QCOMPARE(stroke(f->minX, f->minY), QColor(0, 127, 255));
        QCOMPARE(stroke(128, 96), QColor(255, 255, 255));
        view.closeCamera();
    }

    void fixedAspectRatioCentresTheImage() {
        LiveView view;
        QCOMPARE(view.imageRect(QSize(800, 300)), QRect(0, 0, 800, 300));  // no frame yet: the whole panel
        view.settings().sharpening = false;
        ircam::cam::SyntheticP2Backend::Options o;
        auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
        const auto device = backend->enumerate().front();
        QString error;
        QVERIFY2(view.openCamera(std::move(backend), device, &error), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(view.processPendingFrame() || view.lastFrame(), 3000);
        QVERIFY(view.lastFrame());
        // 256 x 192 (4:3): pillarbox in a wide panel, letterbox in a tall one, centred.
        QCOMPARE(view.imageRect(QSize(800, 300)), QRect(200, 0, 400, 300));
        QCOMPARE(view.imageRect(QSize(400, 900)), QRect(0, 300, 400, 300));
        view.setFixedAspect(false);
        QCOMPARE(view.imageRect(QSize(800, 300)), QRect(0, 0, 800, 300));
        view.closeCamera();
    }

    void trackingToggleRepaintsWhileStopped() {
        // The legacy tool buttons refresh the frozen image when a tracker is switched on or off.
        MainWindow w;
        w.show();
        if (!QTest::qWaitForWindowExposed(&w)) QSKIP("no window system");
        QString error;
        QVERIFY2(w.connectSource(0, &error), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(w.liveView()->framesProcessed() >= 2, 5000);
        w.liveViewTools()->press(ircam::app::LiveViewTools::RunStop);  // stop: no more frames, no more repaints
        QTest::qWait(300);
        struct PaintCounter : QObject {
            int paints = 0;
            bool eventFilter(QObject*, QEvent* e) override {
                if (e->type() == QEvent::Paint) paints++;
                return false;
            }
        } counter;
        w.liveView()->installEventFilter(&counter);
        QTest::qWait(200);
        counter.paints = 0;
        w.liveViewTools()->press(ircam::app::LiveViewTools::MaxTrack);
        QTRY_VERIFY_WITH_TIMEOUT(counter.paints > 0, 1000);
        w.liveView()->removeEventFilter(&counter);
        w.liveView()->closeCamera();
    }

    void mainWindowConnectsTheSyntheticSource() {
        MainWindow w;
        w.show();
        if (!QTest::qWaitForWindowExposed(&w)) QSKIP("no window system");
        auto* sources = w.findChild<QComboBox*>(QStringLiteral("sources"));
        QVERIFY(sources);
        QCOMPARE(sources->itemData(0).toString(), QStringLiteral("synthetic"));
        QString error;
        QVERIFY2(w.connectSource(0, &error), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(w.liveView()->framesProcessed() >= 2, 5000);
        auto* palettes = w.findChild<QComboBox*>(QStringLiteral("ColorPaletteComboBox"));
        QVERIFY(palettes);
        QCOMPARE(palettes->count(), ircam::kPaletteCount);
        palettes->setCurrentIndex(0);
        QCOMPARE(w.liveView()->settings().livePalette, 0);
        QCOMPARE(&w.colorBar()->model(), &w.liveView()->pipeline()->colorBar());  // the bar drives the live AGC range
        QVERIFY(QFile::exists(QStringLiteral(":/maingui/AboutMenuButton.Image.png")));  // the author's icons are linked in
        w.liveView()->closeCamera();
        QCOMPARE(w.currentPage(), MainWindow::StreamPage);  // connecting shows the stream, as the legacy app
    }

    void statusPanelClearsAt35LinesAsTheLegacyBox() {
        ircam::app::StatusPanel panel;
        for (int i = 1; i <= 34; i++) panel.writeLine("line " + std::to_string(i), ircam::StatusType::Normal);
        QCOMPARE(panel.lineCount(), 34);
        QVERIFY(panel.toPlainText().startsWith(QStringLiteral("line 1\n")));
        panel.writeLine("line 35", ircam::StatusType::Error);  // the counter reaches 35: cleared, then written
        QCOMPARE(panel.toPlainText(), QStringLiteral("line 35\n"));
        QCOMPARE(panel.lineCount(), 0);
        panel.writeLine("line 36", ircam::StatusType::Success);
        QCOMPARE(panel.lineCount(), 1);
    }

    void pagesUndockAndDockBack() {
        MainWindow w;
        w.show();
        if (!QTest::qWaitForWindowExposed(&w)) QSKIP("no window system");
        QCOMPARE(w.currentPage(), MainWindow::SettingsPage);
        w.showPage(MainWindow::PlotsPage);
        QCOMPARE(w.currentPage(), MainWindow::PlotsPage);
        w.undockPage(MainWindow::StreamPage);
        QVERIFY(w.isUndocked(MainWindow::StreamPage));
        QWidget* window = w.liveView()->window();
        QVERIFY(window != &w);
        window->close();
        QVERIFY(!w.isUndocked(MainWindow::StreamPage));
        QCOMPARE(w.liveView()->window(), &w);
        QCOMPARE(w.currentPage(), MainWindow::StreamPage);
    }
};

QTEST_MAIN(TestLiveView)
#include "test_live_view.moc"

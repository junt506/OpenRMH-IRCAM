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
#include <QSignalSpy>
#include <QOpenGLContext>
#include <QSurfaceFormat>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "ircam/palettes.h"
#include "colorbar_widget.h"
#include "live_view.h"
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
            if (std::getenv("IRCAM_REQUIRE_GL")) QFAIL("no OpenGL context");
            QSKIP("no OpenGL context here");
        }
        view.settings().sharpening = false;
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
        auto* palettes = w.findChild<QComboBox*>(QStringLiteral("palettes"));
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

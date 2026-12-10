// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The app end to end, offscreen: synthetic P2 -> LivePipeline -> ThermalRenderer in the LiveView widget. The pixels
// on screen must be the legacy CPU palette lookup of the same frame (8-bit display of the 16-bit colours, nearest).

#include <cmath>
#include <cstdlib>

#include <QComboBox>
#include <QOpenGLContext>
#include <QSurfaceFormat>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "ircam/palettes.h"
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
                    if (bad < 2) {
                        qInfo("(%d,%d) screen %d,%d,%d expected %d,%d,%d framebuffer %dx%d agc %u", x, y, c.red(), c.green(), c.blue(),
                              to8(rgb[i]), to8(rgb[i + 1]), to8(rgb[i + 2]), shot.width(), shot.height(), frame->agc[std::size_t(y) * 256 + x]);
                        for (int dx = -1; dx <= 1; dx++) {
                            const std::size_t k = (std::size_t(y) * 256 + x + dx) * 3;
                            qInfo("   source x%+d: %d,%d,%d agc %u", dx, to8(rgb[k]), to8(rgb[k + 1]), to8(rgb[k + 2]), frame->agc[std::size_t(y) * 256 + x + dx]);
                        }
                    }
                    bad++;
                }
            }
        QCOMPARE(bad, 0);
        view.closeCamera();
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

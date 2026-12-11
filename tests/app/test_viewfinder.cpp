// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Qt Quick viewfinder: loads the real Main.qml through ViewfinderApp and checks it on screen.
#include <cmath>
#include <cstdlib>
#include <memory>

#include <QFontDatabase>
#include <QtQml/qqmlextensionplugin.h>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "live_view.h"
#include "thermal_image_item.h"
#include "viewfinder_app.h"

Q_IMPORT_QML_PLUGIN(IrcamUiPlugin)

using ircam::app::ViewfinderApp;

namespace {

bool openSynthetic(ViewfinderApp& app) {
    ircam::cam::SyntheticP2Backend::Options o;
    o.realtime = true;
    auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
    const auto device = backend->enumerate().front();
    QString error;
    const bool ok = app.session().open(std::move(backend), device, &error);
    if (!ok) qWarning("%s", qPrintable(error));
    return ok;
}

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
        for (auto [x, y] : {std::pair{20, 60}, {128, 96}, {200, 150}, {250, 180}, {60, 120}}) {
            const QPointF c = image->imageToItem(x + 0.5, y + 0.5);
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

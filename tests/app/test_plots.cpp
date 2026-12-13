// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Plots screen's model and drawing (plots design 2026-12-13): the original's TempMeasGUI / RMH_OpenGL_2DPlot, fed
// from the readings, on the synthetic P2.
#include <cmath>
#include <functional>
#include <optional>
#include <memory>

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include "data_logger.h"
#include "ircam/camera/synthetic_backend.h"
#include "live_session.h"
#include "measurement_model.h"
#include "plot_model.h"
#include "reading_sources.h"
#include "status_log.h"

using ircam::app::DataLogger;
using ircam::app::LiveSession;
using ircam::app::MeasurementModel;
using ircam::app::PlotModel;
using ircam::app::ReadingSources;
using ircam::app::StatusLog;

namespace {

struct Rig {
    LiveSession session;
    StatusLog log;
    MeasurementModel model{&session, &log};
    ReadingSources sources{&session, &model};
    DataLogger logger{&session, &sources, &log};
    bool start() {
        ircam::cam::SyntheticP2Backend::Options o;
        o.realtime = true;
        auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
        const auto device = backend->enumerate().front();
        if (!session.open(std::move(backend), device)) return false;
        return QTest::qWaitFor([&] { return session.framesProcessed() >= 2; }, 5000);
    }
};

int countLike(const QImage& img, QRect area, const std::function<bool(QColor)>& like) {
    int n = 0;
    for (int y = area.top(); y <= area.bottom(); y++)
        for (int x = area.left(); x <= area.right(); x++)
            if (like(img.pixelColor(x, y))) n++;
    return n;
}

QImage paint(const PlotModel& plot, QSize size, std::optional<QPointF> pointer = std::nullopt) {
    QImage img(size, QImage::Format_RGB32);
    img.fill(Qt::black);
    QPainter p(&img);
    plot.paint(p, QSizeF(size), pointer);
    return img;
}

}  // namespace

class TestPlots : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("ircam-tests"));  // QSettings on Windows needs one
        QCoreApplication::setApplicationName(QStringLiteral("plots"));
    }
    void init() { QSettings().clear(); }

    void feedsOnlyWhileActive() {  // "2D Plot Data": only while the plot window is shown
        Rig r;
        PlotModel plot(&r.session, &r.sources, &r.logger);
        QVERIFY(r.start());
        QTest::qWait(200);
        QCOMPARE(plot.data().sample(0, 999), 0.0f);
        QCOMPARE(plot.data().renderOffset(0), 1000);
        QSignalSpy frames(&r.session, &LiveSession::frameProcessed);
        plot.setActive(true);
        QTRY_VERIFY_WITH_TIMEOUT(frames.size() >= 3, 3000);
        r.session.setRunning(false);
        QTest::qWait(100);
        QCOMPARE(plot.data().sample(0, 999), float(r.session.lastFrame()->maximum));  // set 1: Maximum Temp
        QCOMPARE(plot.data().sample(1, 999), float(r.session.lastFrame()->minimum));  // set 2: Minimum Temp
        QCOMPARE(plot.data().renderOffset(0), 1000 - int(frames.size()));  // one sample revealed per frame
        QVERIFY(!plot.data().enabled(3));                       // set 4 is not ticked
        r.session.close();
    }

    void untickHidesHistory() {  // RMH_ThermalViewer_Enable2DPlotDataSet
        Rig r;
        PlotModel plot(&r.session, &r.sources, &r.logger);
        plot.setActive(true);
        QVERIFY(r.start());
        QTRY_VERIFY_WITH_TIMEOUT(plot.data().renderOffset(0) < 995, 3000);
        r.logger.setSet(0, QStringLiteral("enabled"), false);
        QVERIFY(!plot.data().enabled(0));
        QCOMPARE(plot.data().renderOffset(0), 1000);
        r.logger.setSet(0, QStringLiteral("enabled"), true);
        QVERIFY(plot.data().enabled(0));
        r.session.close();
    }

    void settingsAndDefaults() {
        Rig r;
        {
            PlotModel plot(&r.session, &r.sources, &r.logger);
            QCOMPARE(plot.xTicks(), 25);
            QCOMPARE(plot.yTicks(), 10);
            QVERIFY(plot.showBox());
            QVERIFY(plot.showGrid());
            QVERIFY(!plot.cursorReadout());
            QCOMPARE(plot.xTickChoices(), QVariantList({5, 10, 20, 25, 50}));
            QCOMPARE(plot.yTickChoices(), QVariantList({5, 10, 15, 20, 25, 30}));
            plot.setXTicks(7);  // not one of the menu's
            QCOMPARE(plot.xTicks(), 25);
            plot.setXTicks(50);
            plot.setYTicks(30);
            plot.setShowBox(false);
            plot.setShowGrid(false);
        }
        PlotModel again(&r.session, &r.sources, &r.logger);  // remembered
        QCOMPARE(again.xTicks(), 50);
        QCOMPARE(again.yTicks(), 30);
        QVERIFY(!again.showBox());
        QVERIFY(!again.showGrid());
    }

    void legendFollowsSets() {  // RMH_ThermalViewer_Update2DPlotLegendLabels
        Rig r;
        PlotModel plot(&r.session, &r.sources, &r.logger);
        QCOMPARE(plot.legend().size(), 3);
        QCOMPARE(plot.legend()[2].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Center Temp"));
        QCOMPARE(plot.legend()[2].toMap().value(QStringLiteral("color")).value<QColor>(), QColor(0, 255, 0));
        r.logger.setSet(1, QStringLiteral("enabled"), false);
        r.logger.setSet(5, QStringLiteral("enabled"), true);  // Line 1 Max Temp
        QCOMPARE(plot.legend().size(), 3);
        QCOMPARE(plot.legend()[1].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Center Temp"));
        QCOMPARE(plot.legend()[2].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Line 1 Max Temp"));
        QCOMPARE(plot.legend()[2].toMap().value(QStringLiteral("color")).value<QColor>(), QColor(255, 0, 255));
    }

    void clearEmptiesThePlot() {  // RMH_OpenGL_Clear2DPlot
        Rig r;
        PlotModel plot(&r.session, &r.sources, &r.logger);
        plot.setActive(true);
        QVERIFY(r.start());
        QTRY_VERIFY_WITH_TIMEOUT(plot.data().renderOffset(0) < 995, 3000);
        r.session.setRunning(false);
        QTest::qWait(100);
        plot.clear();
        QCOMPARE(plot.data().renderOffset(0), 1000);
        QCOMPARE(plot.data().yMax(), ircam::Plot2DModel::kMaxReset);
        r.session.close();
    }

    // RMH_OpenGL_Render2DPlot (Task 3).
    void paintsTheOriginalLook() {
        Rig r;
        r.logger.setSet(0, QStringLiteral("width"), 3);  // a solid line even where antialiasing halves a thin one
        PlotModel plot(&r.session, &r.sources, &r.logger);
        plot.setActive(true);
        QVERIFY(r.start());
        QTRY_VERIFY_WITH_TIMEOUT(plot.data().renderOffset(0) < 950, 10000);  // 50 samples: ~35 px of line
        r.session.setRunning(false);
        QTest::qWait(100);
        const QImage img = paint(plot, QSize(800, 400));
        QCOMPARE(img.pixelColor(5, 5), QColor(35, 35, 35));     // the background
        QCOMPARE(img.pixelColor(75, 200), QColor(100, 100, 100));  // the Y axis (left padding 75)
        QCOMPARE(img.pixelColor(400, 390), QColor(100, 100, 100));  // the X axis (bottom padding 10)
        QCOMPARE(img.pixelColor(770, 200), QColor(100, 100, 100));  // the box's right side (right padding 30)
        const QRect inside(80, 45, 680, 340);
        const auto red = [](QColor c) { return c.red() > 150 && c.green() < 90 && c.blue() < 90; };  // set 1 (Red)
        QVERIFY(countLike(img, QRect(80, 36, 680, 350), red) > 10);  // Maximum Temp is the top of the range: y 40
        QVERIFY(countLike(img, inside, [](QColor c) { return c == QColor(60, 60, 60); }) > 100);  // the grid
        plot.setShowGrid(false);
        plot.setShowBox(false);
        const QImage plain = paint(plot, QSize(800, 400));
        QCOMPARE(countLike(plain, inside, [](QColor c) { return c == QColor(60, 60, 60); }), 0);
        QCOMPARE(plain.pixelColor(770, 200), QColor(35, 35, 35));  // no box
        r.session.close();
    }

    void flatRangeDrawsNothing() {  // a constant reading: the Y range is empty (the original divides by zero)
        Rig r;
        for (int i = 0; i < 3; i++) r.logger.setSet(i, QStringLiteral("enabled"), false);
        r.logger.setSet(3, QStringLiteral("enabled"), true);  // Temp Point 1: never placed, reads 0
        PlotModel plot(&r.session, &r.sources, &r.logger);
        plot.setActive(true);
        QVERIFY(r.start());
        QTRY_VERIFY_WITH_TIMEOUT(plot.data().renderOffset(3) < 990, 5000);
        r.session.setRunning(false);
        QTest::qWait(100);
        QCOMPARE(plot.data().yMax(), plot.data().yMin());
        const QImage img = paint(plot, QSize(800, 400));
        const auto yellow = [](QColor c) { return c.red() > 150 && c.green() > 150 && c.blue() < 90; };  // set 4 (Yellow)
        QCOMPARE(countLike(img, QRect(80, 45, 680, 340), yellow), 0);
        r.session.close();
    }

    void texts() {
        QCOMPARE(PlotModel::loggingText(3723456), QStringLiteral("Data Logging - Duration: 001:02:03:456"));
        QCOMPARE(PlotModel::loggingText(0), QStringLiteral("Data Logging - Duration: 000:00:00:000"));
        // 800 x 400: the plot area is x 75..770, 10..360 px from the bottom; 200 px from the bottom is 190 px up.
        QCOMPARE(PlotModel::cursorText(QPointF(100, 200), QSizeF(800, 400), 50.0f, 10.0f, QStringLiteral("°C")),
                 QStringLiteral("Temperature: 31.71 °C"));
        QCOMPARE(PlotModel::cursorText(QPointF(50, 200), QSizeF(800, 400), 50.0f, 10.0f, QStringLiteral("°F")),
                 QStringLiteral("Temperature: N/A °F"));
    }

    void cursorReadoutAndLoggingLabel() {
        Rig r;
        PlotModel plot(&r.session, &r.sources, &r.logger);
        const QImage off = paint(plot, QSize(800, 400), QPointF(300, 200));
        plot.setCursorReadout(true);
        const QImage on = paint(plot, QSize(800, 400), QPointF(300, 200));
        const auto white = [](QColor c) { return c.red() > 200 && c.green() > 200 && c.blue() > 200; };
        const QRect label(310, 175, 200, 25);  // next to the pointer (+12, -10)
        QCOMPARE(countLike(off, label, white), 0);
        QVERIFY(countLike(on, label, white) > 10);
        const auto grey = [](QColor c) { return c == QColor(60, 60, 60); };  // the idle logging label, top left
        QVERIFY(countLike(off, QRect(75, 10, 250, 20), grey) > 10);
    }

    void setChangesRedrawAtOnce() {  // final review: with live view stopped the line kept its old colour
        Rig r;
        PlotModel plot(&r.session, &r.sources, &r.logger);
        QSignalSpy updated(&plot, &PlotModel::updated);
        r.logger.setSet(0, QStringLiteral("color"), QColor(0, 0, 200));
        QCOMPARE(updated.size(), 1);
        r.logger.setSet(0, QStringLiteral("enabled"), false);
        QCOMPARE(updated.size(), 2);
    }
};

QTEST_MAIN(TestPlots)
#include "test_plots.moc"

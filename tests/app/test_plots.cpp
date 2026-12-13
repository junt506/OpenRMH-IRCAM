// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Plots screen's model and drawing (plots design 2026-12-13): the original's TempMeasGUI / RMH_OpenGL_2DPlot, fed
// from the readings, on the synthetic P2.
#include <cmath>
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

}  // namespace

class TestPlots : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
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
};

QTEST_MAIN(TestPlots)
#include "test_plots.moc"

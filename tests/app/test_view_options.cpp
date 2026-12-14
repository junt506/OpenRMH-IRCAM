// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The colour bar menu, sharpening and tools-panel options (colorbar-menu design 2026-12-14), on the synthetic P2.
#include <cmath>
#include <memory>

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "ircam/live_pipeline.h"
#include "live_session.h"
#include "status_log.h"
#include "view_options.h"

using ircam::app::LiveSession;
using ircam::app::StatusLog;
using ircam::app::ViewOptions;

namespace {

bool openSynthetic(LiveSession& session) {
    ircam::cam::SyntheticP2Backend::Options o;
    o.realtime = true;
    auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
    const auto device = backend->enumerate().front();
    if (!session.open(std::move(backend), device)) return false;
    return QTest::qWaitFor([&] { return session.framesProcessed() >= 3; }, 5000);
}

}  // namespace

class TestViewOptions : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void defaultsAsTheOriginal() {
        LiveSession session;
        StatusLog log;
        ViewOptions o(&session, &log);
        QCOMPARE(o.rangeMode(), 0);  // Auto
        QCOMPARE(o.colorBarTicks(), 15);
        QCOMPARE(o.wheelStep(), 1.0);
        QVERIFY(!o.centreTrack());
        QVERIFY(o.fullPaletteAdjust());
        QVERIFY(o.livePaletteRange());
        QVERIFY(!o.dualPaletteRange());
        QVERIFY(!o.edgeFocusAssist());
        QVERIFY(o.colorBarVisible());
        QVERIFY(o.toolsVisible());
        QVERIFY(!o.toolsUndocked());
        QCOMPARE(o.sharpeningStrength(), 1.5);
        QCOMPARE(o.sharpeningDeviation(), 2.0);
        QCOMPARE(o.tickChoices(), QVariantList({5, 10, 15, 20}));
        QCOMPARE(o.stepChoices(), QVariantList({10.0, 5.0, 1.0, 0.5, 0.2, 0.1}));
    }

    void rangeModesAsTheOriginal() {  // autoToolStripMenuItem_Click, manual..., manualHigh..., manualLow...
        LiveSession session;
        StatusLog log;
        ViewOptions o(&session, &log);
        o.setRangeMode(1);  // no camera: nothing crashes, the mode is kept
        QVERIFY(session.settings().range.manual);
        QVERIFY(openSynthetic(session));
        session.setRunning(false);
        QTest::qWait(100);
        auto& bar = session.pipeline()->colorBar();
        bar.wheel(120, 10.0f);  // an offset to be reset
        o.setRangeMode(2);  // Manual High Range
        const auto& r = session.settings().range;
        QVERIFY(!r.manual && r.manualHigh && !r.manualLow);
        QCOMPARE(session.settings().manualMax, session.lastFrame()->maximum);
        QCOMPARE(session.settings().manualMin, session.lastFrame()->minimum);
        QCOMPARE(bar.maxOffset(), 0.0f);
        QCOMPARE(bar.minOffset(), 0.0f);
        o.setRangeMode(3);
        QVERIFY(session.settings().range.manualLow && !session.settings().range.manualHigh);
        o.setRangeMode(0);
        QVERIFY(!session.settings().range.manual && !session.settings().range.manualHigh && !session.settings().range.manualLow);
        o.setRangeMode(7);  // not a mode
        QCOMPARE(o.rangeMode(), 0);
        session.close();
    }

    void manualRangeFromTheDialog() {  // ColorBarRangeDialog: SetColorBarTempRangesButton / ApplyValueButton
        LiveSession session;
        StatusLog log;
        ViewOptions o(&session, &log);
        QVERIFY(openSynthetic(session));
        o.setRangeMode(1);
        session.pipeline()->colorBar().wheel(120, 10.0f);
        o.setManualRange(40.5, 12.25);
        QCOMPARE(session.settings().manualMax, 40.5);
        QCOMPARE(session.settings().manualMin, 12.25);
        QCOMPARE(session.pipeline()->colorBar().maxOffset(), 0.0f);
        o.rangeDialogAlreadyOpen();
        QCOMPARE(log.lines().last().text, QStringLiteral("Colorbar Range Dialog Is Already Open!"));
        session.close();
    }

    void choicesAndRanges() {
        LiveSession session;
        StatusLog log;
        ViewOptions o(&session, &log);
        o.setColorBarTicks(7);
        QCOMPARE(o.colorBarTicks(), 15);
        o.setColorBarTicks(20);
        QCOMPARE(o.colorBarTicks(), 20);
        o.setWheelStep(3.0);
        QCOMPARE(o.wheelStep(), 1.0);
        o.setWheelStep(0.2);
        QCOMPARE(o.wheelStep(), 0.2);
        o.setSharpeningStrength(12);
        QCOMPARE(o.sharpeningStrength(), 10.0);
        o.setSharpeningDeviation(0.1);
        QCOMPARE(o.sharpeningDeviation(), 0.2);
    }

    void optionsReachThePipeline() {
        LiveSession session;
        StatusLog log;
        ViewOptions o(&session, &log);
        o.setWheelStep(5.0);
        o.setSharpeningDeviation(0.8);
        QVERIFY(openSynthetic(session));  // a camera opened after the choice
        QCOMPARE(session.pipeline()->colorBar().wheelStep(), 5.0f);
        QCOMPARE(session.pipeline()->sharpeningSigma(), 0.8f);
        o.setWheelStep(0.1);
        QCOMPARE(session.pipeline()->colorBar().wheelStep(), 0.1f);
        o.setSharpeningStrength(4.0);
        QCOMPARE(session.settings().sharpeningStrength, 4.0f);
        o.setEdgeFocusAssist(true);
        QVERIFY(session.settings().showUnsharpMask);
        o.setFullPaletteAdjust(false);
        QVERIFY(!session.settings().adaptFullPaletteRange);
        o.setLivePaletteRange(false);
        QVERIFY(!session.settings().livePaletteRangeScaling);
        o.setDualPaletteRange(true);
        QVERIFY(session.settings().dualPaletteRangeScaling);
        session.close();
    }

    void toolsPanelToggleAndUndock() {  // toggleToolsPanelVisibility..., undockToolsPanel...
        LiveSession session;
        StatusLog log;
        ViewOptions o(&session, &log);
        o.toggleToolsPanel();
        QVERIFY(!o.toolsVisible());
        o.toggleToolsPanel();
        QVERIFY(o.toolsVisible());
        o.undockTools();
        QVERIFY(o.toolsUndocked());
        o.toggleToolsPanel();  // undocked: only the warning
        QVERIFY(o.toolsUndocked());
        QCOMPARE(log.lines().last().text, QStringLiteral("Live View Tools Panel Is Undocked."));
        o.toolsWindowClosed();  // the tools come back to the rail
        QVERIFY(!o.toolsUndocked());
        QVERIFY(o.toolsVisible());
    }

    void manualModeBeforeACameraStartsFromItsFirstFrame() {  // final review I-1: a flat 0..0 range otherwise
        LiveSession session;
        StatusLog log;
        ViewOptions o(&session, &log);
        o.setRangeMode(1);
        QVERIFY(openSynthetic(session));
        session.setRunning(false);
        QTest::qWait(100);
        QVERIFY(session.settings().manualMax > session.settings().manualMin);
        QVERIFY(std::abs(session.settings().manualMax - session.lastFrame()->maximum) < 3.0);  // seeded from the first frame
        session.close();
        QVERIFY(openSynthetic(session));  // reopened: the wheel step and the deviation are applied again
        o.setWheelStep(5.0);
        o.setSharpeningDeviation(0.6);
        session.close();
        QVERIFY(openSynthetic(session));
        QCOMPARE(session.pipeline()->colorBar().wheelStep(), 5.0f);
        QCOMPARE(session.pipeline()->sharpeningSigma(), 0.6f);
        session.close();
    }

    void outOfRangeMessage() {  // UpdateColorBarTempRangeDialogValues
        LiveSession session;
        StatusLog log;
        ViewOptions o(&session, &log);
        o.rangeValuesOutOfRange();
        QCOMPARE(log.lines().last().text, QStringLiteral("Values Entered Were to Large Or To Low!"));
        QCOMPARE(log.lines().last().type, ircam::StatusType::Error);
    }
};

QTEST_MAIN(TestViewOptions)
#include "test_view_options.moc"

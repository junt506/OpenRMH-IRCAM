// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The live view's measurement elements (spots TM1-TM10, lines 1-5, ROIs 1-10, cursor) with the original's rules.
#include <cmath>
#include <memory>

#include <QSignalSpy>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "ircam/line_analysis.h"
#include "ircam/measurements.h"
#include "ircam/text_format.h"
#include "live_session.h"
#include "live_view.h"
#include "measurement_model.h"
#include "status_log.h"
#include "tool_controller.h"
#include "undo_history.h"

using ircam::app::ElementKind;
using ircam::app::LiveSession;
using ircam::app::MeasurementModel;

namespace {

constexpr int kSpot = int(ElementKind::Spot), kLine = int(ElementKind::Line), kRoi = int(ElementKind::Roi);

struct Rig {
    LiveSession session;
    ircam::app::StatusLog log;
    MeasurementModel model{&session, &log};
    ircam::app::ToolController tools{&session, &log};
    Rig() { tools.setMeasurements(&model); }
    bool start() {
        ircam::cam::SyntheticP2Backend::Options o;
        o.realtime = true;
        auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
        const auto device = backend->enumerate().front();
        if (!session.open(std::move(backend), device)) return false;
        if (!QTest::qWaitFor([&] { return session.framesProcessed() >= 2; }, 5000)) return false;
        session.setRunning(false);
        QTest::qWait(50);
        return true;
    }
    ircam::LiveFrame frame() { return *session.lastFrame(); }
};

}  // namespace

class TestMeasurements : public QObject {
    Q_OBJECT
private slots:
    void invalidKindsAreIgnored() {
        Rig r;
        QVERIFY(r.start());
        for (int kind : {-1, 3, 42}) {
            QCOMPARE(r.model.add(kind), -1);
            r.model.remove(kind, 0);
            r.model.removeAll(kind);
            r.model.bringToFront(kind, 0);
            QVERIFY(r.model.order(kind).isEmpty());
            QCOMPARE(r.model.countOf(kind), 0);
        }
        QCOMPARE(r.model.add(kSpot), 0);  // the real kinds still work
    }

    void spotsTakeDistinctColours() {
        Rig r;
        QVERIFY(r.start());
        const QList<QColor> expected{QColor(0xd4, 0xff, 0x3a), QColor(0xff, 0x3a, 0xd4), QColor(0x3a, 0xe8, 0xff)};
        for (int i = 0; i < 3; i++) {
            QCOMPARE(r.model.add(kSpot), i);
            QCOMPARE(MeasurementModel::distinctColour(i), expected[i]);
        }
        QCOMPARE(MeasurementModel::distinctColour(9), QColor(0xb4, 0x8c, 0xff));
        for (int i = 0; i < 3; i++) QCOMPARE(r.model.spot(i).value(QStringLiteral("colour")).value<QColor>(), expected[i]);
        r.model.bringToFront(kSpot, 1);
        QVERIFY(r.model.spot(1).value(QStringLiteral("selected")).toBool());
        QVERIFY(!r.model.spot(0).value(QStringLiteral("selected")).toBool());
        QCOMPARE(r.model.spot(1).value(QStringLiteral("colour")).value<QColor>(), expected[1]);  // selection keeps the colour
    }

    void classicColoursRestoreSelectedAndPassive() {
        Rig r;
        QVERIFY(r.start());
        r.model.add(kSpot);
        r.model.add(kSpot);
        r.model.bringToFront(kSpot, 0);
        r.model.setProperty("classicColours", true);
        QCOMPARE(r.model.spot(0).value(QStringLiteral("colour")).value<QColor>(), r.model.property("spotSelected").value<QColor>());
        QCOMPARE(r.model.spot(1).value(QStringLiteral("colour")).value<QColor>(), r.model.property("spotPassive").value<QColor>());
        r.model.setProperty("spotPassive", QColor(1, 2, 3));
        QCOMPARE(r.model.spot(1).value(QStringLiteral("colour")).value<QColor>(), QColor(1, 2, 3));
        r.model.setProperty("classicColours", false);  // the distinct colours again, the passive colour kept for later
        QCOMPARE(r.model.spot(1).value(QStringLiteral("colour")).value<QColor>(), MeasurementModel::distinctColour(1));
    }

    void undoAndRedoElementChanges() {
        Rig r;
        QVERIFY(r.start());
        ircam::app::UndoHistory undo(&r.model, &r.session, &r.log);
        r.model.setUndo(&undo);
        QVERIFY(!undo.canUndo());
        QCOMPARE(r.model.add(kSpot), 0);
        r.model.checkpoint(QStringLiteral("move TM1"));
        r.model.moveSpot(0, QPointF(50, 60));
        QCOMPARE(r.model.add(kRoi), 0);
        r.model.removeAllElements();
        QCOMPARE(r.model.countOf(kSpot) + r.model.countOf(kRoi), 0);
        auto spotPos = [&] { return r.model.spot(0).value(QStringLiteral("pos")).toPointF(); };
        QVERIFY(undo.undo());  // the delete
        QCOMPARE(r.model.countOf(kSpot), 1);
        QCOMPARE(r.model.countOf(kRoi), 1);
        QCOMPARE(spotPos(), QPointF(50, 60));
        QVERIFY(undo.undo());  // the ROI
        QCOMPARE(r.model.countOf(kRoi), 0);
        QVERIFY(undo.undo());  // the move
        QCOMPARE(spotPos(), QPointF(128, 96));
        QVERIFY(undo.undo());  // the add
        QCOMPARE(r.model.countOf(kSpot), 0);
        QVERIFY(!undo.undo());
        for (int i = 0; i < 4; i++) QVERIFY(undo.redo());
        QCOMPARE(r.model.countOf(kSpot) + r.model.countOf(kRoi), 0);
        QVERIFY(!undo.redo());
        QVERIFY(undo.undo());
        QVERIFY(undo.canRedo());
        r.model.add(kLine);  // a new action clears the redo history
        QVERIFY(!undo.canRedo());
        QVERIFY(r.log.lines().last().text.contains(QStringLiteral("Undo: delete all")));
    }

    void undoSkipsUnchangedCheckpoints() {
        Rig r;
        QVERIFY(r.start());
        ircam::app::UndoHistory undo(&r.model, &r.session, &r.log);
        r.model.setUndo(&undo);
        r.model.add(kSpot);
        r.model.checkpoint(QStringLiteral("move TM1"));  // a click without a move
        r.model.bringToFront(kSpot, 0);                   // selection alone is not a change
        r.model.checkpoint(QStringLiteral("move TM1"));
        r.model.moveSpot(0, QPointF(30, 30));
        QVERIFY(undo.undo());
        QCOMPARE(r.model.spot(0).value(QStringLiteral("pos")).toPointF(), QPointF(128, 96));
        QVERIFY(undo.undo());  // straight to before the add
        QCOMPARE(r.model.countOf(kSpot), 0);
    }

    void undoReclampsAfterAFrameSizeChange() {
        Rig r;
        QVERIFY(r.start());
        ircam::app::UndoHistory undo(&r.model, &r.session, &r.log);
        r.model.setUndo(&undo);
        r.model.add(kSpot);
        r.model.moveSpot(0, QPointF(200, 150));
        r.model.checkpoint(QStringLiteral("move TM1"));
        r.model.moveSpot(0, QPointF(10, 10));
        r.session.noteFrameSize(QSize(160, 120));
        QVERIFY(undo.undo());
        QCOMPARE(r.model.spot(0).value(QStringLiteral("pos")).toPointF(), QPointF(159, 119));
    }

    void noOpCheckpointsKeepRedoAndDepth() {
        Rig r;
        QVERIFY(r.start());
        ircam::app::UndoHistory undo(&r.model, &r.session, &r.log);
        r.model.setUndo(&undo);
        r.model.add(kSpot);
        QVERIFY(undo.undo());
        QVERIFY(undo.canRedo());
        r.model.checkpoint(QStringLiteral("move TM1"));  // a click that changes nothing
        QVERIFY(undo.canRedo());
        QVERIFY(undo.redo());
        QCOMPARE(r.model.countOf(kSpot), 1);
        for (int i = 0; i < 300; i++) r.model.checkpoint(QStringLiteral("move TM1"));  // select-clicks
        QVERIFY(undo.undo());  // the add is still in the history
        QCOMPARE(r.model.countOf(kSpot), 0);
    }

    void addsTakeTheFirstFreeIndexUpToTheLimit() {
        Rig r;
        QVERIFY(r.start());
        for (int i = 0; i < 10; i++) QCOMPARE(r.model.add(kSpot), i);
        QCOMPARE(r.model.add(kSpot), -1);
        QVERIFY(r.model.refused(ElementKind::Spot));
        QCOMPARE(r.log.lines().back().text, QStringLiteral("Maximum Number Of Temperature Measurements Reached!"));
        QCOMPARE(r.log.lines().back().type, ircam::StatusType::Warning);
        r.model.remove(kSpot, 3);
        QCOMPARE(r.model.count(ElementKind::Spot), 9);
        QVERIFY(!r.model.refused(ElementKind::Spot));
        QCOMPARE(r.model.add(kSpot), 3);
    }

    void limitsAndMessagesForLinesAndRois() {
        Rig r;
        QVERIFY(r.start());
        for (int i = 0; i < 5; i++) QCOMPARE(r.model.add(kLine), i);
        QCOMPARE(r.model.add(kLine), -1);
        QCOMPARE(r.log.lines().back().text, QStringLiteral("Maximum Number Of Lines Reached!"));
        for (int i = 0; i < 10; i++) QCOMPARE(r.model.add(kRoi), i);
        QCOMPARE(r.model.add(kRoi), -1);
        QCOMPARE(r.log.lines().back().text, QStringLiteral("Maximum Number Of ROI Reached!"));
        r.model.removeAll(kRoi);
        QCOMPARE(r.model.count(ElementKind::Roi), 0);
        r.model.removeAllElements();
        QCOMPARE(r.model.count(ElementKind::Line), 0);
    }

    void newElementsStartWhereTheOriginalPutsThem() {
        Rig r;
        QVERIFY(r.start());
        const int s = r.model.add(kSpot), l = r.model.add(kLine), q = r.model.add(kRoi);
        QCOMPARE(r.model.spot(s).value(QStringLiteral("pos")).toPointF(), QPointF(128, 96));
        QCOMPARE(r.model.line(l).value(QStringLiteral("p0")).toPointF(), QPointF(78, 96));
        QCOMPARE(r.model.line(l).value(QStringLiteral("p1")).toPointF(), QPointF(178, 96));
        // InitialRectWidth = 48 x (256/384 + 192/288)/2 = 32; height = 32 x 192/256 = 24.
        QCOMPARE(r.model.roi(q).value(QStringLiteral("rect")).toRectF(), QRectF(10, 10, 32, 24));
    }

    void spotReadingAndLabelFollowTheFrameAndUnit() {
        Rig r;
        QVERIFY(r.start());
        const int s = r.model.add(kSpot);
        r.model.moveSpot(s, QPointF(40.6, 30.2));
        ircam::LiveFrame f = r.frame();
        const double expected = ircam::spotTemperature(r.session.pipeline()->camera(), f.thermal.data(), f.width, f.height, 40.6, 30.2, 1.0f, 0.0f);
        QCOMPARE(r.model.spot(s).value(QStringLiteral("value")).toDouble(), expected);
        QCOMPARE(r.model.spot(s).value(QStringLiteral("label")).toString(),
                 QStringLiteral("TM1: ") + QString::fromStdString(ircam::formatDotNetFixed(expected, 3)) + QStringLiteral(" °C"));
        r.tools.press(ircam::app::ToolController::UnitF);  // stopped: no new frame
        QVERIFY(r.model.spot(s).value(QStringLiteral("label")).toString().endsWith(QStringLiteral(" °F")));
        QCOMPARE(r.model.spot(s).value(QStringLiteral("value")).toDouble(), expected * 1.8f + 32.0f);
    }

    void roiAndLineReadingsMatchTheCore() {
        Rig r;
        QVERIFY(r.start());
        r.model.add(kRoi);
        r.model.add(kRoi);
        r.model.add(kRoi);
        const int q = r.model.add(kRoi);  // index 3: "ROI 4"
        r.model.setRoi(q, QRectF(100, 60, 40, 30));
        const int l = r.model.add(kLine);
        r.model.moveLine(l, QPointF(20, 20), QPointF(200, 150));
        ircam::LiveFrame f = r.frame();
        auto* cam = r.session.pipeline()->camera();
        const ircam::RoiStatistics rs = ircam::roiStatistics(cam, f.thermal.data(), f.width, f.height, 100, 60, 40, 30, 1.0f, 0.0f);
        const QVariantMap roi = r.model.roi(q);
        QCOMPARE(roi.value(QStringLiteral("title")).toString(), QStringLiteral("ROI 4"));
        QCOMPARE(roi.value(QStringLiteral("max")).toDouble(), rs.max);
        QCOMPARE(roi.value(QStringLiteral("maxPos")).toPointF(), QPointF(rs.maxX, rs.maxY));
        QCOMPARE(roi.value(QStringLiteral("maxLabel")).toString(), ircam::app::LiveView::temperatureLabel("Max", rs.max, QStringLiteral("°C")));
        QCOMPARE(roi.value(QStringLiteral("minLabel")).toString(), ircam::app::LiveView::temperatureLabel("Min", rs.min, QStringLiteral("°C")));
        const ircam::LineSpecs spec = ircam::linePixelCoordinates(20, 20, 200, 150);
        const ircam::LineStatistics ls = ircam::lineStatistics(cam, f.thermal.data(), spec, 0, f.width, f.height,
                                                               double(f.width) / f.height, 1.0f, 0.0f);
        const QVariantMap line = r.model.line(l);
        QCOMPARE(line.value(QStringLiteral("max")).toDouble(), ls.max);
        QCOMPARE(line.value(QStringLiteral("average")).toDouble(), ls.average);
        QCOMPARE(line.value(QStringLiteral("maxPos")).toPointF(), QPointF(ls.maxX, ls.maxY));
        QCOMPARE(line.value(QStringLiteral("minLabel")).toString(), ircam::app::LiveView::temperatureLabel("Min", ls.min, QStringLiteral("°C")));
    }

    void movesAreClampedInsideTheImage() {
        Rig r;
        QVERIFY(r.start());
        const int s = r.model.add(kSpot);
        r.model.moveSpot(s, QPointF(500, -20));
        QCOMPARE(r.model.spot(s).value(QStringLiteral("pos")).toPointF(), QPointF(255, 0));
        const int q = r.model.add(kRoi);
        r.model.setRoi(q, QRectF(250, 10, 32, 24));  // keeps its size, ends inside
        QCOMPARE(r.model.roi(q).value(QStringLiteral("rect")).toRectF(), QRectF(224, 10, 32, 24));
        r.model.setRoi(q, QRectF(30, 30, 5, 5));  // MinimumRectWidth/Height = 20 x 256/384, 20 x 192/288
        const QRectF small = r.model.roi(q).value(QStringLiteral("rect")).toRectF();
        QVERIFY(std::abs(small.width() - 20.0 * 256 / 384) < 1e-9);
        QVERIFY(std::abs(small.height() - 20.0 * 192 / 288) < 1e-9);
        const int l = r.model.add(kLine);
        r.model.moveLine(l, QPointF(-10, 50), QPointF(300, 400));
        QCOMPARE(r.model.line(l).value(QStringLiteral("p0")).toPointF(), QPointF(0, 50));
        QCOMPARE(r.model.line(l).value(QStringLiteral("p1")).toPointF(), QPointF(255, 191));
    }

    void bringToFrontOrdersBackToFront() {
        Rig r;
        QVERIFY(r.start());
        r.model.add(kSpot);
        r.model.add(kSpot);
        r.model.add(kSpot);
        QCOMPARE(r.model.order(kSpot), QVariantList({0, 1, 2}));
        r.model.bringToFront(kSpot, 0);
        QCOMPARE(r.model.order(kSpot), QVariantList({1, 2, 0}));
        r.model.setProperty("classicColours", true);  // the original's selected / passive colours
        QCOMPARE(r.model.spot(0).value(QStringLiteral("colour")).value<QColor>(), QColor(0, 255, 0));    // selected
        QCOMPARE(r.model.spot(1).value(QStringLiteral("colour")).value<QColor>(), QColor(255, 255, 255));  // passive
        r.model.remove(kSpot, 2);
        QCOMPARE(r.model.order(kSpot), QVariantList({1, 0}));
    }

    void cursorLabel() {
        Rig r;
        QVERIFY(r.start());
        QVERIFY(!r.model.cursorEnabled());
        r.model.setCursor(QPointF(50, 60));
        QVERIFY(r.model.cursorLabel().isEmpty());  // the tool is off
        r.model.setCursorEnabled(true);
        r.model.setCursor(QPointF(50, 60));
        ircam::LiveFrame f = r.frame();
        const double t = ircam::spotTemperature(r.session.pipeline()->camera(), f.thermal.data(), f.width, f.height, 50, 60, 1.0f, 0.0f);
        // The legacy label: DisplayString + ": X: " + CursorTrackXPos + " Y: " + CursorTrackYPos (whole pixels).
        QCOMPARE(r.model.cursorLabel(), ircam::app::LiveView::temperatureLabel("Temp", t, QStringLiteral("°C")) + QStringLiteral(": X: 50 Y: 60"));
        r.model.setCursor(QPointF(50.8, 60.3));
        QCOMPARE(r.model.cursorLabel(), ircam::app::LiveView::temperatureLabel("Temp", t, QStringLiteral("°C")) + QStringLiteral(": X: 50 Y: 60"));
        r.model.clearCursor();
        QVERIFY(r.model.cursorLabel().isEmpty());
    }

    void rotationStepsLikeTheOriginal() {
        LiveSession s;
        QSignalSpy changed(&s, &LiveSession::stateChanged);
        QCOMPARE(s.rotation(), 0);
        QVERIFY(!s.wheelRotation());
        QVERIFY(!s.splitView());
        s.rotateCw();  // RMH_OpenGL_RotateLiveViewCW: -90, below 0 wraps to 270
        QCOMPARE(s.rotation(), 270);
        s.rotateCw();
        QCOMPARE(s.rotation(), 180);
        s.rotateCcw();  // +90, past 270 wraps to 0
        QCOMPARE(s.rotation(), 270);
        s.rotateCcw();
        QCOMPARE(s.rotation(), 0);
        s.rotateCcw();
        QCOMPARE(s.rotation(), 90);
        QCOMPARE(changed.count(), 5);
        s.setWheelRotation(true);
        s.setSplitView(true);
        QVERIFY(s.wheelRotation() && s.splitView());
    }

    void zoomBoxDefaultsAndLocksItsAspect() {
        Rig r;
        QVERIFY(r.start());
        LiveSession& s = r.session;
        QCOMPARE(s.zoomBox(), QRectF(10, 10, 32, 24));  // InitialRectWidth x InitialRectWidth * H / W on the P2
        s.setZoomBox(QRectF(10, 10, 50, 10));  // from the width
        QCOMPARE(s.zoomBox(), QRectF(10, 10, 50, 37.5));
        s.setZoomBox(QRectF(10, 10, 10, 30), true);  // from the height
        QCOMPARE(s.zoomBox(), QRectF(10, 10, 40, 30));
        s.setZoomBox(QRectF(10, 10, 5, 5));  // below the minimum: the smallest box of the frame's aspect
        const QRectF m = s.zoomBox();
        QVERIFY2(qFuzzyCompare(m.height(), 20.0 * 192 / 288) && qFuzzyCompare(m.width(), 20.0 * 192 / 288 * 256 / 192),
                 qPrintable(QStringLiteral("%1 x %2").arg(m.width()).arg(m.height())));
        s.setZoomBox(QRectF(240, 100, 40, 30));  // past the right edge: moved in
        QCOMPARE(s.zoomBox(), QRectF(216, 100, 40, 30));
        s.setZoomBox(QRectF(0, 0, 400, 100));  // larger than the frame: the whole frame
        QCOMPARE(s.zoomBox(), QRectF(0, 0, 256, 192));
    }

    void zoomBoxCornerKeepsTheOppositeCorner() {
        Rig r;
        QVERIFY(r.start());
        LiveSession& s = r.session;
        s.setZoomBox(QRectF(40, 40, 32, 24));
        // The top-left corner dragged up and left (mostly vertically): the bottom-right corner stays.
        s.setZoomBox(QRectF(38, 20, 34, 44), true, true, true);
        const QRectF z = s.zoomBox();
        QVERIFY2(std::abs(z.right() - 72) < 1e-9 && std::abs(z.bottom() - 64) < 1e-9,
                 qPrintable(QStringLiteral("%1,%2 %3x%4").arg(z.x()).arg(z.y()).arg(z.width()).arg(z.height())));
        QVERIFY(std::abs(z.width() / z.height() - 256.0 / 192.0) < 1e-9);
        // A single right edge keeps the top left, as the original.
        s.setZoomBox(QRectF(40, 40, 50, 24));
        QCOMPARE(s.zoomBox().topLeft(), QPointF(40, 40));
    }

    void fitWrapsTheDualBoxInTheFrameAspect() {
        Rig r;
        QVERIFY(r.start());
        LiveSession& s = r.session;
        auto close = [](QRectF a, QRectF b) {
            return std::abs(a.x() - b.x()) < 1e-6 && std::abs(a.y() - b.y()) < 1e-6 && std::abs(a.width() - b.width()) < 1e-6 &&
                   std::abs(a.height() - b.height()) < 1e-6;
        };
        s.setDualBox(QRectF(100, 80, 40, 40));
        s.fitZoomToDualBox();
        QVERIFY2(close(s.zoomBox(), QRectF(120 - 80.0 / 3, 80, 160.0 / 3, 40)),
                 qPrintable(QStringLiteral("%1,%2 %3x%4").arg(s.zoomBox().x()).arg(s.zoomBox().y()).arg(s.zoomBox().width()).arg(s.zoomBox().height())));
        QVERIFY(s.zoomLinked());
        s.setDualBox(QRectF(230, 150, 26, 40));  // at the edge: inside the frame, aspect kept
        QVERIFY(s.zoomBox().right() <= 256 + 1e-9 && s.zoomBox().bottom() <= 192 + 1e-9);
        QVERIFY(std::abs(s.zoomBox().width() / s.zoomBox().height() - 256.0 / 192.0) < 1e-9);
        QVERIFY(s.zoomBox().contains(QRectF(230, 150, 26, 40)) || s.zoomBox().right() >= 255.999);
        s.setDualBox(QRectF(10, 0, 100, 192));  // taller than the frame's aspect allows: the whole frame
        QVERIFY(close(s.zoomBox(), QRectF(0, 0, 256, 192)));
    }

    void linkedZoomFollowsTheDualBox() {
        Rig r;
        QVERIFY(r.start());
        LiveSession& s = r.session;
        s.setDualBox(QRectF(100, 80, 40, 40));
        s.fitZoomToDualBox();
        s.setDualBox(QRectF(40, 40, 60, 30));
        QVERIFY(std::abs(s.zoomBox().center().x() - 70) < 1e-6 && std::abs(s.zoomBox().width() - 60) < 1e-6);
        s.restoreBoxes(s.dualBox(), QRectF(20, 20, 32, 24));  // undo of the fit: no longer fitted, so unlinked
        QVERIFY(!s.zoomLinked());
        s.fitZoomToDualBox();
        s.restoreBoxes(s.dualBox(), s.zoomBox());  // undo of something else: the fit holds, still linked
        QVERIFY(s.zoomLinked());
        s.setZoomBox(QRectF(10, 10, 32, 24));  // the user moves the zoom box: unlinked
        QVERIFY(!s.zoomLinked());
        s.setDualBox(QRectF(150, 100, 40, 40));
        QCOMPARE(s.zoomBox(), QRectF(10, 10, 32, 24));
    }

    void zoomBoxFollowsAFrameOfAnotherSize() {
        Rig r;
        QVERIFY(r.start());
        LiveSession& s = r.session;
        s.noteFrameSize(QSize(160, 120));  // never moved: the new frame's default
        QCOMPARE(s.zoomBox(), QRectF(10, 10, 20, 15));
        s.setZoomBox(QRectF(100, 80, 40, 30));
        s.noteFrameSize(QSize(80, 60));  // moved: kept, inside the new frame
        QCOMPARE(s.zoomBox(), QRectF(40, 30, 40, 30));
    }

    void rHotkeyRotatesClockwise() {
        Rig r;
        QVERIFY(r.tools.hotKey(QStringLiteral("R")));
        QCOMPARE(r.session.rotation(), 270);
        QVERIFY(r.tools.hotKey(QStringLiteral("r")));
        QCOMPARE(r.session.rotation(), 180);
    }

    void zoomReadingsAreTheRegionsExtremes() {
        Rig r;
        QVERIFY(r.start());
        QVERIFY(r.model.zoom().isEmpty());  // split view off
        r.session.setZoomBox(QRectF(60, 40, 64, 48));
        r.session.setSplitView(true);
        const ircam::LiveFrame f = r.frame();
        const ircam::RoiStatistics st = ircam::roiStatistics(r.session.pipeline()->camera(), f.thermal.data(), f.width, f.height,
                                                             60, 40, 64, 48, 1.0f, 0.0f);
        const QVariantMap z = r.model.zoom();
        QCOMPARE(z.value(QStringLiteral("max")).toDouble(), st.max);
        QCOMPARE(z.value(QStringLiteral("min")).toDouble(), st.min);
        QCOMPARE(z.value(QStringLiteral("maxPos")).toPointF(), QPointF(st.maxX, st.maxY));
        QVERIFY(z.value(QStringLiteral("maxLabel")).toString().startsWith(QStringLiteral("Max: ")));
        QVERIFY(z.value(QStringLiteral("minLabel")).toString().startsWith(QStringLiteral("Min: ")));
        r.session.setSplitView(false);
        QVERIFY(r.model.zoom().isEmpty());
    }

    void dualBoxAndElementsFollowAFrameOfAnotherSize() {
        Rig r;
        QSignalSpy sizes(&r.session, &LiveSession::frameSizeChanged);
        QVERIFY(r.start());  // two or more frames
        QCOMPARE(sizes.count(), 1);  // the first frame only
        QCOMPARE(sizes.at(0).at(0).toSize(), QSize(256, 192));
        r.session.setDualBox(QRectF(200, 150, 50, 40));
        const int s = r.model.add(kSpot);
        r.model.moveSpot(s, QPointF(250, 190));
        r.session.noteFrameSize(QSize(160, 120));  // what a smaller camera's first frame does
        QCOMPARE(sizes.count(), 2);
        const QRectF d = r.session.dualBox();
        QVERIFY2(d.right() <= 160 && d.bottom() <= 120, qPrintable(QStringLiteral("%1,%2").arg(d.right()).arg(d.bottom())));
        QCOMPARE(d.size(), QSizeF(50, 40));
        QCOMPARE(r.model.spot(s).value(QStringLiteral("pos")).toPointF(), QPointF(159, 119));
        r.session.noteFrameSize(QSize(160, 120));  // the same size again: nothing to do
        QCOMPARE(sizes.count(), 2);
    }

    void positionsSurviveACameraOfAnotherSize() {
        Rig r;
        QVERIFY(r.start());
        const int s = r.model.add(kSpot);
        r.model.moveSpot(s, QPointF(250, 190));
        const int q = r.model.add(kRoi);
        r.model.setRoi(q, QRectF(220, 160, 32, 24));
        r.model.clampTo(QSize(160, 120));  // what a smaller camera's first frame does
        QCOMPARE(r.model.spot(s).value(QStringLiteral("pos")).toPointF(), QPointF(159, 119));
        const QRectF rect = r.model.roi(q).value(QStringLiteral("rect")).toRectF();
        QVERIFY(rect.right() <= 160 && rect.bottom() <= 120);
    }

    void toolsAddElementsAndShowTheLegacyBorders() {
        Rig r;
        QVERIFY(r.start());
        using T = ircam::app::ToolController;
        const QColor magenta(255, 0, 255);
        for (int tool : {int(T::AddSpot), int(T::AddLine), int(T::AddRoi), int(T::CursorTrack), int(T::DualPalette)})
            QVERIFY2(r.tools.ported(tool), qPrintable(r.tools.controlName(tool)));
        QCOMPARE(r.tools.border(T::AddSpot), T::kIdle);
        r.tools.press(T::AddSpot);
        QCOMPARE(r.model.count(ElementKind::Spot), 1);
        QCOMPARE(r.tools.border(T::AddSpot), T::kOn);
        for (int i = 0; i < 10; i++) r.tools.press(T::AddSpot);
        QCOMPARE(r.model.count(ElementKind::Spot), 10);
        QCOMPARE(r.tools.border(T::AddSpot), magenta);
        r.model.removeAll(kSpot);
        QCOMPARE(r.tools.border(T::AddSpot), T::kIdle);
        QVERIFY(r.tools.hotKey(QStringLiteral("5")));
        QCOMPARE(r.model.count(ElementKind::Line), 1);
        QCOMPARE(r.tools.border(T::AddLine), T::kOn);
        QVERIFY(r.tools.hotKey(QStringLiteral("7")));
        QCOMPARE(r.model.count(ElementKind::Roi), 1);
        QVERIFY(r.tools.hotKey(QStringLiteral("4")));
        QCOMPARE(r.model.count(ElementKind::Spot), 1);
    }

    void cursorToolEnablesTheCursorLabel() {
        Rig r;
        QVERIFY(r.start());
        using T = ircam::app::ToolController;
        r.tools.press(T::CursorTrack);
        QVERIFY(r.model.cursorEnabled());
        QCOMPARE(r.tools.border(T::CursorTrack), T::kOn);
        r.model.setCursor(QPointF(10, 10));
        QVERIFY(r.model.cursorLabel().startsWith(QStringLiteral("Temp: ")));
        QVERIFY(r.tools.hotKey(QStringLiteral("8")));
        QVERIFY(!r.model.cursorEnabled());
        QVERIFY(r.model.cursorLabel().isEmpty());
    }

    void dualPaletteToolTogglesTheBox() {
        Rig r;
        QVERIFY(r.start());
        using T = ircam::app::ToolController;
        QVERIFY(!r.session.settings().dualPaletteEnabled);
        QCOMPARE(r.session.dualBox(), QRectF(10, 10, 32, 24));  // as the original's rectangle id 1, InitialRectWidth
        r.tools.press(T::DualPalette);
        QVERIFY(r.session.settings().dualPaletteEnabled);
        QCOMPARE(r.tools.border(T::DualPalette), T::kOn);
        r.session.setDualBox(QRectF(300, 300, 5, 5));  // kept inside, at the minimum size
        const QRectF box = r.session.dualBox();
        QVERIFY(box.right() <= 256 && box.bottom() <= 192 && box.width() >= 13.3 && box.height() >= 13.3);
        QVERIFY(r.tools.hotKey(QStringLiteral("9")));
        QVERIFY(!r.session.settings().dualPaletteEnabled);
    }

    void noCameraIsSafe() {
        LiveSession session;
        ircam::app::StatusLog log;
        MeasurementModel model(&session, &log);
        QCOMPARE(model.add(kSpot), 0);  // placed on the default 256 x 192 frame
        QCOMPARE(model.spot(0).value(QStringLiteral("pos")).toPointF(), QPointF(128, 96));
        QVERIFY(std::isnan(model.spot(0).value(QStringLiteral("value")).toDouble()));
        QCOMPARE(model.spot(0).value(QStringLiteral("label")).toString(), QStringLiteral("TM1: --"));
        model.removeAllElements();
    }
};

QTEST_MAIN(TestMeasurements)
#include "test_measurements.moc"

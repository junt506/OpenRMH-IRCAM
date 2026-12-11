// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Display-only tracker motion: the sticky choice between near-equal extremes and the spring glide.
#include <cmath>
#include <map>

#include <QTest>

#include "tracker_motion.h"

using ircam::app::Spring;
using ircam::app::StickyExtreme;

namespace {

// A scene of named spot values; every other pixel is cold.
struct Scene {
    std::map<std::pair<int, int>, double> spots;
    double at(int x, int y) const {
        const auto it = spots.find({x, y});
        return it == spots.end() ? 20.0 : it->second;
    }
};

}  // namespace

class TestTrackerMotion : public QObject {
    Q_OBJECT
private slots:
    void stickyKeepsSpotOnNearTie() {
        StickyExtreme sticky(StickyExtreme::Maximum);
        Scene s;
        s.spots[{10, 10}] = 40.00;
        s.spots[{50, 50}] = 40.05;
        auto valueAt = [&](int x, int y) { return s.at(x, y); };
        QCOMPARE(sticky.update({10, 10}, 40.00, valueAt, 1.0), QPoint(10, 10));
        // The other spot is the frame max now, only 0.05 °C hotter: stay.
        QCOMPARE(sticky.update({50, 50}, 40.05, valueAt, 1.0), QPoint(10, 10));
        s.spots[{10, 10}] = 40.06;
        QCOMPARE(sticky.update({10, 10}, 40.06, valueAt, 1.0), QPoint(10, 10));
        s.spots[{10, 10}] = 40.00;
        QCOMPARE(sticky.update({50, 50}, 40.05, valueAt, 1.0), QPoint(10, 10));
    }

    void stickySwitchesWhenClearlyHotter() {
        StickyExtreme sticky(StickyExtreme::Maximum);
        Scene s;
        s.spots[{10, 10}] = 40.00;
        s.spots[{50, 50}] = 40.15;
        auto valueAt = [&](int x, int y) { return s.at(x, y); };
        sticky.update({10, 10}, 40.00, valueAt, 1.0);
        QCOMPARE(sticky.update({50, 50}, 40.15, valueAt, 1.0), QPoint(50, 50));
    }

    void stickyThresholdScalesWithUnit() {
        // In °F (unitScale 1.8) the 0.1 °C threshold is 0.18 °F: a 0.15 °F lead keeps the spot, 0.2 °F switches.
        StickyExtreme sticky(StickyExtreme::Maximum);
        Scene s;
        s.spots[{10, 10}] = 104.00;
        s.spots[{50, 50}] = 104.15;
        auto valueAt = [&](int x, int y) { return s.at(x, y); };
        sticky.update({10, 10}, 104.00, valueAt, 1.8);
        QCOMPARE(sticky.update({50, 50}, 104.15, valueAt, 1.8), QPoint(10, 10));
        s.spots[{50, 50}] = 104.20;
        QCOMPARE(sticky.update({50, 50}, 104.20, valueAt, 1.8), QPoint(50, 50));
    }

    void stickyMinimumMirrors() {
        StickyExtreme sticky(StickyExtreme::Minimum);
        Scene s;
        s.spots[{5, 5}] = 10.00;
        s.spots[{30, 30}] = 9.95;
        auto valueAt = [&](int x, int y) { return s.spots.count({x, y}) ? s.spots.at({x, y}) : 30.0; };
        sticky.update({5, 5}, 10.00, valueAt, 1.0);
        QCOMPARE(sticky.update({30, 30}, 9.95, valueAt, 1.0), QPoint(5, 5));
        s.spots[{30, 30}] = 9.85;
        QCOMPARE(sticky.update({30, 30}, 9.85, valueAt, 1.0), QPoint(30, 30));
    }

    void stickyFollowsSpotMovingOnePixel() {
        StickyExtreme sticky(StickyExtreme::Maximum);
        Scene s;
        s.spots[{10, 10}] = 40.0;
        auto valueAt = [&](int x, int y) { return s.at(x, y); };
        sticky.update({10, 10}, 40.0, valueAt, 1.0);
        s.spots.clear();
        s.spots[{11, 10}] = 40.0;  // the same hot spot, moved one pixel
        QCOMPARE(sticky.update({11, 10}, 40.0, valueAt, 1.0), QPoint(11, 10));
        s.spots.clear();
        s.spots[{13, 12}] = 40.0;  // two more pixels: still inside the 5x5 neighbourhood
        s.spots[{80, 80}] = 40.05;  // and a near-tie far away
        QCOMPARE(sticky.update({80, 80}, 40.05, valueAt, 1.0), QPoint(13, 12));
    }

    void stickyResetTakesTheFramePixel() {
        StickyExtreme sticky(StickyExtreme::Maximum);
        Scene s;
        auto valueAt = [&](int x, int y) { return s.at(x, y); };
        sticky.update({1, 1}, 20.0, valueAt, 1.0);
        sticky.reset();
        QCOMPARE(sticky.update({9, 9}, 20.0, valueAt, 1.0), QPoint(9, 9));
    }

    void springSettlesInTwoFrames() {
        Spring spring;
        spring.snap({0, 0});
        spring.setTarget({10, 0});
        QPointF p;
        const double dt = 1.0 / 144.0;
        for (double t = 0; t < 0.08 - 1e-9; t += dt) p = spring.step(dt);
        QVERIFY2(std::abs(p.x() - 10.0) < 0.2, qPrintable(QString::number(p.x())));
        // Critically damped: it never overshoots.
        Spring s2;
        s2.snap({0, 0});
        s2.setTarget({10, 0});
        double maxX = 0;
        for (int i = 0; i < 288; i++) maxX = std::max(maxX, s2.step(dt).x());
        QVERIFY(maxX <= 10.0 + 1e-6);
    }

    void springMovesBetweenFrames() {
        Spring spring;
        spring.snap({0, 0});
        spring.setTarget({10, 0});
        const QPointF a = spring.step(1.0 / 144.0);
        QVERIFY(a.x() > 0.0 && a.x() < 10.0);
    }

    void springSnapsOnLongGap() {
        Spring spring;
        spring.snap({0, 0});
        spring.setTarget({10, 5});
        QCOMPARE(spring.step(0.5), QPointF(10, 5));
        QCOMPARE(spring.position(), QPointF(10, 5));
    }
};

QTEST_MAIN(TestTrackerMotion)
#include "test_tracker_motion.moc"

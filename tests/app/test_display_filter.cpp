// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The display-only temporal noise filter (applied to what is drawn, never to measurements).
#include <cmath>
#include <random>
#include <vector>

#include <QTest>

#include "display_filter.h"

using ircam::app::TemporalDenoise;

namespace {

double stddev(const std::vector<std::uint16_t>& v) {
    double mean = 0;
    for (auto x : v) mean += x;
    mean /= double(v.size());
    double var = 0;
    for (auto x : v) var += (x - mean) * (x - mean);
    return std::sqrt(var / double(v.size()));
}

}  // namespace

class TestDisplayFilter : public QObject {
    Q_OBJECT
private slots:
    void stillSceneNoiseIsReduced() {
        // A flat 8000 scene with sensor-like noise (sigma 120 of 16383).
        std::mt19937 rng(7);
        std::normal_distribution<double> noise(0.0, 120.0);
        TemporalDenoise filter;
        std::vector<std::uint16_t> frame(64 * 48), shown;
        for (int f = 0; f < 20; f++) {
            for (auto& p : frame) p = static_cast<std::uint16_t>(std::clamp(8000.0 + noise(rng), 0.0, 16383.0));
            shown = filter.apply(frame, 64, 48);
        }
        QVERIFY2(stddev(shown) < 0.6 * stddev(frame), qPrintable(QStringLiteral("%1 vs %2").arg(stddev(shown)).arg(stddev(frame))));
    }

    void realChangesPassStraightThrough() {
        // A hand moving into view: a big change shows at once, with no ghost of the old value.
        TemporalDenoise filter;
        std::vector<std::uint16_t> frame(16, 4000);
        for (int f = 0; f < 10; f++) filter.apply(frame, 4, 4);
        frame[5] = 12000;
        const auto shown = filter.apply(frame, 4, 4);
        QCOMPARE(shown[5], std::uint16_t(12000));
        QCOMPARE(shown[0], std::uint16_t(4000));
    }

    void firstFrameAndSizeChangeShowAsIs() {
        TemporalDenoise filter;
        std::vector<std::uint16_t> a(16, 1000), b(25, 3000);
        QCOMPARE(filter.apply(a, 4, 4), a);
        QCOMPARE(filter.apply(b, 5, 5), b);  // a new size starts over
        filter.reset();
        std::vector<std::uint16_t> c(25, 2000);
        QCOMPARE(filter.apply(c, 5, 5), c);
    }

    void smallChangesSettleWithinAFewFrames() {
        TemporalDenoise filter;
        std::vector<std::uint16_t> frame(4, 5000);
        filter.apply(frame, 2, 2);
        std::fill(frame.begin(), frame.end(), 5200);  // below the motion threshold: smoothed
        std::vector<std::uint16_t> shown;
        for (int f = 0; f < 6; f++) shown = filter.apply(frame, 2, 2);
        QVERIFY(std::abs(int(shown[0]) - 5200) <= 20);
    }
};

QTEST_MAIN(TestDisplayFilter)
#include "test_display_filter.moc"

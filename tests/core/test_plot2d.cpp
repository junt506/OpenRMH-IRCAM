// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Plot2DModel against the author's OpenGL2DPlot data handling (src/RMH_OpenGL_2DPlot.h).

#include "doctest.h"

#include "ircam/plot2d.h"

using ircam::Plot2DModel;

TEST_CASE("2D plot: points shift in only for enabled sets; bad indices are ignored (D29)") {
    Plot2DModel m;
    m.addPoint(5.0f, 0);  // not enabled
    CHECK(m.sample(0, Plot2DModel::kLength - 1) == 0.0f);
    m.enable(0, true);
    m.addPoint(5.0f, 0);
    m.addPoint(6.0f, 0);
    CHECK(m.sample(0, Plot2DModel::kLength - 1) == 6.0f);
    CHECK(m.sample(0, Plot2DModel::kLength - 2) == 5.0f);
    CHECK(m.sample(0, Plot2DModel::kLength - 3) == 0.0f);
    m.enable(10, true);  // the legacy bound lets 10 through (out of range); the port ignores it
    m.enable(-1, true);
    CHECK_FALSE(m.enabled(10));
    CHECK_FALSE(m.enabled(-1));
    m.addPoint(1.0f, 10);
}

TEST_CASE("2D plot: data appears from the right, one segment per plot pass, and the newest sample is not in max/min") {
    Plot2DModel m;
    m.enable(2, true);
    for (int i = 0; i < 5; i++) m.addPoint(10.0f + float(i), 2);  // last five samples: 10, 11, 12, 13, 14
    CHECK(m.renderOffset(2) == Plot2DModel::kLength);
    auto lines = m.plot(925.0f, 300.0f);  // offset 1000: no segment yet
    REQUIRE(lines.size() == 1);
    CHECK(lines[0].set == 2);
    CHECK(lines[0].segments.empty());
    CHECK(m.renderOffset(2) == Plot2DModel::kLength - 1);
    lines = m.plot(925.0f, 300.0f);  // offset 999: i < 999, still none
    CHECK(lines[0].segments.empty());
    lines = m.plot(925.0f, 300.0f);  // offset 998: one segment 998 -> 999
    CHECK(lines[0].segments.size() == 1);
    CHECK(m.setMax(2) == 13.0f);  // sample 998 (13) seen; 999 (14) only as a segment end
    CHECK(m.setMin(2) == 13.0f);
    for (int k = 0; k < 4; k++) m.plot(925.0f, 300.0f);  // offsets 997..994
    CHECK(m.setMax(2) == 13.0f);
    CHECK(m.setMin(2) == 0.0f);  // older samples are zeros (the arrays start zeroed)

    m.updateYRange();
    CHECK(m.yMax() == 13.0f);
    CHECK(m.yMin() == 0.0f);
}

TEST_CASE("2D plot: the Y range covers enabled sets only, and clear() resets everything") {
    Plot2DModel m;
    m.enable(0, true);
    m.enable(1, true);
    for (int i = 0; i < 3; i++) {
        m.addPoint(20.0f + float(i), 0);
        m.addPoint(-5.0f - float(i), 1);
    }
    for (int k = 0; k < 6; k++) m.plot(925.0f, 300.0f);  // reveal samples 995..999
    m.updateYRange();
    CHECK(m.yMax() == 21.0f);   // set 0: 20, 21 seen (22 is the newest)
    CHECK(m.yMin() == -6.0f);   // set 1: -5, -6 seen
    m.enable(1, false);
    m.updateYRange();
    CHECK(m.yMin() == 0.0f);    // set 0 alone: its revealed history includes zeros
    m.clear();
    CHECK(m.yMax() == Plot2DModel::kMaxReset);
    CHECK(m.yMin() == Plot2DModel::kMinReset);
    CHECK(m.renderOffset(0) == Plot2DModel::kLength);
    CHECK(m.setMax(0) == Plot2DModel::kMaxReset);
}

TEST_CASE("2D plot: axes to pixels") {
    // x 0..1000 over 925 pixels, y 10..30 over 200 pixels, plus the left/top padding.
    const auto p = Plot2DModel::toPixel(500.0f, 20.0f, 1000.0f, 0.0f, 30.0f, 10.0f, 925.0f, 200.0f);
    CHECK(p.x == doctest::Approx(75.0f + 462.5f));
    CHECK(p.y == doctest::Approx(40.0f + 100.0f));
    const auto top = Plot2DModel::toPixel(0.0f, 30.0f, 1000.0f, 0.0f, 30.0f, 10.0f, 925.0f, 200.0f);
    CHECK(top.x == doctest::Approx(75.0f));
    CHECK(top.y == doctest::Approx(40.0f));
}

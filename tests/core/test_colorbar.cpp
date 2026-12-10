// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// ColorBarModel against the author's OpenGLColorBar logic (src/RMH_OpenGL_ColorBar.h), and .NET Single formatting.

#include <string>

#include "doctest.h"

#include "ircam/colorbar.h"
#include "ircam/text_format.h"

using ircam::ColorBarModel;

TEST_CASE(".NET Single F-formatting rounds to 7 significant digits first") {
    CHECK(ircam::formatDotNetSingleFixed(1.05f, 1) == "1.1");                     // 1.0499999523... as a float
    CHECK(ircam::formatDotNetFixed(static_cast<double>(1.05f), 1) == "1.0");      // the double path differs
    CHECK(ircam::formatDotNetSingleFixed(29.999999f, 2) == "30.00");
    CHECK(ircam::formatDotNetSingleFixed(-12.345f, 2) == "-12.35");               // half away from zero
    CHECK(ircam::formatDotNetSingleFixed(0.0f, 2) == "0.00");
    CHECK(ircam::formatDotNetSingleFixed(-0.001f, 1) == "0.0");                    // a zero result has no sign
    CHECK(ircam::formatDotNetSingleFixed(123456.7f, 1) == "123456.7");
}

TEST_CASE("colour bar: range per mode, offsets and the max >= min rule") {
    ColorBarModel m;
    m.setRange(40.0f, 20.0f);  // automatic
    CHECK(m.maxRange() == 40.0f);
    CHECK(m.minRange() == 20.0f);

    m.setRangeFlags({true, false, false});  // manual: both offsets
    m.wheel(+120, 50.0);                     // upper half, wheel up: max offset +1
    m.wheel(-120, 200.0);                    // lower half, wheel down: min offset -1
    CHECK(m.maxOffset() == 1.0f);
    CHECK(m.minOffset() == -1.0f);
    m.setRange(40.0f, 20.0f);
    CHECK(m.maxRange() == 41.0f);
    CHECK(m.minRange() == 19.0f);

    m.setRangeFlags({false, true, false});  // manual high: only the max offset
    m.setRange(40.0f, 20.0f);
    CHECK(m.maxRange() == 41.0f);
    CHECK(m.minRange() == 20.0f);
    m.setRangeFlags({false, false, true});  // manual low: only the min offset
    m.setRange(40.0f, 20.0f);
    CHECK(m.maxRange() == 40.0f);
    CHECK(m.minRange() == 19.0f);
    m.setRangeFlags({true, true, false});   // any other combination: automatic
    m.setRange(40.0f, 20.0f);
    CHECK(m.maxRange() == 40.0f);
    CHECK(m.minRange() == 20.0f);

    m.setRangeFlags({true, false, false});
    m.resetOffsets();
    m.setWheelStep(0.5f);
    for (int i = 0; i < 50; i++) m.wheel(-120, 10.0);  // drag the maximum down past the minimum
    m.setRange(40.0f, 20.0f);
    CHECK(m.maxRange() == m.minRange());  // clamped: max never below min
    CHECK(m.minRange() == 20.0f);
}

TEST_CASE("colour bar: the wheel at a collapsed range moves the end itself, not the offset") {
    ColorBarModel m;
    m.setRangeFlags({true, false, false});
    m.setRange(25.0f, 25.0f);
    m.wheel(+120, 200.0);  // lower half, up, with min == max: legacy sets the min range to the max range
    CHECK(m.minOffset() == 0.0f);
    m.wheel(-120, 10.0);   // upper half, down, with max == min
    CHECK(m.maxOffset() == 0.0f);
    m.wheel(+120, 10.0);   // upper half, up: always allowed
    CHECK(m.maxOffset() == 1.0f);
}

TEST_CASE("colour bar: dragging tags, their limits and their palette positions") {
    ColorBarModel m;
    CHECK(m.tagY(ColorBarModel::kMaxTag) == 8.0);
    CHECK(m.tagY(ColorBarModel::kMinTag) == 264.0);
    CHECK(m.tagPositions().maximum == 0.0f);
    CHECK(m.tagPositions().minimum == 16384.0f);

    m.mouseDown(5.0, 9.0);  // inside the max tag (x 0..8, y 8 +- 4), 1 unit below its centre
    CHECK(m.tagBeingMoved());
    m.mouseMove(5.0, 73.0);
    CHECK(m.tagY(ColorBarModel::kMaxTag) == 72.0);  // the click offset is kept
    CHECK(m.tagPositions().maximum == 4096.0f);     // (72 - 8) * 64
    m.mouseMove(5.0, 300.0);                        // past the min tag: the max stops at the bottom, pushing the min
    CHECK(m.tagY(ColorBarModel::kMaxTag) == 256.0);
    CHECK(m.tagY(ColorBarModel::kMinTag) == 264.0);
    m.mouseUp();
    CHECK_FALSE(m.tagBeingMoved());
    m.mouseMove(5.0, 100.0);  // no button: nothing moves
    CHECK(m.tagY(ColorBarModel::kMaxTag) == 256.0);

    ColorBarModel off;
    off.mouseDown(20.0, 9.0);  // right of the tags: nothing selected
    CHECK_FALSE(off.tagBeingMoved());
    off.mouseMove(20.0, 100.0);
    CHECK(off.tagY(ColorBarModel::kMaxTag) == 8.0);

    ColorBarModel locked;
    locked.setTagMoveEnabled(false);
    locked.mouseDown(5.0, 9.0);
    locked.mouseMove(5.0, 73.0);
    CHECK(locked.tagY(ColorBarModel::kMaxTag) == 8.0);
}

TEST_CASE("colour bar: tick and tag labels") {
    ColorBarModel m;
    m.setRange(40.0f, 20.0f);
    const auto l = m.labels(3, "C");  // 5 ticks
    REQUIRE(l.ticks.size() == 5);
    CHECK(l.ticks[0] == "40.00 C");
    CHECK(l.ticks[1] == "35.0 C");
    CHECK(l.ticks[2] == "30.0 C");
    CHECK(l.ticks[3] == "25.0 C");
    CHECK(l.ticks[4] == "20.00 C");
    CHECK(l.maxTag == "MAX");  // tags at the ends of the range
    CHECK(l.minTag == "MIN");

    m.mouseDown(5.0, 8.0);
    m.mouseMove(5.0, 136.0);   // max tag to the middle: palette 8192 -> 40 - 20/16384*8192 = 30
    m.mouseUp();
    const auto mid = m.labels(3, "C");
    CHECK(mid.maxTag == "30.0C");  // no space before the unit in tag labels, as the legacy strings
    CHECK(mid.minTag == "MIN");

    ColorBarModel cold;  // negative temperatures go through the legacy (unsigned int) cast (D27)
    cold.setRange(-5.0f, -25.0f);
    const auto c = cold.labels(1, "F");
    REQUIRE(c.ticks.size() == 3);
    CHECK(c.ticks[0] == "-5.00 F");
    CHECK(c.ticks[1] == "-15.0 F");
    CHECK(c.ticks[2] == "-25.00 F");
    CHECK(c.maxTag == "MAX");
    CHECK(c.minTag == "MIN");
}

TEST_CASE("colour bar: arrow positions") {
    ColorBarModel m;
    m.setRange(40.0f, 20.0f);
    CHECK(m.arrowY(40.0f) == doctest::Approx(8.0f));
    CHECK(m.arrowY(20.0f) == doctest::Approx(264.0f));
    CHECK(m.arrowY(30.0f) == doctest::Approx(136.0f));
    CHECK(m.arrowY(50.0f) < 8.0f);  // above the bar: the widget shows the outside indicator
}

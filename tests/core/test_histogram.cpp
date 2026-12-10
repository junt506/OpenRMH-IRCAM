// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Histogram binning against the author's OpenGLHistogram routines (src/RMH_OpenGL_Histogram.h).

#include <cmath>
#include <vector>

#include "doctest.h"

#include "ircam/cameras.h"
#include "ircam/histogram.h"
#include "ircam/live_camera.h"

TEST_CASE("histogram: raw values, bin edges, and values outside the range") {
    // 5 bins over 100..200: width (200-100)/(5-1) = 25, index = (v-100)/25.
    const std::vector<std::uint16_t> raw = {100, 112, 124, 125, 149, 150, 199, 200, 99, 201, 225};
    const auto h = ircam::histogramRaw(raw, 5, 200, 100);
    REQUIRE(h.bins.size() == 5);
    CHECK(h.bins[0] == 3);  // 100, 112, 124 (index < 1)
    CHECK(h.bins[1] == 2);  // 125, 149
    CHECK(h.bins[2] == 1);  // 150
    CHECK(h.bins[3] == 1);  // 199 -> 3.96
    CHECK(h.bins[4] == 1);  // 200 -> exactly 4 (= bins - 1) is counted; 201 -> 4.04 is not, nor 99 or 225
    CHECK(h.highest == 3);
    CHECK(h.fitScale(150) == 50.0f);
}

TEST_CASE("histogram: a uniform frame (max == min) lands in bin 0 as on MSVC x64 (D28)") {
    const std::vector<std::uint16_t> flat(10, 7000);
    const auto h = ircam::histogramRaw(flat, ircam::kDefaultHistogramBins, 7000, 7000);
    CHECK(h.bins[0] == 10);
    CHECK(h.highest == 10);
    const std::vector<std::uint16_t> other = {7001};  // 1/0 = +inf: outside, not counted
    CHECK(ircam::histogramRaw(other, 8, 7000, 7000).highest == 0);
    CHECK(std::isinf(ircam::histogramRaw(other, 8, 7000, 7000).fitScale(100)));
}

TEST_CASE("histogram: temperatures and lines on a P2 (pool 4)") {
    auto cam = ircam::setupLiveCamera(ircam::kThermalMasterP2, 256, 386);
    REQUIRE(cam);
    // The environment correction is computed per frame by the live pipeline; neutral here: T = raw/64 - 273.15.
    (*cam)->ObjectEnvirTempCorrectionFactor = 1.0;
    (*cam)->ObjectEnvirTempCorrectionOffset = 0.0;
    const auto rawFor = [](double c) { return static_cast<std::uint16_t>(std::lround((c + 273.15) * 64.0)); };
    const std::vector<std::uint16_t> raw = {rawFor(21.0), rawFor(29.0), rawFor(31.0), rawFor(39.0), rawFor(50.0)};
    const auto h = ircam::histogramTemperature(**cam, raw, 3, 40.0f, 20.0f, 1.0f, 0.0f);  // width 10: 20-30, 30-40, 40
    REQUIRE(h.bins.size() == 3);
    CHECK(h.bins[0] + h.bins[1] + h.bins[2] == 4);  // 50 C is outside
    CHECK(h.bins[0] == 2);
    CHECK(h.bins[1] == 2);
    const auto f = ircam::histogramTemperature(**cam, raw, 3, 104.0f, 68.0f, 1.8f, 32.0f);  // the same in Fahrenheit
    CHECK(f.bins == h.bins);

    // The thermal image as the live pipeline extracts it (FrameThermalDataRaw: 256 x 192, row 0 first).
    std::vector<std::uint16_t> frame(std::size_t(256) * 192, rawFor(25.0));
    frame[std::size_t(10) * 256 + 7] = rawFor(35.0);  // one hot pixel at (7, 10)
    const std::vector<float> xs = {7.9f, 8.0f, 9.0f}, ys = {10.5f, 10.0f, 10.0f};  // 7.9 truncates to 7
    const auto line = ircam::histogramLine(**cam, frame.data(), xs, ys, 3, 40.0f, 20.0f, 1.0f, 0.0f);
    CHECK(line.bins[0] == 2);
    CHECK(line.bins[1] == 1);
}

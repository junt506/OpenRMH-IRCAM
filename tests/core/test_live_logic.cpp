// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Alarms, periodic triggers, the data-logging schedule, temperature lines and the histogram, against the behaviour of
// src/RMH_Application_ThermalViewer.cpp, src/RMH_OpenGL_Winforms.h and src/RMH_OpenGL_Histogram.h.

#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "doctest.h"
#include <RMH_ThermalCameraSupport_Core.h>
#include <ircam/alarms.h>
#include <ircam/data_logging.h>
#include <ircam/line_analysis.h>

using namespace ircam;
using ThermalCameraDevice::IRCameraDeviceFormat;

namespace {

constexpr unsigned kW = 256, kH = 386;

std::unique_ptr<IRCameraDeviceFormat> makeP2() {
    auto cam = std::make_unique<IRCameraDeviceFormat>();
    cam->ThermalCameraSupportPool = 4;
    cam->FrameWidth = kW;
    cam->FrameHeight = kH;
    cam->FrameMetadataSize = 194;
    cam->FrameHeightPixelOffset = 194;
    RMH_IRThermalCamera_InitIRCameraConstants(cam.get(), 4);
    RMH_IRThermalCamera_ReadCameraConfigParameters(nullptr, cam.get(), 4);
    cam->temp_shutter = cam->temp_core = 1.0;  // as RMH_IRThermalCamera_ReadCalFrameMetaData sets them for pool 4
    RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable(cam.get(), 4);  // sets the pool 4 correction factor/offset
    return cam;
}

unsigned short kelvin64(double c) { return static_cast<unsigned short>(std::lround((c + 273.15) * 64.0)); }

}  // namespace

// ------------------------------------------------------------------------------------------------ alarms

TEST_CASE("alarm types and their boundaries") {
    TemperatureAlarm a;
    a.enabled = true;
    a.low = 10.0f;
    a.high = 60.0f;

    a.type = AlarmAbove;
    updateAlarm(a, 59.999);
    CHECK_FALSE(a.triggered);
    updateAlarm(a, 60.0);
    CHECK(a.triggered);  // >=

    a.type = AlarmBelow;
    updateAlarm(a, 10.001);
    CHECK_FALSE(a.triggered);
    updateAlarm(a, 10.0);
    CHECK(a.triggered);  // <=

    a.type = AlarmWindow;
    updateAlarm(a, 30.0);
    CHECK_FALSE(a.triggered);
    updateAlarm(a, 10.0);
    CHECK(a.triggered);  // the limits themselves are outside the window
    updateAlarm(a, 60.0);
    CHECK(a.triggered);
    updateAlarm(a, std::nan(""));
    CHECK(a.triggered);  // NaN is never inside the window
    a.type = AlarmAbove;
    updateAlarm(a, std::nan(""));
    CHECK_FALSE(a.triggered);

    // Thresholds are float: 0.1f is slightly above 0.1, so 0.1 (double) is not >= it.
    a.high = 0.1f;
    updateAlarm(a, 0.1);
    CHECK_FALSE(a.triggered);
}

TEST_CASE("a disabled alarm keeps its last state; the action runs once until reset") {
    TemperatureAlarm a;
    a.enabled = true;
    a.type = AlarmAbove;
    a.action = ActionSaveSnapshot;
    updateAlarm(a, 100.0);
    REQUIRE(a.triggered);
    a.enabled = false;
    updateAlarm(a, 0.0);
    CHECK(a.triggered);                     // stale, as in the legacy app
    CHECK_FALSE(takeAlarmAction(a).has_value());  // but no action while disabled
    a.enabled = true;
    CHECK(takeAlarmAction(a) == ActionSaveSnapshot);
    CHECK_FALSE(takeAlarmAction(a).has_value());
    updateAlarm(a, 0.0);
    updateAlarm(a, 100.0);
    CHECK_FALSE(takeAlarmAction(a).has_value());  // still executed until the reset button
    resetAlarmAction(a);
    CHECK(takeAlarmAction(a) == ActionSaveSnapshot);

    TemperatureAlarm none;
    none.enabled = true;
    none.triggered = true;
    CHECK(takeAlarmAction(none) == ActionNone);  // "None" still marks the event executed
    CHECK(none.actionExecuted);
}

// ------------------------------------------------------------------------------------------------ periodic triggers

TEST_CASE("periodic triggers count 1-second ticks per event") {
    std::array<PeriodicTrigger, kPeriodicTriggerCount> ev{};
    ev[0] = {true, ActionSaveSnapshot, 3, false, 0};
    ev[2] = {true, ActionStartDataLogging, 1, true, 0};
    ev[4] = {false, ActionSaveSnapshot, 1, false, 7};

    PeriodicTick t1 = periodicTriggerTick(ev);
    REQUIRE(t1.fired.size() == 1);
    CHECK(t1.fired[0] == std::pair<int, std::uint8_t>{2, ActionStartDataLogging});
    CHECK_FALSE(ev[2].enabled);  // disable after trigger
    CHECK(ev[4].counter == 0);   // a disabled event's counter is reset
    CHECK_FALSE(t1.stopTimer);

    CHECK(periodicTriggerTick(ev).fired.empty());
    PeriodicTick t3 = periodicTriggerTick(ev);
    REQUIRE(t3.fired.size() == 1);
    CHECK(t3.fired[0] == std::pair<int, std::uint8_t>{0, ActionSaveSnapshot});
    CHECK(ev[0].enabled);
    CHECK(ev[0].counter == 0);
}

TEST_CASE("a due 'None' event disables itself; the timer stops when nothing is enabled") {
    std::array<PeriodicTrigger, kPeriodicTriggerCount> ev{};
    ev[1] = {true, ActionNone, 2, false, 0};
    CHECK_FALSE(periodicTriggerTick(ev).stopTimer);
    PeriodicTick t = periodicTriggerTick(ev);
    CHECK(t.fired.empty());
    CHECK_FALSE(ev[1].enabled);
    CHECK(t.stopTimer);

    CHECK(togglePeriodicTimer(false, true));
    CHECK_FALSE(togglePeriodicTimer(true, true));
    CHECK_FALSE(togglePeriodicTimer(false, false));  // cannot start while live view is stopped
}

// ------------------------------------------------------------------------------------------------ data logging

TEST_CASE("data-logging durations and intervals use the legacy 32-bit arithmetic") {
    CHECK(dataLogDurationMs(0, 1, 0) == 60000u);           // the default: 1 minute
    CHECK(dataLogDurationMs(719, 59, 59) == 2591999000u);  // overflowed int in the legacy expression, same result
    CHECK(dataLogIntervalMs(0.04) == 40u);                 // the default and minimum
    CHECK(dataLogIntervalMs(7200.0) == 7200000u);
    CHECK(dataLogIntervalMs(1.0) == 1000u);
    CHECK(dataLogIntervalMs(2.01) == 2009u);  // D20: 2.01 * 1000.0 = 2009.9999999999998, truncated
}

TEST_CASE("data-logging session: header, rows until duration, then stop") {
    DataLogSession s(1000, 3000, {"Maximum Temp", "Spot 1"}, ",");
    CHECK(s.header() == "Sample,Time(ms),Maximum Temp,Spot 1\n");
    const double v[] = {41.25, 20.0};
    CHECK(s.step(v) == "1,1000,41.25000,20.00000\n");
    CHECK(s.step(v) == "2,2000,41.25000,20.00000\n");
    CHECK(s.step(v) == "3,3000,41.25000,20.00000\n");
    CHECK_FALSE(s.step(v).has_value());  // 4000 >= 3000 + 1000: ends, no row
    CHECK_FALSE(s.running());
    CHECK(s.samples() == 4);
    CHECK_FALSE(s.step(v).has_value());

    DataLogSession zero(1000, 0, {}, ";");
    CHECK(zero.header() == "Sample;Time(ms)\n");
    CHECK_FALSE(zero.step({}).has_value());  // duration 0: no rows at all

    DataLogSession odd(400, 1000, {"Avg"}, "\t");
    CHECK(odd.step(v) == "1\t400\t41.25000\n");  // extra values beyond the active sets are ignored
    CHECK(odd.step(v) == "2\t800\t41.25000\n");
    CHECK(odd.step(v) == "3\t1200\t41.25000\n");  // 1200 < 1400: still written
    CHECK_FALSE(odd.step(v).has_value());

    DataLogSession stopped(1000, 60000, {"Max"}, ",");
    stopped.stop();
    CHECK_FALSE(stopped.step(v).has_value());
}

// ------------------------------------------------------------------------------------------------ lines

TEST_CASE("line pixel walk: the eight line types, end point excluded") {
    LineSpecs h = linePixelCoordinates(0, 0, 5, 0);
    CHECK(h.type == 5);
    CHECK(h.pixelLength == 5);
    CHECK(h.xs == std::vector<float>{0, 1, 2, 3, 4});
    CHECK(h.ys == std::vector<float>{0, 0, 0, 0, 0});

    CHECK(linePixelCoordinates(5, 0, 0, 0).type == 6);
    CHECK(linePixelCoordinates(5, 0, 0, 0).xs == std::vector<float>{5, 4, 3, 2, 1});
    CHECK(linePixelCoordinates(0, 0, 0, 3).type == 7);
    LineSpecs up = linePixelCoordinates(2, 3, 2, 0);
    CHECK(up.type == 8);
    CHECK(up.ys == std::vector<float>{3, 2, 1});

    LineSpecs shallow = linePixelCoordinates(0, 0, 4, 2);  // x-dominant, slope 0.5; RMH_Math_Round rounds half up
    CHECK(shallow.type == 1);
    CHECK(shallow.slope == 0.5f);
    CHECK(shallow.xs == std::vector<float>{0, 1, 2, 3});
    CHECK(shallow.ys == std::vector<float>{0, 1, 1, 2});

    LineSpecs steep = linePixelCoordinates(0, 0, 2, 4);  // y-dominant
    CHECK(steep.type == 1);
    CHECK(steep.xs == std::vector<float>{0, 1, 1, 2});
    CHECK(steep.ys == std::vector<float>{0, 1, 2, 3});

    CHECK(linePixelCoordinates(4, 0, 0, 2).type == 2);
    CHECK(linePixelCoordinates(4, 2, 0, 0).type == 3);
    CHECK(linePixelCoordinates(0, 2, 4, 0).type == 4);
    LineSpecs q3 = linePixelCoordinates(4, 2, 0, 0);
    CHECK(q3.xs == std::vector<float>{4, 3, 2, 1});
    CHECK(q3.ys == std::vector<float>{2, 2, 1, 1});  // 2, 1.5, 1, 0.5 rounded half up

    LineSpecs point = linePixelCoordinates(3, 3, 3, 3);
    CHECK(point.type == 0);
    CHECK(point.pixelLength == 0);
    CHECK(point.xs.empty());
}

TEST_CASE("line statistics: max/min/average and their positions, with unit conversion and rotation") {
    auto cam = makeP2();
    std::vector<unsigned short> raw(kW * 192, kelvin64(20.0));
    raw[5 * kW + 12] = kelvin64(80.0);
    raw[5 * kW + 15] = kelvin64(-5.0);
    const LineSpecs line = linePixelCoordinates(10, 5, 20, 5);
    const double t20 = RMH_IRThermalCamera_ReadPixelTemperature(cam.get(), kelvin64(20.0), 4);
    const double t80 = RMH_IRThermalCamera_ReadPixelTemperature(cam.get(), kelvin64(80.0), 4);
    const double tm5 = RMH_IRThermalCamera_ReadPixelTemperature(cam.get(), kelvin64(-5.0), 4);

    LineStatistics c = lineStatistics(cam.get(), raw.data(), line, 0, 256, 192, 256.0 / 192.0, 1.0f, 0.0f);
    CHECK(c.max == t80);
    CHECK(c.min == tm5);
    CHECK(c.maxX == 12);
    CHECK(c.minX == 15);
    CHECK(c.maxY == 5);
    CHECK(c.average == doctest::Approx((8 * t20 + t80 + tm5) / 10.0));
    REQUIRE(c.values.size() == 10);
    CHECK(c.values[2] == t80);

    LineStatistics f = lineStatistics(cam.get(), raw.data(), line, 0, 256, 192, 256.0 / 192.0, 1.8f, 32.0f);
    CHECK(f.max == doctest::Approx(t80 * 1.8 + 32.0));

    // 180 degrees: sample (x, y) reads native pixel (256 - x, 192 - y).
    std::vector<unsigned short> rot(kW * 192, kelvin64(20.0));
    rot[(192 - 5) * kW + (256 - 12)] = kelvin64(80.0);
    LineStatistics r = lineStatistics(cam.get(), rot.data(), line, 180, 256, 192, 256.0 / 192.0, 1.0f, 0.0f);
    CHECK(r.max == t80);
    CHECK(r.maxX == 12);

    LineStatistics empty = lineStatistics(cam.get(), raw.data(), linePixelCoordinates(3, 3, 3, 3), 0, 256, 192, 1.0, 1.0f, 0.0f);
    CHECK(empty.max == -10000.0);
    CHECK(empty.min == 10000.0);
    CHECK(std::isnan(empty.average));
}

// ------------------------------------------------------------------------------------------------ histogram

TEST_CASE("histogram binning: truncated index, top bin only at max, outside values skipped") {
    // 11 bins over [0, 100]: width 10.
    const unsigned short raw[] = {0, 9, 10, 55, 99, 100, 101, 5};
    Histogram h = histogramRaw(raw, 8, 100, 0, 11, 300);
    CHECK(h.bins[0] == 3);   // 0, 9, 5
    CHECK(h.bins[1] == 1);   // 10
    CHECK(h.bins[5] == 1);   // 55
    CHECK(h.bins[9] == 1);   // 99
    CHECK(h.bins[10] == 1);  // exactly 100
    unsigned total = 0;
    for (unsigned b : h.bins) total += b;
    CHECK(total == 7);       // 101 is outside
    CHECK(h.highest == 3);
    CHECK(h.fitScale == 100.0f);

    // Below the minimum: the int difference is negative, so the index is negative and skipped.
    const unsigned short low[] = {3};
    CHECK(histogramRaw(low, 1, 100, 50, 11).highest == 0);
    CHECK(std::isinf(histogramRaw(low, 1, 100, 50, 11).fitScale));
}

TEST_CASE("D21: max == min puts the values at that temperature into bin 0") {
    const unsigned short raw[] = {500, 500, 600};
    Histogram h = histogramRaw(raw, 3, 500, 500, 256, 10);
    CHECK(h.bins[0] == 2);   // 0/0 = NaN -> bin 0 (x86-64 legacy behaviour)
    CHECK(h.highest == 2);   // 100/0 = +inf -> skipped
}

TEST_CASE("temperature and line histograms read the same pixels as the live view") {
    auto cam = makeP2();
    std::vector<unsigned short> raw(kW * 192, kelvin64(20.0));
    for (unsigned i = 0; i < 100; ++i) raw[i] = kelvin64(30.0);
    const float t20 = static_cast<float>(RMH_IRThermalCamera_ReadPixelTemperature(cam.get(), kelvin64(20.0), 4));
    const float t30 = static_cast<float>(RMH_IRThermalCamera_ReadPixelTemperature(cam.get(), kelvin64(30.0), 4));
    Histogram h = histogramTemperature(cam.get(), raw.data(), kW * 192, t30, t20, 1.0f, 0.0f, 4, 256, 200);
    CHECK(h.bins[0] == kW * 192 - 100);
    CHECK(h.bins[255] == 100);
    CHECK(h.highest == kW * 192 - 100);

    const LineSpecs line = linePixelCoordinates(0, 0, 150, 0);  // 100 hot pixels, then 50 at 20 °C
    Histogram hl = histogramLine(cam.get(), raw.data(), line, t30, t20, 1.0f, 0.0f, 256, 200);
    CHECK(hl.bins[255] == 100);
    CHECK(hl.bins[0] == 50);
    CHECK(hl.fitScale == 2.0f);
}

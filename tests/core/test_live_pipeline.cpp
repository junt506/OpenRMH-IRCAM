// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// LivePipeline against the legacy live-view sequence (RMH_ThermalViewer_ImageProcessingSequence), on a synthetic P2
// frame (pool 4: YUYV 256x386, rows 194.. raw little-endian, row 193 the FF00 marker).

#include <algorithm>
#include <cmath>
#include <random>
#include <cstdint>
#include <vector>

#include "doctest.h"
#include <RMH_ImageProcessing_Core.h>
#include <RMH_ThermalCameraSupport_Core.h>

#include "ircam/cameras.h"
#include "ircam/live_camera.h"
#include "ircam/live_pipeline.h"
#include "ircam/palettes.h"
#include "ircam/temperature.h"

using ircam::LivePipeline;
using ircam::LiveViewSettings;

namespace {

constexpr std::uint32_t kW = 256, kH = 386, kTop = 194, kImageH = 192;

// raw(x, y) for the thermal rows: a ramp from 18000 to 20000 plus one hot and one cold pixel.
std::uint16_t rawAt(std::uint32_t x, std::uint32_t y) {
    if (x == 100 && y == 50) return 21000;
    if (x == 10 && y == 150) return 17000;
    return static_cast<std::uint16_t>(18000 + (2000u * x) / (kW - 1));
}

std::vector<std::uint8_t> p2Frame() {
    std::vector<std::uint8_t> f(std::size_t(kW) * kH * 2, 0);
    for (std::uint32_t x = 0; x < kW; x++) {
        f[(std::size_t(kTop - 1) * kW + x) * 2 + 0] = 0xFF;  // row 193 marker
        f[(std::size_t(kTop - 1) * kW + x) * 2 + 1] = 0x00;
    }
    for (std::uint32_t y = 0; y < kImageH; y++)
        for (std::uint32_t x = 0; x < kW; x++) {
            const std::uint16_t r = rawAt(x, y);
            f[(std::size_t(kTop + y) * kW + x) * 2 + 0] = static_cast<std::uint8_t>(r & 0xFF);
            f[(std::size_t(kTop + y) * kW + x) * 2 + 1] = static_cast<std::uint8_t>(r >> 8);
        }
    return f;
}

struct Fixture {
    std::unique_ptr<ThermalCameraDevice::IRCameraDeviceFormat> cam;
    std::unique_ptr<LivePipeline> pipe;
    std::vector<std::uint8_t> frame = p2Frame();
    Fixture() {
        auto c = ircam::setupLiveCamera(ircam::kThermalMasterP2, kW, kH);
        REQUIRE(c);
        cam = std::move(*c);
        pipe = std::make_unique<LivePipeline>(*cam);
        pipe->regenerateLookUpTable(frame);  // as the legacy calibrate sequence after connecting
    }
    double temp(std::uint16_t raw) { return RMH_IRThermalCamera_ReadPixelTemperature(cam.get(), raw, 4); }
};

std::size_t at(std::uint32_t x, std::uint32_t y) { return std::size_t(y) * kW + x; }

}  // namespace

TEST_CASE("live pipeline: automatic mode finds max/min/centre and spreads the raw range over 14 bits") {
    Fixture fx;
    LiveViewSettings s;
    s.sharpening = false;
    const auto& f = fx.pipe->process(fx.frame, s);
    CHECK(f.width == kW);
    CHECK(f.height == kImageH);
    CHECK(fx.cam->ObjectEnvirTempCorrectionFactor != 0.0);  // set by the look-up table step
    CHECK(f.maximum == fx.temp(21000));
    CHECK(f.minimum == fx.temp(17000));
    CHECK(f.centre == fx.temp(rawAt(kW / 2, kImageH / 2)));
    CHECK(rawAt(f.maxX, f.maxY) == 21000);  // the positions the crosshairs are drawn at
    CHECK(rawAt(f.minX, f.minY) == 17000);
    CHECK(f.agc[at(100, 50)] == 16383);
    CHECK(f.agc[at(10, 150)] == 0);
    CHECK(fx.pipe->colorBar().maxRange() == static_cast<float>(f.maximum));
    CHECK(fx.pipe->colorBar().minRange() == static_cast<float>(f.minimum));
    // Tags at the ends and "adapt full range": the formatted palette is the palette itself.
    REQUIRE(f.livePalette);
    const auto p = ircam::palette(ircam::kDefaultLivePalette);
    for (int i : {0, 1, 8000, 16382, 16383}) {
        CHECK(f.livePalette->rgb[0][i] == p.r[i]);
        CHECK(f.livePalette->rgb[2][i] == p.b[i]);
    }
    // The CPU lookup is the legacy routine on the formatted palette.
    const auto rgb = fx.pipe->mapCpu();
    REQUIRE(rgb.size() == std::size_t(kW) * kImageH * 3);
    CHECK(rgb[at(100, 50) * 3] == p.r[16383]);
}

TEST_CASE("live pipeline: readTemperatures re-reads the last frame in another unit") {
    Fixture fx;
    LiveViewSettings s;
    s.sharpening = false;
    fx.pipe->readTemperatures(1.8f, 32.0f);  // no frame yet: nothing to read
    CHECK(fx.pipe->frame().maximum == 0.0);
    fx.pipe->process(fx.frame, s);
    fx.pipe->readTemperatures(1.8f, 32.0f);
    const auto& f = fx.pipe->frame();
    // As the legacy routine: (temperature * TemperatureUnitScaleFactor) + TemperatureUnitOffsetFactor, float factors.
    CHECK(f.maximum == fx.temp(21000) * 1.8f + 32.0f);
    CHECK(f.minimum == fx.temp(17000) * 1.8f + 32.0f);
    // The same as processing the frame in that unit.
    Fixture fy;
    s.unitScale = 1.8f;
    s.unitOffset = 32.0f;
    const auto& g = fy.pipe->process(fy.frame, s);
    CHECK(g.maximum == f.maximum);
    CHECK(g.centre == f.centre);
    CHECK(g.average == f.average);
}

TEST_CASE("live pipeline: temperatureAt reads the last frame in its unit") {
    Fixture fx;
    LiveViewSettings s;
    s.sharpening = false;
    CHECK(std::isnan(fx.pipe->temperatureAt(0, 0)));  // no frame yet
    const auto& f = fx.pipe->process(fx.frame, s);
    CHECK(fx.pipe->temperatureAt(100, 50) == f.maximum);
    CHECK(fx.pipe->temperatureAt(10, 150) == f.minimum);
    fx.pipe->readTemperatures(1.8f, 32.0f);
    CHECK(fx.pipe->temperatureAt(100, 50) == fx.temp(21000) * 1.8f + 32.0f);
    CHECK(std::isnan(fx.pipe->temperatureAt(256, 0)));
    CHECK(std::isnan(fx.pipe->temperatureAt(0, 192)));
}

TEST_CASE("live pipeline: the manual ends feed the temperature AGC as the legacy calls do") {
    Fixture fx;
    LiveViewSettings s;
    s.sharpening = false;
    s.range = {true, false, false};
    s.manualMax = fx.temp(21000);
    s.manualMin = fx.temp(17000);
    auto f = fx.pipe->process(fx.frame, s);
    CHECK(f.agc[at(100, 50)] >= 16382);
    CHECK(f.agc[at(10, 150)] <= 1);

    // Manual low: the AGC maximum is the frame's maximum, whatever the bar shows.
    s.range = {false, false, true};
    s.manualMin = fx.temp(19000);
    f = fx.pipe->process(fx.frame, s);
    CHECK(f.agc[at(100, 50)] >= 16382);
    CHECK(fx.pipe->colorBar().minRange() == static_cast<float>(fx.temp(19000)));

    // Manual high with the maximum far above the frame: the hottest pixel no longer reaches the top.
    s.range = {false, true, false};
    s.manualMax = fx.temp(21000) + 20.0;
    f = fx.pipe->process(fx.frame, s);
    CHECK(f.agc[at(100, 50)] < 16000);
    CHECK(f.agc[at(10, 150)] <= 1);  // the minimum is the frame's
}

TEST_CASE("live pipeline: sharpening is on by default with the legacy static kernel") {
    Fixture fx;
    LiveViewSettings plain;
    plain.sharpening = false;
    const auto unsharpened = fx.pipe->process(fx.frame, plain).agc;
    const auto sharpened = fx.pipe->process(fx.frame, LiveViewSettings{}).agc;
    CHECK(sharpened != unsharpened);
    // The same legacy routine with the kernel {1,2,1,2,4,2,1,2,1} and strength 1.5.
    auto input = unsharpened;
    std::vector<std::uint16_t> expect(input.size());
    float kernel[_ImageKernelMaskFilter_Size3x3] = {1, 2, 1, 2, 4, 2, 1, 2, 1};
    RMH_ImageProcessing_2DUnsharpMaskKernelImageSharpening(input.data(), _ImageProcessing_ImageResolution_14Bit, kW, kImageH,
                                                           _ImageKernelMaskFilter_Size3x3, kernel, 1.5f, false, expect.data());
    CHECK(sharpened == expect);
}

TEST_CASE("live pipeline: a moved tag squeezes the palette into its range inside the background") {
    Fixture fx;
    LiveViewSettings s;
    s.sharpening = false;
    fx.pipe->process(fx.frame, s);
    auto& bar = fx.pipe->colorBar();
    bar.mouseDown(5.0, 8.0);    // max tag (top)
    bar.mouseMove(5.0, 136.0);  // to the middle: tag position 8192
    bar.mouseUp();
    const auto& f = fx.pipe->process(fx.frame, s);
    const auto live = ircam::palette(ircam::kDefaultLivePalette), back = ircam::palette(ircam::kDefaultColorBarPalette);
    CHECK(f.livePalette->rgb[0][100] == back.r[100]);  // below the range: background palette
    // In range 8192..16383 the whole palette is spread: index 8192 -> palette 0, 16383 -> palette 16383.
    CHECK(f.livePalette->rgb[0][8192] == live.r[0]);
    CHECK(f.livePalette->rgb[0][16383] == live.r[16383]);
}

TEST_CASE("live pipeline: the dual palette without range scaling uses the zeroed legacy tags (D30)") {
    Fixture fx;
    LiveViewSettings s;
    s.sharpening = false;
    s.dualPaletteEnabled = true;  // range scaling off, as the legacy default
    auto f = fx.pipe->process(fx.frame, s);
    REQUIRE(f.dualPalette);
    const auto dual = ircam::palette(ircam::kDefaultDualPalette), back = ircam::palette(ircam::kDefaultColorBarPalette);
    // hi = (unsigned short)(0 - 1) = 65535 on MSVC, lo = 0: every index in range, scaled by 16383/65535.
    for (int i : {0, 4, 8000, 16383}) {
        const unsigned idx = static_cast<unsigned>((16383.0 / 65535.0) * i);
        CHECK(f.dualPalette->rgb[1][i] == dual.g[idx]);
    }
    s.invertDual = true;  // inverted: lo = 16384 > hi = 16383, nothing in range -> the background palette, reversed
    f = fx.pipe->process(fx.frame, s);
    for (int i : {0, 100, 16383}) CHECK(f.dualPalette->rgb[0][i] == back.r[16383 - i]);
    // The overlay box uses the dual palette; outside it, the live palette.
    const auto rgb = fx.pipe->mapCpu(10, 10, 20, 20);
    REQUIRE_FALSE(rgb.empty());
}

namespace {

// A flat P2 scene at raw 19000 with Gaussian noise (raw counts), frame by frame.
std::vector<std::uint8_t> noisyFrame(std::mt19937& rng, double sigma) {
    std::normal_distribution<double> n(0.0, sigma);
    std::vector<std::uint8_t> f(std::size_t(kW) * kH * 2, 0);
    for (std::uint32_t x = 0; x < kW; x++) {
        f[(std::size_t(kTop - 1) * kW + x) * 2 + 0] = 0xFF;
        f[(std::size_t(kTop - 1) * kW + x) * 2 + 1] = 0x00;
    }
    for (std::uint32_t y = 0; y < kImageH; y++)
        for (std::uint32_t x = 0; x < kW; x++) {
            // A warm patch (as any real scene has) sets the automatic range; the rest is flat.
            const double level = (x >= 200 && x < 240 && y >= 20 && y < 60) ? 19400.0 : 19000.0;
            const auto r = static_cast<std::uint16_t>(std::lround(level + n(rng)));
            f[(std::size_t(kTop + y) * kW + x) * 2 + 0] = static_cast<std::uint8_t>(r & 0xFF);
            f[(std::size_t(kTop + y) * kW + x) * 2 + 1] = static_cast<std::uint8_t>(r >> 8);
        }
    return f;
}

double interiorStd(const std::vector<std::uint16_t>& agc) {
    double s = 0, s2 = 0;
    int n = 0;
    for (std::uint32_t y = 80; y < kImageH - 8; y++)  // the flat area, away from the warm patch
        for (std::uint32_t x = 8; x < 180; x++, n++) {
            s += agc[at(x, y)];
            s2 += double(agc[at(x, y)]) * agc[at(x, y)];
        }
    return std::sqrt(s2 / n - (s / n) * (s / n));
}

}  // namespace

TEST_CASE("live pipeline: clear view changes the display field only") {
    Fixture off, on;
    LiveViewSettings s;
    s.sharpening = false;
    REQUIRE_FALSE(s.clearView);  // off in the core: the legacy output stays bit-exact
    const ircam::LiveFrame a = off.pipe->process(off.frame, s);
    s.clearView = true;
    on.pipe->process(on.frame, s);
    const ircam::LiveFrame b = on.pipe->process(on.frame, s);
    CHECK(a.thermal == b.thermal);
    CHECK(a.maximum == b.maximum);
    CHECK(a.minimum == b.minimum);
    CHECK(a.centre == b.centre);
    CHECK(a.average == b.average);
    CHECK(a.maxX == b.maxX);
    CHECK(a.maxY == b.maxY);
    CHECK(a.agc != b.agc);
}

TEST_CASE("live pipeline: sharpening after clear view does not bring the noise back") {
    Fixture off, on;
    std::mt19937 rngOff(5), rngOn(5);
    LiveViewSettings s;  // sharpening on, as the original's default
    std::vector<std::uint16_t> agcOff, agcOn;
    for (int i = 0; i < 10; i++) agcOff = off.pipe->process(noisyFrame(rngOff, 30), s).agc;
    s.clearView = true;
    for (int i = 0; i < 10; i++) agcOn = on.pipe->process(noisyFrame(rngOn, 30), s).agc;
    CHECK(interiorStd(agcOn) * 2.5 <= interiorStd(agcOff));
}

// The clean recording's picture (captures design 2026-12-12): the original's CPU palette lookup (mapCpu, the
// ProcessedThermalImage), converted to 8 bits as its video writer did (OpenCV convertTo x 1/256, cvRound).
TEST_CASE("toEightBit: 16-bit colour to 8-bit, rounded as the original's recording") {
    const std::vector<std::uint16_t> in = {0, 127, 128, 383, 384, 65280, 65407, 65408, 65535};
    const auto out = ircam::toEightBit(in);
    // OpenCV's saturate_cast rounds halves to even (cvRound): 128 / 256 = 0.5 -> 0, 384 / 256 = 1.5 -> 2.
    const std::vector<std::uint8_t> want = {0, 0, 0, 1, 2, 255, 255, 255, 255};
    CHECK(out == want);
}

// Ultra Resolution (ultra resolution design 2026-12-14): RMH_ThermalViewer_SecondaryProcessingSequence.
TEST_CASE("live pipeline: ultra resolution is the original's 2x bilinear grayscale, then the palette") {
    Fixture fx;
    LiveViewSettings s;
    s.sharpening = false;
    const auto& f = fx.pipe->process(fx.frame, s);
    const auto ultra = ircam::ultraResolutionGray(f.agc, f.width, f.height);
    REQUIRE(ultra.size() == std::size_t(kW) * 2 * kImageH * 2);
    CHECK(ircam::kUltraResolutionScale == 2u);
    std::vector<std::uint16_t> in = f.agc, legacy(std::size_t(kW) * 2 * kImageH * 2);
    RMH_ImageProcessing_2DBilinearInterpolation(in.data(), kW, kImageH, kW * 2, kImageH * 2, legacy.data());
    CHECK(ultra == legacy);
    CHECK(ircam::ultraResolutionGray({}, 0, 0).empty());
    // The clean picture at 2x: the palette applied to the 2x image, the dual box x2.
    const auto rgb = fx.pipe->mapCpu(0, 0, 0, 0, true);
    REQUIRE(rgb.size() == ultra.size() * 3);
    const auto p = ircam::palette(ircam::kDefaultLivePalette);
    for (std::size_t i : {std::size_t(0), std::size_t(1000), ultra.size() - 1}) CHECK(rgb[i * 3] == p.r[ultra[i]]);
    s.dualPaletteEnabled = true;
    fx.pipe->process(fx.frame, s);
    const auto boxed = fx.pipe->mapCpu(10, 10, 20, 20, true);
    std::vector<std::uint16_t> expected(ultra.size() * 3);
    auto u = ircam::ultraResolutionGray(fx.pipe->frame().agc, kW, kImageH);
    RMH_ImageProcessing_ApplyOverlayedPaletteToGrayScaleImageData(
        u.data(), expected.data(), kW * 2, kImageH * 2, const_cast<unsigned short(*)[16384]>(fx.pipe->frame().livePalette->rgb),
        const_cast<unsigned short(*)[16384]>(fx.pipe->frame().dualPalette->rgb), false, false, 20, 20, 40, 40);
    CHECK(boxed == expected);
}

// Review of ADR-045: in the automatic range the image is coloured linearly in temperature between the bar's ends under
// the physical model (raw values are not linear in temperature there), so the tape's labels match the image.
TEST_CASE("live pipeline: the automatic range follows the temperatures under the physical model") {
    const ircam::TemperatureModel saved = ircam::temperatureModel();
    ircam::setTemperatureModel(ircam::TemperatureModel::Radiometric);
    Fixture fx;
    fx.cam->EmissivitySetting = 0.2f;
    LiveViewSettings s;
    s.sharpening = false;
    const auto& f = fx.pipe->process(fx.frame, s);
    CHECK(f.agc[at(100, 50)] == 16383);
    CHECK(f.agc[at(10, 150)] == 0);
    for (std::uint32_t x : {40u, 128u, 200u}) {
        const double t = ircam::pixelTemperature(*fx.cam, rawAt(x, 20));
        const double expected = 16383.0 * (t - f.minimum) / (f.maximum - f.minimum);
        CHECK(std::abs(double(f.agc[at(x, 20)]) - expected) <= 1.0);
    }
    ircam::setTemperatureModel(saved);
}


// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Readings of the live-view elements: spots (TM1-TM10) and regions of interest, through the author's routines.
#include <cstdint>
#include <vector>

#include "doctest.h"

#include <RMH_ThermalCameraSupport_Core.h>

#include "ircam/cameras.h"
#include "ircam/live_camera.h"
#include "ircam/measurements.h"

namespace {

constexpr std::uint32_t kW = 256, kH = 192;

struct Scene {
    std::unique_ptr<ThermalCameraDevice::IRCameraDeviceFormat> cam;
    std::vector<unsigned short> raw = std::vector<unsigned short>(std::size_t(kW) * (kH + 2), 0);
    Scene() {
        auto c = ircam::setupLiveCamera(ircam::kThermalMasterP2, 256, 386);
        REQUIRE(c);
        cam = std::move(*c);
        cam->ObjectEnvirTempCorrectionFactor = 1.0;  // neutral: the calibrate sequence has not run in this test
        cam->ObjectEnvirTempCorrectionOffset = 0.0;
        for (std::uint32_t y = 0; y < kH; y++)
            for (std::uint32_t x = 0; x < kW; x++) raw[std::size_t(y) * kW + x] = static_cast<unsigned short>(18000 + 8 * x + y);
        raw[std::size_t(50) * kW + 100] = 21000;   // hot
        raw[std::size_t(55) * kW + 95] = 17000;    // cold
    }
    double legacy(unsigned short x, unsigned short y) {
        return RMH_IRThermalCamera_ReadFramePixelTemperature(cam.get(), raw.data(), x, y, cam->ThermalCameraSupportPool);
    }
};

}  // namespace

TEST_CASE("measurements: a spot reads its pixel") {
    Scene s;
    CHECK(ircam::spotTemperature(s.cam.get(), s.raw.data(), kW, kH, 100.0, 50.0, 1.0f, 0.0f) == s.legacy(100, 50));
    CHECK(ircam::spotTemperature(s.cam.get(), s.raw.data(), kW, kH, 100.7, 50.9, 1.0f, 0.0f) == s.legacy(100, 50));  // truncated
    CHECK(ircam::spotTemperature(s.cam.get(), s.raw.data(), kW, kH, 100.0, 50.0, 1.8f, 32.0f) == s.legacy(100, 50) * 1.8f + 32.0f);
}

TEST_CASE("measurements: a spot past the edge reads the edge pixel (D32)") {
    Scene s;
    // The original clamps a dragged spot to w + 1 and reads index y * w + 257, i.e. row y + 1, pixel 1.
    CHECK(ircam::spotTemperature(s.cam.get(), s.raw.data(), kW, kH, 257.0, 20.0, 1.0f, 0.0f) == s.legacy(255, 20));
    CHECK(ircam::spotTemperature(s.cam.get(), s.raw.data(), kW, kH, 257.0, 20.0, 1.0f, 0.0f) != s.legacy(1, 21));
    CHECK(ircam::spotTemperature(s.cam.get(), s.raw.data(), kW, kH, -3.0, 500.0, 1.0f, 0.0f) == s.legacy(0, 191));
}

TEST_CASE("measurements: ROI statistics match the legacy routine") {
    Scene s;
    std::vector<unsigned short> pixels(400);
    const ROIAreaPixelInfoFormat legacy = RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea(
        s.cam.get(), s.raw.data(), kW, 90, 40, 20, 20, false, pixels.data(), s.cam->ThermalCameraSupportPool);
    const ircam::RoiStatistics r = ircam::roiStatistics(s.cam.get(), s.raw.data(), kW, kH, 90.0, 40.0, 20.0, 20.0, 1.0f, 0.0f);
    CHECK(r.max == legacy.MaxValue);
    CHECK(r.min == legacy.MinValue);
    CHECK(r.average == legacy.AvgValue);
    CHECK(r.maxX == legacy.ROIMaxPixelWidth);
    CHECK(r.maxY == legacy.ROIMaxPixelHeight);
    CHECK(r.minX == legacy.ROIMinPixelWidth);
    CHECK(r.minY == legacy.ROIMinPixelHeight);
    CHECK(r.pixels == 400u);
    CHECK(r.maxX == 100u);
    CHECK(r.maxY == 50u);
    const ircam::RoiStatistics f = ircam::roiStatistics(s.cam.get(), s.raw.data(), kW, kH, 90.0, 40.0, 20.0, 20.0, 1.8f, 32.0f);
    CHECK(f.max == legacy.MaxValue * 1.8f + 32.0f);
}

TEST_CASE("measurements: an ROI hanging off the image is clipped") {
    Scene s;
    const ircam::RoiStatistics r = ircam::roiStatistics(s.cam.get(), s.raw.data(), kW, kH, 250.0, 180.0, 20.0, 20.0, 1.0f, 0.0f);
    CHECK(r.pixels == 6u * 12u);
    CHECK(r.max == s.legacy(255, 191));
    const ircam::RoiStatistics empty = ircam::roiStatistics(s.cam.get(), s.raw.data(), kW, kH, 300.0, 300.0, 10.0, 10.0, 1.0f, 0.0f);
    CHECK(empty.pixels == 0u);
}

TEST_CASE("measurements: an ROI's fractional edges round like the drawn box (RMH_Math_Round)") {
    Scene s;
    // A minimum-size ROI on the P2 (13.333 px) pushed to the right edge: drawn from 242.667 to 256, so the legacy reads
    // columns 243..255. Truncating would read 242..254 and miss a hot pixel in column 255.
    s.raw[std::size_t(60) * kW + 255] = 22000;
    const double w = 20.0 * kW / 384.0, h = 20.0 * kH / 288.0;
    const ircam::RoiStatistics r = ircam::roiStatistics(s.cam.get(), s.raw.data(), kW, kH, kW - w, 55.0, w, h, 1.0f, 0.0f);
    CHECK(r.max == s.legacy(255, 60));
    CHECK(r.maxX == 255);
    std::vector<unsigned short> pixels(13 * 13);
    const ROIAreaPixelInfoFormat legacy = RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea(
        s.cam.get(), s.raw.data(), kW, 243, 55, 13, 13, false, pixels.data(), s.cam->ThermalCameraSupportPool);
    CHECK(r.min == legacy.MinValue);
    CHECK(r.average == legacy.AvgValue);
}

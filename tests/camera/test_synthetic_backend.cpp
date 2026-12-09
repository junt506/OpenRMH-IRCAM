// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "doctest.h"
#include "ircam/camera/synthetic_backend.h"
#include "ircam/snapshot.h"

using ircam::cam::Frame;
using ircam::cam::SyntheticP2Backend;

namespace {

// The P2 camera as the legacy app sets it up (pool 4, raw rows from 194).
std::unique_ptr<ThermalCameraDevice::IRCameraDeviceFormat> p2Camera() {
    auto cam = std::make_unique<ThermalCameraDevice::IRCameraDeviceFormat>();
    cam->ThermalCameraSupportPool = 4;
    cam->FrameWidth = 256;
    cam->FrameHeight = 386;
    cam->FrameMetadataSize = 194;
    cam->FrameHeightPixelOffset = 194;
    cam->EmissivitySetting = 1.0f;
    cam->DistanceSetting = 1.0f;
    return cam;
}

std::vector<Frame> collect(SyntheticP2Backend& backend, std::size_t count) {
    std::mutex m;
    std::vector<Frame> frames;
    std::atomic<bool> enough{false};
    REQUIRE(backend.start([&](const Frame& f) {
        std::lock_guard lock(m);
        if (frames.size() < count) frames.push_back(f);
        if (frames.size() >= count) enough = true;
    }));
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!enough && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    backend.stop();
    return frames;
}

}  // namespace

TEST_CASE("synthetic P2 frame follows the documented layout") {
    const auto f = SyntheticP2Backend::makeFrame(7);
    REQUIRE(f.size() == 256u * 386 * 2);
    for (std::size_t x = 0; x < 256; x++) {
        CHECK(f[193 * 512 + x * 2] == 0xFF);   // the row-193 marker: FF 00 FF 00 ...
        CHECK(f[193 * 512 + x * 2 + 1] == 0x00);
        CHECK(f[100 * 512 + x * 2 + 1] == 128);  // U/V of the 8-bit image
        CHECK(f[192 * 512 + x * 2] == 0);
    }
}

TEST_CASE("synthetic P2 frame decodes through the core pool 4 path to the scene") {
    const std::uint64_t seq = 37;
    auto frame = SyntheticP2Backend::makeFrame(seq);
    frame.resize(256u * 386 * 3, 0);  // the legacy frame buffer is longer than the YUYV frame
    std::string error;
    auto s = ircam::openSnapshotAnalysis(ircam::makeRawSnapshot(*p2Camera(), frame), &error);
    REQUIRE_MESSAGE(s.has_value(), error);
    std::size_t mismatches = 0;
    double worst = 0.0;
    for (std::uint32_t y = 0; y < 192; y++) {
        for (std::uint32_t x = 0; x < 256; x++) {
            const double t = SyntheticP2Backend::sceneTemperature(x, y, seq);
            const std::uint16_t raw = s->thermal[y * 256 + x];
            mismatches += raw != SyntheticP2Backend::rawForTemperature(t);
            worst = std::max(worst, std::fabs(raw * 0.015625 - 273.15 - t));
        }
    }
    CHECK(mismatches == 0);
    CHECK(worst <= 1.0 / 128 + 1e-9);
}

TEST_CASE("synthetic P2 scene: a 34 degC disc on a ~22 degC background, moving") {
    CHECK(SyntheticP2Backend::sceneTemperature(188, 96, 0) == doctest::Approx(34.0).epsilon(0.002));  // disc centre at t = 0
    CHECK(SyntheticP2Backend::sceneTemperature(10, 10, 0) == doctest::Approx(22.0).epsilon(0.01));
    CHECK(SyntheticP2Backend::sceneTemperature(188, 96, 50) != doctest::Approx(34.0).epsilon(0.002));  // 2 s later it has moved
}

TEST_CASE("synthetic backend: enumerate, open, frames in order, controls not supported") {
    SyntheticP2Backend backend({200.0, true, 0});
    const auto devices = backend.enumerate();
    REQUIRE(devices.size() == 1);
    CHECK(devices[0].models == std::vector<int>{ircam::kThermalMasterP2});
    std::string error;
    CHECK_FALSE(backend.start([](const Frame&) {}, &error));  // not open
    REQUIRE(backend.open(devices[0], &error));
    CHECK(backend.format().frameBytes() == 256u * 386 * 2);
    const auto frames = collect(backend, 12);
    REQUIRE(frames.size() == 12);
    for (std::size_t i = 0; i < frames.size(); i++) {
        CHECK(frames[i].sequence == i);
        CHECK(frames[i].lost == 0);
        CHECK(frames[i].data == SyntheticP2Backend::makeFrame(i, 200.0));
        if (i > 0) CHECK(frames[i].timestampNs > frames[i - 1].timestampNs);
    }
    CHECK(backend.calibrate() == ircam::cam::ControlResult::NotSupported);
    CHECK(backend.setRange(true) == ircam::cam::ControlResult::NotSupported);
    backend.close();
    CHECK_FALSE(backend.isOpen());
}

TEST_CASE("synthetic backend: lost frames show as sequence gaps and lost counts") {
    SyntheticP2Backend backend({25.0, false, 4});
    REQUIRE(backend.open(backend.enumerate()[0]));
    const auto frames = collect(backend, 6);
    REQUIRE(frames.size() == 6);
    // Sequences 3, 7, 11, ... are lost.
    const std::vector<std::uint64_t> expected{0, 1, 2, 4, 5, 6};
    for (std::size_t i = 0; i < frames.size(); i++) {
        CHECK(frames[i].sequence == expected[i]);
        CHECK(frames[i].lost == (expected[i] == 4 ? 1u : 0u));
    }
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/camera/synthetic_backend.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>

namespace ircam::cam {

namespace {

std::uint32_t hash3(std::uint32_t x, std::uint32_t y, std::uint64_t s) {
    std::uint64_t h = (std::uint64_t(x) * 0x9E3779B1u) ^ (std::uint64_t(y) * 0x85EBCA77u) ^ (s * 0xC2B2AE3D27D4EB4Full);
    h ^= h >> 29;
    h *= 0xBF58476D1CE4E5B9ull;
    h ^= h >> 32;
    return static_cast<std::uint32_t>(h);
}

std::int64_t nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

SyntheticP2Backend::~SyntheticP2Backend() { close(); }

double SyntheticP2Backend::sceneTemperature(std::uint32_t x, std::uint32_t y, std::uint64_t sequence, double fps) {
    const double t = double(sequence) / (fps > 0 ? fps : 25.0);
    const double angle = 2.0 * std::numbers::pi * t / 4.0;
    const double cx = 128.0 + 60.0 * std::cos(angle), cy = 96.0 + 40.0 * std::sin(angle);
    const double dx = double(x) - cx, dy = double(y) - cy;
    double celsius = 22.0 + 1.5 * double(x) / 255.0 - 0.8 * double(y) / 191.0;
    if (dx * dx + dy * dy <= 22.0 * 22.0) celsius = 34.0;
    celsius += (double(hash3(x, y, sequence) % 61) - 30.0) / 1000.0;  // +-0.03 degC of noise
    return celsius;
}

std::uint16_t SyntheticP2Backend::rawForTemperature(double celsius) {
    return static_cast<std::uint16_t>(std::clamp(std::lround((celsius + 273.15) * 64.0), 0L, 65535L));
}

std::vector<std::uint8_t> SyntheticP2Backend::makeFrame(std::uint64_t sequence, double fps) {
    std::vector<std::uint8_t> f(std::size_t(kWidth) * kHeight * 2, 0);
    const std::size_t stride = std::size_t(kWidth) * 2;
    for (std::uint32_t y = 0; y < kImageRows; y++) {
        for (std::uint32_t x = 0; x < kWidth; x++) {
            const double celsius = sceneTemperature(x, y, sequence, fps);
            const double grey = std::clamp((celsius - 20.0) / 16.0 * 255.0, 0.0, 255.0);
            f[y * stride + x * 2 + 0] = static_cast<std::uint8_t>(std::lround(grey));
            f[y * stride + x * 2 + 1] = 128;
            const std::uint16_t raw = rawForTemperature(celsius);
            const std::size_t r = (kRawRow + y) * stride + x * 2;
            f[r + 0] = static_cast<std::uint8_t>(raw & 0xFF);
            f[r + 1] = static_cast<std::uint8_t>(raw >> 8);
        }
    }
    for (std::size_t i = 0; i < stride; i += 2) f[kMarkerRow * stride + i] = 0xFF;
    return f;
}

std::vector<DeviceInfo> SyntheticP2Backend::enumerate() {
    DeviceInfo d;
    d.backend = "synthetic";
    d.id = "synthetic:p2";
    d.name = "Synthetic Thermal Master P2 (made-up scene, not a camera)";
    d.models = {kThermalMasterP2};
    return {d};
}

bool SyntheticP2Backend::open(const DeviceInfo& device, std::string* error) {
    if (device.backend != "synthetic" || device.id != "synthetic:p2") {
        if (error) *error = "not a synthetic device: " + device.id;
        return false;
    }
    open_ = true;
    return true;
}

void SyntheticP2Backend::close() {
    stop();
    open_ = false;
}

FrameFormat SyntheticP2Backend::format() const {
    return open_ ? FrameFormat{kWidth, kHeight, kFourccYUYV, options_.fps} : FrameFormat{};
}

bool SyntheticP2Backend::start(FrameCallback onFrame, std::string* error) {
    if (!open_) {
        if (error) *error = "not open";
        return false;
    }
    if (thread_.joinable()) {
        if (error) *error = "already started";
        return false;
    }
    {
        std::lock_guard lock(mutex_);
        stopping_ = false;
    }
    thread_ = std::thread([this, cb = std::move(onFrame)] { run(cb); });
    return true;
}

void SyntheticP2Backend::stop() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void SyntheticP2Backend::run(FrameCallback onFrame) {
    const auto period = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::duration<double>(1.0 / (options_.fps > 0 ? options_.fps : 25.0)));
    auto deadline = std::chrono::steady_clock::now();
    Frame frame;
    frame.format = {kWidth, kHeight, kFourccYUYV, options_.fps};
    std::uint32_t lost = 0;
    for (std::uint64_t sequence = 0;; sequence++) {
        if (options_.realtime) {
            deadline += period;
            std::unique_lock lock(mutex_);
            if (wake_.wait_until(lock, deadline, [this] { return stopping_; })) return;
        } else {
            std::lock_guard lock(mutex_);
            if (stopping_) return;
        }
        if (options_.dropEvery > 0 && (sequence + 1) % options_.dropEvery == 0) {
            lost++;
            continue;
        }
        frame.data = makeFrame(options_.holdAt.value_or(sequence), options_.fps);
        frame.sequence = sequence;
        frame.timestampNs = nowNs();
        frame.lost = lost;
        lost = 0;
        onFrame(frame);
    }
}

}  // namespace ircam::cam

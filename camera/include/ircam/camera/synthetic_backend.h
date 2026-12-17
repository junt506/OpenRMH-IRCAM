// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// A synthetic Thermal Master P2 for tests, tools and the UI without a camera. It is not a measurement: the scene is
// made up. The frames follow the documented P2 layout (handover §2.3): YUYV 256 x 386 at 25 fps; rows 0-191 an
// 8-bit image (Y bytes, U = V = 128); row 192 zero; row 193 the fixed FF 00 FF 00 ... marker; rows 194-385 the
// 256 x 192 little-endian uint16 raw values, raw = round((T + 273.15) * 64).
#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include "ircam/camera/backend.h"

namespace ircam::cam {

class SyntheticP2Backend final : public ICameraBackend {
public:
    static constexpr std::uint32_t kWidth = 256;
    static constexpr std::uint32_t kHeight = 386;
    static constexpr std::uint32_t kImageRows = 192;
    static constexpr std::uint32_t kMarkerRow = 193;
    static constexpr std::uint32_t kRawRow = 194;

    struct Options {
        double fps = 25.0;
        bool realtime = true;        // false: frames as fast as the consumer takes them (tests, benchmarks)
        std::uint32_t dropEvery = 0; // > 0: every Nth camera frame is lost (exercises the consumer's drop counter)
        std::optional<std::uint64_t> holdAt = std::nullopt; // every frame shows the scene of this sequence number (tests of one picture)
    };

    SyntheticP2Backend() = default;
    explicit SyntheticP2Backend(Options options) : options_(options) {}
    ~SyntheticP2Backend() override;

    // The made-up scene: about 22 degC with a gentle gradient, and a 34 degC disc ("a hand") circling every 4 s.
    static double sceneTemperature(std::uint32_t x, std::uint32_t y, std::uint64_t sequence, double fps = 25.0);
    static std::uint16_t rawForTemperature(double celsius);
    // The YUYV frame for a sequence number, kWidth * kHeight * 2 bytes.
    static std::vector<std::uint8_t> makeFrame(std::uint64_t sequence, double fps = 25.0);

    std::string_view name() const override { return "synthetic"; }
    std::vector<DeviceInfo> enumerate() override;
    bool open(const DeviceInfo& device, std::string* error = nullptr) override;
    void close() override;
    bool isOpen() const override { return open_; }
    FrameFormat format() const override;
    bool start(FrameCallback onFrame, std::string* error = nullptr) override;
    void stop() override;

private:
    void run(FrameCallback onFrame);

    Options options_;
    bool open_ = false;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stopping_ = false;
};

}  // namespace ircam::cam

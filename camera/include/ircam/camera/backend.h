// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// ICameraBackend (handover §13 Phase 2, docs/DECISIONS.md ADR-011): one interface for V4L2, DirectShow/WinUSB,
// replayed files and the synthetic P2. A backend delivers the camera's bytes untouched; decoding stays in the core.
#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ircam/cameras.h"

namespace ircam::cam {

constexpr std::uint32_t fourcc(char a, char b, char c, char d) {
    return std::uint32_t(std::uint8_t(a)) | std::uint32_t(std::uint8_t(b)) << 8 | std::uint32_t(std::uint8_t(c)) << 16 |
           std::uint32_t(std::uint8_t(d)) << 24;
}
inline constexpr std::uint32_t kFourccYUYV = fourcc('Y', 'U', 'Y', 'V');
std::string fourccText(std::uint32_t code);  // "YUYV"
// A RAW snapshot or recording frame: the legacy frame buffer, 3 bytes per pixel (see ircam/snapshot.h).
inline constexpr std::uint32_t kFourccRawBuffer = fourcc('R', 'M', 'H', '3');

struct FrameFormat {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t pixelFormat = 0;  // a fourcc
    double fps = 0.0;
    std::size_t frameBytes() const;  // width * height * bytes per pixel (2 for YUYV, 3 for RMH3)
    friend bool operator==(const FrameFormat&, const FrameFormat&) = default;
};

struct DeviceInfo {
    std::string backend;       // "v4l2", "synthetic", "replay", ...
    std::string id;            // stable within the backend (a sysfs path, a file path, ...)
    std::string name;          // human-readable
    std::string node;          // device node or file, if any
    UsbId usb;                 // 0:0 if not a USB device
    std::vector<int> models;   // legacy camera indices this device can be (ircam/cameras.h), best first
};

struct Frame {
    std::vector<std::uint8_t> data;  // the camera's bytes as delivered, format.frameBytes() long
    FrameFormat format;
    std::uint64_t sequence = 0;      // counts the camera's frames, gaps included
    std::int64_t timestampNs = 0;    // monotonic (CLOCK_MONOTONIC / steady_clock)
    std::uint32_t lost = 0;          // frames the camera produced that were lost before this one
};

enum class ControlResult { Ok, NotSupported, Failed };

struct HotplugEvent {
    enum class Kind { Added, Removed } kind = Kind::Added;
    DeviceInfo device;
};

// Added/Removed events between two enumerations, matched by backend + id (Removed first, then Added).
std::vector<HotplugEvent> diffDevices(const std::vector<DeviceInfo>& before, const std::vector<DeviceInfo>& after);

using FrameCallback = std::function<void(const Frame&)>;
using HotplugCallback = std::function<void(const HotplugEvent&)>;

class ICameraBackend {
public:
    virtual ~ICameraBackend() = default;

    virtual std::string_view name() const = 0;
    virtual std::vector<DeviceInfo> enumerate() = 0;

    virtual bool open(const DeviceInfo& device, std::string* error = nullptr) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual FrameFormat format() const = 0;

    // The callback runs on the backend's capture thread; it must return quickly (copy into a TripleBuffer).
    virtual bool start(FrameCallback onFrame, std::string* error = nullptr) = 0;
    virtual void stop() = 0;  // idempotent; no callback runs after it returns

    // Camera controls. NotSupported unless the backend really implements the command for the open device.
    virtual ControlResult calibrate() { return ControlResult::NotSupported; }
    virtual ControlResult setRange(bool /*high*/) { return ControlResult::NotSupported; }
    virtual ControlResult readConfig(std::vector<std::uint8_t>& /*out*/) { return ControlResult::NotSupported; }
    virtual ControlResult writeConfig(std::span<const std::uint8_t> /*config*/) { return ControlResult::NotSupported; }

    // Optional: Added/Removed events for devices of this backend, on any thread. A device whose stream fails
    // (unplugged while streaming) is reported as Removed.
    virtual void setHotplugCallback(HotplugCallback /*callback*/) {}
};

}  // namespace ircam::cam

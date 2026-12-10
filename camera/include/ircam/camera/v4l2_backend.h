// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Linux V4L2 capture (handover §7, §9): the capture node (sysfs index 0) of a USB camera, YUYV, mmap buffers,
// poll() + DQBUF on a capture thread, V4L2 sequence numbers for lost frames and monotonic buffer timestamps.
// No OpenCV, no FFmpeg, no libv4l conversion: the bytes reach the core as the camera sent them.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "ircam/camera/backend.h"
#include "ircam/camera/uevent.h"

namespace ircam::cam {

// One frame size/rate a node offers (VIDIOC_ENUM_FMT / ENUM_FRAMESIZES / ENUM_FRAMEINTERVALS).
struct V4l2FormatOffer {
    std::uint32_t pixelFormat = 0;
    std::string description;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<double> fps;  // discrete rates; empty if the node reports none
};

// Capture nodes found in sysfs: video4linux entries with index 0 whose USB device is known by VID:PID (or every
// USB camera with allDevices). sysRoot and devRoot are parameters so that tests can use a fake tree.
std::vector<DeviceInfo> enumerateV4l2(const std::filesystem::path& sysRoot = "/sys",
                                      const std::filesystem::path& devRoot = "/dev", bool allDevices = false);

// The format to request for a device: the documented sensor size of its pool when the camera table knows one
// (pool 2: 256x384, pool 4: 256x386, pool 6: 256x192), YUYV, at the model's frame rate; otherwise nullopt (keep
// the node's current format, as the legacy app takes the DirectShow default).
std::optional<FrameFormat> preferredFormat(const DeviceInfo& device);

class V4l2Backend final : public ICameraBackend {
public:
    struct Options {
        std::filesystem::path sysRoot = "/sys";
        std::filesystem::path devRoot = "/dev";
        bool allDevices = false;  // list USB cameras the camera table does not know as well
        unsigned buffers = 4;     // mmap buffers (handover §7: 4-6)
    };

    V4l2Backend() = default;
    explicit V4l2Backend(Options options) : options_(std::move(options)) {}
    ~V4l2Backend() override;

    std::string_view name() const override { return "v4l2"; }
    std::vector<DeviceInfo> enumerate() override { return enumerateV4l2(options_.sysRoot, options_.devRoot, options_.allDevices); }
    bool open(const DeviceInfo& device, std::string* error = nullptr) override;
    void close() override;
    bool isOpen() const override { return fd_ >= 0; }
    FrameFormat format() const override { return format_; }
    bool start(FrameCallback onFrame, std::string* error = nullptr) override;
    void stop() override;
    // Watches kernel uevents for video4linux nodes and reports devices that appear or disappear; an empty
    // callback stops watching.
    void setHotplugCallback(HotplugCallback callback) override;

    // The formats a node offers (ircam-doctor).
    static std::vector<V4l2FormatOffer> listFormats(const std::string& node, std::string* error = nullptr);

private:
    struct Buffer {
        void* start = nullptr;
        std::size_t length = 0;
    };
    bool setupBuffers(std::string* error);
    void releaseBuffers();
    void run(FrameCallback onFrame);
    void emitHotplug(const HotplugEvent& event);

    Options options_;
    DeviceInfo device_;
    std::mutex hotplugMutex_;
    HotplugCallback hotplug_;
    std::vector<DeviceInfo> known_;
    UeventMonitor monitor_;
    int fd_ = -1;
    int wakeFd_ = -1;  // eventfd that interrupts poll() on stop()
    FrameFormat format_;
    std::vector<Buffer> buffers_;
    std::thread thread_;
    std::atomic<bool> streaming_{false};
};

}  // namespace ircam::cam

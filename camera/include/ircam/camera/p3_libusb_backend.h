// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Thermal Master P3 (pool 5) on Linux through libusb (LGPL-2.1, linked dynamically): the camera has no UVC interface,
// only a vendor control channel on interface 0 and a bulk video endpoint on interface 1. The protocol itself lives in
// p3_protocol.h. Needs read/write access to the USB device node (packaging/linux/70-openrmh-ircam.rules).
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "ircam/camera/backend.h"
#include "ircam/camera/p3_protocol.h"

struct libusb_context;
struct libusb_device_handle;

namespace ircam::cam {

class P3LibusbBackend final : public ICameraBackend {
public:
    P3LibusbBackend();
    ~P3LibusbBackend() override;

    std::string_view name() const override { return "p3-libusb"; }
    std::vector<DeviceInfo> enumerate() override;  // every 3474:45A2 on the bus; empty if libusb cannot start
    bool open(const DeviceInfo& device, std::string* error = nullptr) override;
    void close() override;
    bool isOpen() const override { return handle_ != nullptr; }
    FrameFormat format() const override;
    bool start(FrameCallback onFrame, std::string* error = nullptr) override;
    void stop() override;

    ControlResult calibrate() override;
    ControlResult setRange(bool high) override;

private:
    class Transport;

    libusb_context* context_ = nullptr;
    libusb_device_handle* handle_ = nullptr;
    std::unique_ptr<Transport> transport_;
    std::unique_ptr<p3::Device> device_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::mutex controlMutex_;  // one vendor command at a time
};

}  // namespace ircam::cam

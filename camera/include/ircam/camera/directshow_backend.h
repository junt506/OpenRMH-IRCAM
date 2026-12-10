// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Windows capture through the legacy DirectShow layer (src/ds_*, src/uvc_camera*: kcwongjoe/directshow_camera, MIT,
// see NOTICE.md), compiled natively without /clr and left untouched (handover §10). Device selection and the per-pool
// format setup repeat RMH_IRThermalCamera_ConnectToThermalCamera / _OpenIRCameraDevice in
// src/RMH_ThermalCameraSupport_Library.cpp; frames are polled with getFrame(onlyGetNewFrame = true) as the legacy
// RMH_IRThermalCamera_GetFrame does, and delivered untouched (ADR-011).
#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "ircam/camera/backend.h"

namespace DirectShowCamera {
class UVCCamera;
}

namespace ircam::cam {

// "\\?\usb#vid_3474&pid_4281&mi_00#..." -> 3474:4281; {0, 0} if the path names no USB id.
UsbId usbIdFromDevicePath(const std::string& devicePath);

class DirectShowBackend final : public ICameraBackend {
public:
    struct Options {
        bool allDevices = false;  // list cameras the camera table does not know as well
    };
    DirectShowBackend();
    explicit DirectShowBackend(Options options);
    ~DirectShowBackend() override;

    std::string_view name() const override { return "directshow"; }
    std::vector<DeviceInfo> enumerate() override;
    bool open(const DeviceInfo& device, std::string* error = nullptr) override;
    void close() override;
    bool isOpen() const override;
    FrameFormat format() const override { return format_; }
    bool start(FrameCallback onFrame, std::string* error = nullptr) override;
    void stop() override;

    ControlResult calibrate() override;
    ControlResult setRange(bool high) override;

private:
    Options options_;
    std::unique_ptr<DirectShowCamera::UVCCamera> camera_;
    int pool_ = 0;
    int cameraIndex_ = -1;
    FrameFormat format_{};
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::mutex controlMutex_;
};

}  // namespace ircam::cam

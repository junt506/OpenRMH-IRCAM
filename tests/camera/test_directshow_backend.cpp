// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// DirectShow backend (Windows): device-path parsing, and clean behaviour on a machine without a thermal camera
// (the CI runner). Capture itself needs a camera.

#include <string>

#include "doctest.h"

#include "ircam/camera/directshow_backend.h"

using ircam::UsbId;
using namespace ircam::cam;

TEST_CASE("DirectShow: USB id from a device path") {
    CHECK(usbIdFromDevicePath(R"(\\?\usb#vid_3474&pid_4281&mi_00#6&2b7a1c3&0&0000#{65e8773d-8f56-11d0-a3b9-00a0c9223196}\global)") ==
          UsbId{0x3474, 0x4281});
    CHECK(usbIdFromDevicePath(R"(\\?\USB#VID_0BDA&PID_5830&MI_00#7&1)") == UsbId{0x0bda, 0x5830});
    CHECK(usbIdFromDevicePath(R"(\\?\root#image#0000#{65e8773d})") == UsbId{0, 0});
    CHECK(usbIdFromDevicePath("vid_zzzz&pid_12") == UsbId{0, 0});
}

TEST_CASE("DirectShow: without a thermal camera, enumeration and open fail cleanly") {
    DirectShowBackend backend;
    for (const auto& d : backend.enumerate()) CHECK_FALSE(d.models.empty());  // only known cameras are listed
    DeviceInfo missing;
    missing.backend = "directshow";
    missing.id = R"(\\?\usb#vid_3474&pid_4281#none)";
    missing.models = {ircam::kThermalMasterP2};
    std::string error;
    CHECK_FALSE(backend.open(missing, &error));
    CHECK_FALSE(error.empty());
    CHECK_FALSE(backend.isOpen());
    CHECK(backend.calibrate() == ControlResult::NotSupported);
    DeviceInfo p3 = missing;
    p3.models = {25};
    CHECK_FALSE(backend.open(p3, &error));
    CHECK(error.find("not a DirectShow camera") != std::string::npos);
    backend.stop();
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Where a USB device sits (Linux sysfs): its port, the PCI host controller behind it and every hub in between, plus
// failed enumerations found in the kernel log. A camera that fails to enumerate never reaches V4L2, so this is the
// only way ircam-doctor can explain it (docs/port/HC-0.md: the P2 failed on an AMD 600-series chipset controller and
// behind a VIA hub chip, and worked on the CPU's own USB ports).
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ircam/cameras.h"

namespace ircam::cam {

struct UsbHub {
    std::string port;     // sysfs name, e.g. "7-2"
    UsbId id;
    std::string product;
};

struct UsbPath {
    std::string port;              // the device's sysfs name, e.g. "7-2.1" (bus 7, root port 2, hub port 1)
    int bus = 0;
    std::string controllerPci;     // e.g. "0000:18:00.4"; empty if the controller is not a PCI device
    UsbId controller;              // PCI vendor:device of the host controller
    std::vector<UsbHub> hubs;      // from the root port outwards; empty when plugged straight into the computer
};

// The USB port name ("7-2.1") of the USB device that contains a sysfs path (e.g. a video4linux node), if any.
std::optional<std::string> usbPortOf(const std::filesystem::path& sysfsPath);

// The path to a port, whether or not a device is there now (a failed enumeration leaves no device directory).
// nullopt for a malformed port name or an unknown bus.
std::optional<UsbPath> usbPath(const std::filesystem::path& sysRoot, const std::string& port);

// "AMD 600-series chipset USB 3.2" for known controllers, else "PCI vvvv:dddd".
std::string controllerName(UsbId controller);

// Known trouble on the way to a camera, one sentence each (empty if none is known).
std::vector<std::string> usbPathHints(const UsbPath& path);

struct EnumerationFailure {
    std::string port;          // "1-3", "7-2.1"
    unsigned errors = 0;       // failed address/descriptor steps
    bool gaveUp = false;       // the kernel logged "unable to enumerate USB device" after the last success
    std::string lastTime;      // the log line's timestamp, as written
    bool videoFailed = false;  // enumerated, but uvcvideo's probe failed (no /dev/video: e.g. -71 on a bad cable)
};

// Ports whose most recent enumeration in the log failed. Lines of `journalctl -k` / dmesg; a later "New USB device
// found" on the same port clears it.
std::vector<EnumerationFailure> parseEnumerationFailures(std::string_view kernelLog);

// USB devices with a video-class interface (bInterfaceClass 0e) that no driver claimed: the computer sees the camera
// (lsusb lists it) but its video could not start, so no /dev/video exists and no app can open it.
struct UnboundVideoDevice {
    std::string port;      // "5-1"
    UsbId id;
    std::string product;
};
std::vector<UnboundVideoDevice> unboundVideoDevices(const std::filesystem::path& sysRoot);

}  // namespace ircam::cam

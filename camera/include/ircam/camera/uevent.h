// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Linux hot-plug (handover §9 "Handle hot-plug through a udev monitor"): kernel uevents read from a
// NETLINK_KOBJECT_UEVENT socket, which needs no privileges and no libudev.
#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <thread>

namespace ircam::cam {

struct Uevent {
    std::string action;     // "add", "remove", "change", "bind", ...
    std::string devpath;    // "/devices/.../video4linux/video2"
    std::string subsystem;  // "video4linux", "usb", ...
    std::map<std::string, std::string> vars;  // every KEY=value
};

// A kernel uevent message: "action@devpath\0KEY=value\0...". udev's own (re-broadcast) messages start with
// "libudev" and are not parsed. Returns nullopt for anything malformed.
std::optional<Uevent> parseUevent(std::span<const char> message);

// Calls onEvent on its own thread for every kernel uevent until stop().
class UeventMonitor {
public:
    ~UeventMonitor();
    bool start(std::function<void(const Uevent&)> onEvent, std::string* error = nullptr);
    void stop();
    bool running() const { return thread_.joinable(); }

private:
    int socket_ = -1;
    int wakeFd_ = -1;
    std::thread thread_;
};

}  // namespace ircam::cam

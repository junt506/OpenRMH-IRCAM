// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/camera/usb_path.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <map>
#include <system_error>

namespace fs = std::filesystem;

namespace ircam::cam {
namespace {

std::string readLine(const fs::path& p) {
    std::ifstream in(p);
    std::string s;
    std::getline(in, s);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

std::uint16_t readHex(const fs::path& p) {
    const std::string s = readLine(p);
    if (s.empty()) return 0;
    try {
        return static_cast<std::uint16_t>(std::stoul(s, nullptr, 16));
    } catch (...) {
        return 0;
    }
}

// "7-2.1" -> bus 7, chain {2, 1}. Hub ports are separated by '.', the root port follows the '-'.
bool splitPort(const std::string& port, int& bus, std::vector<std::string>& chain) {
    const auto dash = port.find('-');
    if (dash == std::string::npos || dash == 0 || dash + 1 >= port.size()) return false;
    const auto digits = [](std::string_view s) {
        return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });
    };
    if (!digits(std::string_view(port).substr(0, dash))) return false;
    bus = std::stoi(port.substr(0, dash));
    chain.clear();
    std::string rest = port.substr(dash + 1);
    std::size_t start = 0;
    while (true) {
        const auto dot = rest.find('.', start);
        const std::string part = rest.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        if (!digits(part)) return false;
        chain.push_back(part);
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    return true;
}

bool looksLikePort(const std::string& name) {
    int bus = 0;
    std::vector<std::string> chain;
    return splitPort(name, bus, chain);
}

struct Known {
    std::uint16_t vid, pid;
    const char* name;
    const char* hint;  // nullptr: nothing known against it
};

// Facts from docs/port/HC-0.md (one desktop, 2026-12-09). Worded as observations, not as rules.
const Known kControllers[] = {
    {0x1022, 0x43f7, "AMD 600-series chipset USB 3.2",
     "the Thermal Master P2 failed to connect on this controller almost every time on an AM5 desktop (error -71 when "
     "the controller assigns its address) and connected every time on the CPU's own USB ports"},
    {0x1022, 0x15b6, "AMD Raphael/Granite Ridge CPU USB 3.1", nullptr},
    {0x1022, 0x15b7, "AMD Raphael/Granite Ridge CPU USB 3.1", nullptr},
    {0x1022, 0x15b8, "AMD Raphael/Granite Ridge CPU USB 2.0", nullptr},
};
const Known kHubs[] = {
    {0x2109, 0x2210, "VIA Labs USB 2.0 hub",
     "the Thermal Master P2 failed to connect behind this hub chip (found inside a VR link cable with a charging port) "
     "on an AM5 desktop, on every controller; plugged in without it, the camera worked"},
};

std::string hex4(std::uint16_t v) {
    char b[8];
    std::snprintf(b, sizeof b, "%04x", v);
    return b;
}

}  // namespace

std::optional<std::string> usbPortOf(const fs::path& sysfsPath) {
    std::error_code ec;
    fs::path p = fs::weakly_canonical(sysfsPath, ec);
    if (ec) p = sysfsPath;
    for (; !p.empty() && p != p.root_path(); p = p.parent_path()) {
        const std::string name = p.filename().string();
        if (looksLikePort(name) && fs::exists(p / "idVendor")) return name;
    }
    return std::nullopt;
}

std::optional<UsbPath> usbPath(const fs::path& sysRoot, const std::string& port) {
    UsbPath path;
    std::vector<std::string> chain;
    if (!splitPort(port, path.bus, chain)) return std::nullopt;
    path.port = port;

    const fs::path devices = sysRoot / "bus" / "usb" / "devices";
    std::error_code ec;
    const fs::path root = fs::canonical(devices / ("usb" + std::to_string(path.bus)), ec);
    if (ec) return std::nullopt;
    const fs::path pci = root.parent_path();
    if (fs::exists(pci / "vendor") && fs::exists(pci / "device")) {
        path.controllerPci = pci.filename().string();
        path.controller = {readHex(pci / "vendor"), readHex(pci / "device")};
    }
    std::string name = std::to_string(path.bus) + "-" + chain.front();
    for (std::size_t i = 0; i + 1 < chain.size(); i++) {  // every element but the last is a hub
        const fs::path hub = devices / name;
        path.hubs.push_back({name, {readHex(hub / "idVendor"), readHex(hub / "idProduct")}, readLine(hub / "product")});
        name += "." + chain[i + 1];
    }
    return path;
}

std::string controllerName(UsbId controller) {
    for (const Known& k : kControllers)
        if (k.vid == controller.vid && k.pid == controller.pid) return k.name;
    if (controller.vid == 0x8086) return "Intel USB (PCI 8086:" + hex4(controller.pid) + ")";
    return "PCI " + hex4(controller.vid) + ":" + hex4(controller.pid);
}

std::vector<std::string> usbPathHints(const UsbPath& path) {
    std::vector<std::string> hints;
    for (const Known& k : kControllers)
        if (k.hint && k.vid == path.controller.vid && k.pid == path.controller.pid) hints.emplace_back(k.hint);
    for (const UsbHub& hub : path.hubs)
        for (const Known& k : kHubs)
            if (k.hint && k.vid == hub.id.vid && k.pid == hub.id.pid) hints.push_back(std::string("hub ") + hub.port + ": " + k.hint);
    return hints;
}

std::vector<EnumerationFailure> parseEnumerationFailures(std::string_view log) {
    // Keyed by port; insertion order kept by a separate vector so the result follows the log.
    std::map<std::string, EnumerationFailure> state;
    std::vector<std::string> order;
    auto at = [&](const std::string& port) -> EnumerationFailure& {
        auto it = state.find(port);
        if (it == state.end()) {
            order.push_back(port);
            EnumerationFailure fresh;
            fresh.port = port;
            it = state.emplace(port, fresh).first;
        }
        return it->second;
    };

    std::size_t start = 0;
    while (start < log.size()) {
        std::size_t end = log.find('\n', start);
        if (end == std::string_view::npos) end = log.size();
        const std::string_view line = log.substr(start, end - start);
        start = end + 1;

        // "uvcvideo 5-1:1.0: probe with driver uvcvideo failed with error -71": found, but the video never started.
        if (const auto uvc = line.find(" uvcvideo "); uvc != std::string_view::npos &&
                                                       line.find("probe with driver uvcvideo failed") != std::string_view::npos) {
            const auto start2 = uvc + 10;
            const auto colon2 = line.find(':', start2);
            if (colon2 != std::string_view::npos) {
                const std::string port(line.substr(start2, colon2 - start2));
                if (looksLikePort(port)) {
                    const auto kernel = line.find(" kernel:");
                    const std::string_view head = line.substr(0, kernel == std::string_view::npos ? 0 : kernel);
                    const auto host = head.rfind(' ');
                    EnumerationFailure& f = at(port);
                    f.videoFailed = true;
                    f.lastTime = std::string(host == std::string_view::npos ? head : head.substr(0, host));
                }
            }
            continue;
        }
        const auto usb = line.find(" usb ");
        if (usb == std::string_view::npos) continue;
        const auto colon = line.find(": ", usb + 5);
        if (colon == std::string_view::npos) continue;
        std::string who(line.substr(usb + 5, colon - usb - 5));
        const std::string_view what = line.substr(colon + 2);
        // Timestamp: everything before the host name in journalctl's short format ("Dec 09 21:25:33 host kernel:").
        std::string when;
        {
            const auto kernel = line.find(" kernel:");
            const std::string_view head = line.substr(0, kernel == std::string_view::npos ? 0 : kernel);
            const auto host = head.rfind(' ');
            when = std::string(host == std::string_view::npos ? head : head.substr(0, host));
        }
        // "usb1-port3" -> "1-3", "7-2-port1" -> "7-2.1"
        if (const auto p = who.find("-port"); p != std::string::npos) {
            std::string parent = who.substr(0, p);
            const std::string n = who.substr(p + 5);
            if (parent.rfind("usb", 0) == 0) who = parent.substr(3) + "-" + n;
            else who = parent + "." + n;
        }
        if (!looksLikePort(who)) continue;

        if (what.find("New USB device found") != std::string_view::npos) {
            if (auto it = state.find(who); it != state.end()) {
                it->second = EnumerationFailure{};
                it->second.port = who;
            }
        } else if (what.find("not accepting address") != std::string_view::npos ||
                   (what.find("device descriptor read") != std::string_view::npos && what.find("error") != std::string_view::npos)) {
            EnumerationFailure& f = at(who);
            f.errors++;
            f.lastTime = when;
        } else if (what.find("unable to enumerate USB device") != std::string_view::npos) {
            EnumerationFailure& f = at(who);
            f.gaveUp = true;
            f.lastTime = when;
        }
    }
    std::vector<EnumerationFailure> out;
    for (const std::string& port : order) {
        const EnumerationFailure& f = state[port];
        if (f.errors > 0 || f.gaveUp || f.videoFailed) out.push_back(f);
    }
    return out;
}

std::vector<UnboundVideoDevice> unboundVideoDevices(const std::filesystem::path& sysRoot) {
    std::vector<UnboundVideoDevice> out;
    std::error_code ec;
    const std::filesystem::path devices = sysRoot / "bus" / "usb" / "devices";
    if (!std::filesystem::is_directory(devices, ec)) return out;
    auto readText = [](const std::filesystem::path& p) {
        std::ifstream in(p);
        std::string s;
        std::getline(in, s);
        return s;
    };
    for (const auto& entry : std::filesystem::directory_iterator(devices, ec)) {
        const std::string name = entry.path().filename().string();
        if (!looksLikePort(name)) continue;  // interfaces ("5-1:1.0") and root hubs ("usb5") are skipped
        const std::filesystem::path dir = entry.path();
        bool unbound = false;
        for (const auto& child : std::filesystem::directory_iterator(dir, ec)) {
            const std::string c = child.path().filename().string();
            if (c.rfind(name + ":", 0) != 0) continue;
            if (readText(child.path() / "bInterfaceClass") == "0e" && !std::filesystem::exists(child.path() / "driver", ec)) unbound = true;
        }
        if (!unbound) continue;
        UnboundVideoDevice d;
        d.port = name;
        d.id.vid = static_cast<std::uint16_t>(std::stoul("0" + readText(dir / "idVendor"), nullptr, 16));
        d.id.pid = static_cast<std::uint16_t>(std::stoul("0" + readText(dir / "idProduct"), nullptr, 16));
        d.product = readText(dir / "product");
        out.push_back(std::move(d));
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.port < b.port; });
    return out;
}

}  // namespace ircam::cam

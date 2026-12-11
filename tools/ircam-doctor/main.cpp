// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// ircam-doctor (handover §9): the first thing to run at every hardware checkpoint. Lists cameras (VID:PID, nodes,
// formats), checks access, the udev rule and USB autosuspend, grabs frames and reports the frame rate, jitter, lost
// frames and the raw minimum/maximum/mean. Without a camera it says so and exits 0.
//
//   ircam-doctor [--frames N] [--all] [--no-grab] [--synthetic] [--watch SECONDS] [--kernel-log FILE] [--sys DIR] [--dev DIR]
//
// --watch prints camera hot-plug events (unplug/replug) for SECONDS after the other checks.
// The USB path of each camera (controller, hubs) and failed USB connections in the kernel log (journalctl -k, or
// --kernel-log FILE) are reported too: a camera that fails to connect never shows up as a video device.

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "ircam/camera/frame_stats.h"
#include "ircam/camera/synthetic_backend.h"
#include "ircam/cameras.h"
#include "ircam/live_camera.h"

#ifdef __linux__
#include <unistd.h>

#include "ircam/camera/usb_path.h"
#include "ircam/camera/v4l2_backend.h"
#endif
#ifdef IRCAM_HAVE_LIBUSB
#include "ircam/camera/p3_libusb_backend.h"
#endif

namespace fs = std::filesystem;
using namespace ircam::cam;

namespace {

struct Args {
    unsigned frames = 100;
    bool all = false, grab = true, synthetic = false;
    unsigned watch = 0;
    std::string kernelLog;  // file to read instead of running journalctl
    std::string sys = "/sys", dev = "/dev";
};

std::string hex4(std::uint16_t v) {
    char b[8];
    std::snprintf(b, sizeof b, "%04x", v);
    return b;
}

std::string readLine(const fs::path& p) {
    std::ifstream in(p);
    std::string s;
    std::getline(in, s);
    return s;
}

// Grab `count` frames (or give up after a timeout) and print the measurements.
bool grab(ICameraBackend& backend, const DeviceInfo& device, unsigned count) {
    std::string error;
    if (!backend.open(device, &error)) {
        std::printf("    open: FAILED (%s)\n", error.c_str());
        return false;
    }
    const FrameFormat f = backend.format();
    std::printf("    streaming %s %ux%u @ %.2f fps\n", fourccText(f.pixelFormat).c_str(), f.width, f.height, f.fps);

    const int model = device.models.empty() ? -1 : device.models.front();
    std::unique_ptr<ThermalCameraDevice::IRCameraDeviceFormat> camera;
    if (model >= 0) {
        auto setup = ircam::setupLiveCamera(model, f.width, f.height, &error);
        if (setup) camera = std::move(*setup);
        else std::printf("    camera setup: %s\n", error.c_str());
    }

    std::mutex m;
    CaptureStats stats;
    Frame last;
    std::atomic<unsigned> received{0};
    if (!backend.start(
            [&](const Frame& frame) {
                std::lock_guard lock(m);
                if (stats.frames() >= count) return;
                stats.add(frame);
                last = frame;
                received = static_cast<unsigned>(stats.frames());
            },
            &error)) {
        std::printf("    start: FAILED (%s)\n", error.c_str());
        backend.close();
        return false;
    }
    const double expected = f.fps > 0 ? count / f.fps : count / 25.0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::duration<double>(expected * 2 + 3);
    while (received < count && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    backend.stop();
    backend.close();

    std::lock_guard lock(m);
    if (stats.frames() == 0) {
        std::printf("    grab: FAILED (no frames within %.0f s)\n", expected * 2 + 3);
        return false;
    }
    std::printf("    grab: %s%s\n", stats.summary().c_str(), stats.frames() < count ? " (timed out)" : "");
    if (camera) {
        if (const auto raw = rawStats(last, *camera)) {
            if (camera->ThermalCameraSupportPool == 4)
                std::printf("    row %u marker: %s\n", camera->FrameHeightPixelOffset - 1, raw->markerFound ? "found" : "NOT FOUND");
            std::printf("    raw (last frame, %u pixels): min %u, max %u, mean %.1f\n", raw->pixels, raw->min, raw->max, raw->mean);
            if (camera->ThermalCameraSupportPool == 4)
                std::printf("    firmware temperature (raw/64 - 273.15, no correction): min %.2f C, max %.2f C, mean %.2f C\n",
                            p2FirmwareCelsius(raw->min), p2FirmwareCelsius(raw->max), p2FirmwareCelsius(raw->mean));
        } else {
            std::printf("    raw: not summarised for pool %u\n", camera->ThermalCameraSupportPool);
        }
    }
    return stats.frames() == count && stats.lost() == 0;
}

#ifdef __linux__
fs::path g_sysRoot = "/sys";
#endif

void describe(const DeviceInfo& d) {
    std::printf("  %s  %s:%s  %s\n", d.node.c_str(), hex4(d.usb.vid).c_str(), hex4(d.usb.pid).c_str(), d.name.c_str());
    if (d.models.empty()) {
        std::printf("    not in the camera table\n");
    } else {
        for (int idx : d.models) {
            const auto m = ircam::camera(idx);
            std::printf("    camera %d: %s, pool %d\n", idx, m ? std::string(m->name).c_str() : "?", m ? m->pool : 0);
        }
    }
#ifdef __linux__
    if (d.backend == "v4l2") {
        if (const auto port = usbPortOf(d.id)) {
            if (const auto path = usbPath(g_sysRoot, *port)) {
                std::string where = "    USB path: port " + path->port + " on " + controllerName(path->controller);
                if (!path->controllerPci.empty()) where += " (PCI " + path->controllerPci + ")";
                if (path->hubs.empty()) where += ", no hub in between";
                for (const auto& hub : path->hubs)
                    where += ", through hub " + hub.port + " (" + hex4(hub.id.vid) + ":" + hex4(hub.id.pid) +
                             (hub.product.empty() ? "" : " " + hub.product) + ")";
                std::printf("%s\n", where.c_str());
                for (const auto& hint : usbPathHints(*path)) std::printf("    note: %s\n", hint.c_str());
            }
        }
        const bool rw = access(d.node.c_str(), R_OK | W_OK) == 0;
        std::printf("    access: %s\n", rw ? "read/write OK" : "NO ACCESS (log in on the seat, or check the udev rule)");
        const fs::path usb = fs::path(d.id).parent_path().parent_path().parent_path();  // .../port/port:1.0/video4linux/videoN
        const std::string power = readLine(usb / "power" / "control");
        if (!power.empty())
            std::printf("    USB autosuspend: power/control = %s%s\n", power.c_str(),
                        power == "auto" ? " (may drop the camera on laptops; see docs, 'on' disables it)" : "");
        std::string error;
        const auto offers = V4l2Backend::listFormats(d.node, &error);
        if (offers.empty()) std::printf("    formats: none listed%s%s\n", error.empty() ? "" : ": ", error.c_str());
        for (const auto& o : offers) {
            std::string rates;
            for (double r : o.fps) rates += (rates.empty() ? "" : ", ") + std::to_string(static_cast<int>(r + 0.5));
            std::printf("    format: %s %ux%u%s%s fps\n", fourccText(o.pixelFormat).c_str(), o.width, o.height, rates.empty() ? "" : " @ ",
                        rates.c_str());
        }
    }
#endif
}

int run(const Args& a) {
    std::printf("ircam-doctor (OpenRMH-IRCAM port)\n\n");
    bool ok = true;
    std::vector<std::pair<std::unique_ptr<ICameraBackend>, DeviceInfo>> grabs;

#ifdef __linux__
    {
        V4l2Backend::Options o;
        o.sysRoot = a.sys;
        o.devRoot = a.dev;
        o.allDevices = a.all;
        auto v4l2 = std::make_unique<V4l2Backend>(o);
        const auto devices = v4l2->enumerate();
        std::printf("V4L2 cameras%s:\n", a.all ? " (all USB video devices)" : "");
        if (devices.empty()) std::printf("  no supported camera found\n");
        for (const auto& d : devices) describe(d);
        for (const auto& d : devices)
            if (!d.models.empty()) grabs.emplace_back(std::make_unique<V4l2Backend>(o), d);

        const char* rules[] = {"/etc/udev/rules.d/70-openrmh-ircam.rules", "/usr/lib/udev/rules.d/70-openrmh-ircam.rules"};
        std::string found;
        for (const char* r : rules)
            if (fs::exists(r)) found = r;
        std::printf("\nudev rule (vendor controls only): %s\n", found.empty() ? "not installed" : found.c_str());

        std::string log;
        bool haveLog = false;
        if (!a.kernelLog.empty()) {
            std::ifstream in(a.kernelLog);
            if (in) {
                log.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
                haveLog = true;
            }
        } else if (FILE* p = popen("journalctl -k -b --no-pager 2>/dev/null", "r")) {
            char buf[4096];
            std::size_t n;
            while ((n = std::fread(buf, 1, sizeof buf, p)) > 0) log.append(buf, n);
            haveLog = pclose(p) == 0 && !log.empty();
        }
        std::printf("\nFailed USB connections this boot (kernel log):\n");
        if (!haveLog) {
            std::printf("  kernel log not readable (try: journalctl -k -b | grep -i usb)\n");
        } else {
            const auto failures = parseEnumerationFailures(log);
            if (failures.empty()) std::printf("  none\n");
            std::set<std::string> shown;  // each note once
            for (const auto& f : failures) {
                if (f.videoFailed && f.errors == 0 && !f.gaveUp)
                    std::printf("  port %s: found, but its video driver failed to start, last at %s\n", f.port.c_str(), f.lastTime.c_str());
                else
                    std::printf("  port %s: %u failed step%s%s, last at %s\n", f.port.c_str(), f.errors, f.errors == 1 ? "" : "s",
                                f.gaveUp ? ", the kernel gave up" : "", f.lastTime.c_str());
                if (const auto path = usbPath(a.sys, f.port)) {
                    std::string where = "    on " + controllerName(path->controller);
                    for (const auto& hub : path->hubs)
                        where += ", through hub " + hub.port +
                                 (hub.id.vid == 0 && hub.id.pid == 0 ? " (not connected now)"
                                                                     : " (" + hex4(hub.id.vid) + ":" + hex4(hub.id.pid) + ")");
                    std::printf("%s\n", where.c_str());
                    for (const auto& hint : usbPathHints(*path))
                        if (shown.insert(hint).second) std::printf("    note: %s\n", hint.c_str());
                }
            }
            if (!failures.empty())
                std::printf("  A device that fails here never appears as a camera. Try a port on another USB controller, with "
                            "no hub or hub-based cable in between (docs/port/HC-0.md).\n");
        }

        // Seen on USB but no video device: lsusb lists the camera, yet no app can open it.
        const auto unbound = unboundVideoDevices(a.sys);
        if (!unbound.empty()) {
            std::printf("\nCameras on USB whose video could not start:\n");
            for (const auto& d : unbound)
                std::printf("  %s  %s:%s  %s\n", d.port.c_str(), hex4(d.id.vid).c_str(), hex4(d.id.pid).c_str(), d.product.c_str());
            std::printf("  The computer sees these devices, but their video driver could not start them, so they have no /dev/video\n"
                        "  and no app can open them. Error -71 here is a signal problem: try another cable, remove couplers or\n"
                        "  extensions, or use another USB port.\n");
        }
    }
#else
    std::printf("Camera enumeration on this platform is not in ircam-doctor yet.\n");
#endif

#ifdef IRCAM_HAVE_LIBUSB
    {
        auto p3 = std::make_unique<P3LibusbBackend>();
        const auto devices = p3->enumerate();
        std::printf("\nThermal Master P3 (libusb):\n");
        if (devices.empty()) std::printf("  none found\n");
        for (const auto& d : devices) {
            describe(d);
            grabs.emplace_back(std::make_unique<P3LibusbBackend>(), d);
        }
    }
#endif

    if (a.synthetic) {
        auto synthetic = std::make_unique<SyntheticP2Backend>();
        const auto d = synthetic->enumerate().front();
        std::printf("\nSynthetic camera:\n");
        describe(d);
        grabs.emplace_back(std::move(synthetic), d);
    }

    if (a.grab) {
        for (auto& [backend, device] : grabs) {
            std::printf("\nGrab %u frames from %s:\n", a.frames, device.node.empty() ? device.id.c_str() : device.node.c_str());
            ok &= grab(*backend, device, a.frames);
        }
    }
    if (grabs.empty()) std::printf("\nNo camera to grab from.\n");

    if (a.watch > 0) {
#ifdef __linux__
        V4l2Backend::Options o;
        o.sysRoot = a.sys;
        o.devRoot = a.dev;
        o.allDevices = a.all;
        V4l2Backend watcher(o);
        std::mutex printMutex;
        std::atomic<unsigned> events{0};
        watcher.setHotplugCallback([&](const HotplugEvent& e) {
            std::lock_guard<std::mutex> lock(printMutex);
            events++;
            // Short line only: a removed device has no sysfs left, and udev may not have set an added node's ACL yet.
            std::printf("  %-7s %s  %s:%s  %s%s\n", e.kind == HotplugEvent::Kind::Added ? "ADDED" : "REMOVED", e.device.node.c_str(),
                        hex4(e.device.usb.vid).c_str(), hex4(e.device.usb.pid).c_str(), e.device.name.c_str(),
                        e.device.models.empty() ? "" : "  (supported)");
            std::fflush(stdout);
        });
        std::printf("\nWatching for camera hot-plug for %u s (unplug and replug the camera now)...\n", a.watch);
        std::fflush(stdout);
        std::this_thread::sleep_for(std::chrono::seconds(a.watch));
        watcher.setHotplugCallback(nullptr);
        std::printf("Hot-plug events seen: %u\n", events.load());
#else
        std::printf("\n--watch is not available on this platform yet.\n");
#endif
    }
    return ok ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; i++) {
        const std::string s = argv[i];
        if (s == "--frames" && i + 1 < argc) a.frames = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
        else if (s == "--all") a.all = true;
        else if (s == "--no-grab") a.grab = false;
        else if (s == "--synthetic") a.synthetic = true;
        else if (s == "--kernel-log" && i + 1 < argc) a.kernelLog = argv[++i];
        else if (s == "--watch" && i + 1 < argc) a.watch = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
        else if (s == "--sys" && i + 1 < argc) a.sys = argv[++i];
        else if (s == "--dev" && i + 1 < argc) a.dev = argv[++i];
        else {
            std::fprintf(stderr, "usage: ircam-doctor [--frames N] [--all] [--no-grab] [--synthetic] [--watch SECONDS] [--kernel-log FILE] [--sys DIR] [--dev DIR]\n");
            return 2;
        }
    }
    if (a.frames == 0) a.frames = 1;
#ifdef __linux__
    g_sysRoot = a.sys;
#endif
    return run(a);
}

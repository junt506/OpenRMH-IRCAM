// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// usb_path: the controller and hubs between a port and the computer, and failed enumerations in the kernel log,
// on a fake sysfs tree shaped like the owner's desktop at HC-0 (docs/port/HC-0.md).

#include <filesystem>
#include <fstream>
#include <random>
#include <string>

#include "doctest.h"

#include "ircam/camera/usb_path.h"

namespace fs = std::filesystem;
using ircam::UsbId;
using namespace ircam::cam;

namespace {

struct FakeSys {
    fs::path root;
    FakeSys() : root(fs::temp_directory_path() / ("ircam_usbpath_" + std::to_string(std::random_device{}()))) {
        fs::create_directories(root / "bus" / "usb" / "devices");
    }
    ~FakeSys() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    static void put(const fs::path& p, const std::string& text) {
        fs::create_directories(p.parent_path());
        std::ofstream(p) << text << "\n";
    }
    void link(const fs::path& target, const std::string& name) {
        fs::create_directory_symlink(fs::relative(target, root / "bus" / "usb" / "devices"), root / "bus" / "usb" / "devices" / name);
    }
    // A PCI xHCI controller with root hub usbN; returns the root hub directory.
    fs::path controller(const std::string& pci, const std::string& vendor, const std::string& device, int bus) {
        const fs::path dir = root / "devices" / "pci0000:00" / pci;
        put(dir / "vendor", vendor);
        put(dir / "device", device);
        const fs::path hub = dir / ("usb" + std::to_string(bus));
        fs::create_directories(hub);
        link(hub, "usb" + std::to_string(bus));
        return hub;
    }
    fs::path device(const fs::path& parent, const std::string& port, const std::string& vid, const std::string& pid,
                    const std::string& product) {
        const fs::path dir = parent / port;
        put(dir / "idVendor", vid);
        put(dir / "idProduct", pid);
        put(dir / "product", product);
        link(dir, port);
        return dir;
    }
};

}  // namespace

TEST_CASE("usbPath: a camera straight on a chipset port, and the hint about that controller") {
    FakeSys sys;
    const fs::path usb1 = sys.controller("0000:13:00.0", "0x1022", "0x43f7", 1);
    const fs::path cam = sys.device(usb1, "1-3", "3474", "4281", "Camera");
    FakeSys::put(cam / "1-3:1.0" / "video4linux" / "video2" / "index", "0");

    CHECK(usbPortOf(cam / "1-3:1.0" / "video4linux" / "video2") == std::optional<std::string>("1-3"));
    const auto path = usbPath(sys.root, "1-3");
    REQUIRE(path);
    CHECK(path->bus == 1);
    CHECK(path->controllerPci == "0000:13:00.0");
    CHECK(path->controller == UsbId{0x1022, 0x43f7});
    CHECK(path->hubs.empty());
    CHECK(controllerName(path->controller) == "AMD 600-series chipset USB 3.2");
    const auto hints = usbPathHints(*path);
    REQUIRE(hints.size() == 1);
    CHECK(hints[0].find("CPU's own USB ports") != std::string::npos);
}

TEST_CASE("usbPath: a CPU port through the VIA hub chip, also for a port with no device (failed enumeration)") {
    FakeSys sys;
    const fs::path usb7 = sys.controller("0000:18:00.4", "0x1022", "0x15b7", 7);
    sys.device(usb7, "7-2", "2109", "2210", "USB2.0 Hub");

    const auto path = usbPath(sys.root, "7-2.1");  // the camera's port: no directory, it never enumerated
    REQUIRE(path);
    CHECK(path->controller == UsbId{0x1022, 0x15b7});
    CHECK(controllerName(path->controller) == "AMD Raphael/Granite Ridge CPU USB 3.1");
    REQUIRE(path->hubs.size() == 1);
    CHECK(path->hubs[0].port == "7-2");
    CHECK(path->hubs[0].id == UsbId{0x2109, 0x2210});
    CHECK(path->hubs[0].product == "USB2.0 Hub");
    const auto hints = usbPathHints(*path);
    REQUIRE(hints.size() == 1);  // the CPU controller has no hint, the hub does
    CHECK(hints[0].rfind("hub 7-2: ", 0) == 0);

    const auto direct = usbPath(sys.root, "7-2");
    REQUIRE(direct);
    CHECK(direct->hubs.empty());
    CHECK(usbPathHints(*direct).empty());
}

TEST_CASE("usbPath: malformed ports and unknown buses") {
    FakeSys sys;
    CHECK_FALSE(usbPath(sys.root, "").has_value());
    CHECK_FALSE(usbPath(sys.root, "usb1").has_value());
    CHECK_FALSE(usbPath(sys.root, "1-").has_value());
    CHECK_FALSE(usbPath(sys.root, "1-3.x").has_value());
    CHECK_FALSE(usbPath(sys.root, "9-1").has_value());  // no usb9 in this tree
    CHECK(controllerName({0x8086, 0x7ae0}) == "Intel USB (PCI 8086:7ae0)");
    CHECK(controllerName({0x1b21, 0x2142}) == "PCI 1b21:2142");
}

TEST_CASE("parseEnumerationFailures: the kernel log of the evening of HC-0") {
    const char* log =
        "Dec 09 21:15:14 fedora kernel: usb 1-3: new high-speed USB device number 77 using xhci_hcd\n"
        "Dec 09 21:15:19 fedora kernel: usb 1-3: Device not responding to setup address.\n"
        "Dec 09 21:15:24 fedora kernel: usb 1-3: device not accepting address 77, error -71\n"
        "Dec 09 21:15:35 fedora kernel: usb 1-3: device not accepting address 78, error -71\n"
        "Dec 09 21:15:35 fedora kernel: usb usb1-port3: attempt power cycle\n"
        "Dec 09 21:15:55 fedora kernel: usb usb1-port3: unable to enumerate USB device\n"
        "Dec 09 21:16:56 fedora kernel: usb 7-2: new high-speed USB device number 21 using xhci_hcd\n"
        "Dec 09 21:16:56 fedora kernel: usb 7-2: device descriptor read/64, error -71\n"
        "Dec 09 21:16:56 fedora kernel: usb 7-2: New USB device found, idVendor=3474, idProduct=4281, bcdDevice= 2.00\n"
        "Dec 09 21:25:33 fedora kernel: usb 7-1.1: device descriptor read/64, error -71\n"
        "Dec 09 21:25:36 fedora kernel: usb 7-1.1: device not accepting address 30, error -71\n"
        "Dec 09 21:25:36 fedora kernel: usb 7-1-port1: unable to enumerate USB device\n"
        "Dec 09 21:30:00 fedora kernel: usb 3-2: device not accepting address 15, error -71\n"
        "Dec 09 21:30:01 fedora kernel: usb 3-2: New USB device found, idVendor=046d, idProduct=c52b, bcdDevice=12.11\n"
        "Dec 09 21:31:00 fedora kernel: wlp17s0: disconnect from AP\n";
    const auto failures = parseEnumerationFailures(log);
    REQUIRE(failures.size() == 2);  // 7-2 and 3-2 recovered with a success
    CHECK(failures[0].port == "1-3");
    CHECK(failures[0].errors == 2);
    CHECK(failures[0].gaveUp);
    CHECK(failures[0].lastTime == "Dec 09 21:15:55");
    CHECK(failures[1].port == "7-1.1");
    CHECK(failures[1].errors == 2);
    CHECK(failures[1].gaveUp);
    CHECK(parseEnumerationFailures("").empty());
    CHECK(parseEnumerationFailures("no usb here\n usb : nothing\n").empty());
}

TEST_CASE("parseEnumerationFailures: found on USB, but the video driver could not start it (2026-12-11 extension cable)") {
    // Enumeration succeeded after retries, then uvcvideo's first video request failed: no /dev/video, no camera in the
    // app, while lsusb shows the device. That is a failure too.
    const char* log =
        "Dec 11 13:36:15 fedora kernel: usb 5-1: device not accepting address 12, error -71\n"
        "Dec 11 13:36:16 fedora kernel: usb 5-1: New USB device found, idVendor=3474, idProduct=4281, bcdDevice= 2.00\n"
        "Dec 11 13:36:16 fedora kernel: uvcvideo 5-1:1.0: Found UVC 1.10 device Camera (3474:4281)\n"
        "Dec 11 13:36:16 fedora kernel: uvcvideo 5-1:1.1: Failed to query (GET_CUR) UVC probe control : -71 (exp. 34).\n"
        "Dec 11 13:36:16 fedora kernel: uvcvideo 5-1:1.1: Failed to initialize the device (-71).\n"
        "Dec 11 13:36:16 fedora kernel: uvcvideo 5-1:1.0: probe with driver uvcvideo failed with error -71\n";
    const auto failures = parseEnumerationFailures(log);
    REQUIRE(failures.size() == 1);
    CHECK(failures[0].port == "5-1");
    CHECK(failures[0].videoFailed);
    CHECK(failures[0].errors == 0);  // the address errors were cleared by the later success
    CHECK(failures[0].lastTime == "Dec 11 13:36:16");
    // A later successful start clears it.
    const std::string fixed = std::string(log) +
        "Dec 11 13:50:00 fedora kernel: usb 5-1: New USB device found, idVendor=3474, idProduct=4281, bcdDevice= 2.00\n"
        "Dec 11 13:50:00 fedora kernel: uvcvideo 5-1:1.0: Found UVC 1.10 device Camera (3474:4281)\n";
    CHECK(parseEnumerationFailures(fixed).empty());
}

TEST_CASE("unboundVideoDevices: a video-class interface no driver claimed") {
    FakeSys sys;
    const fs::path hub = sys.controller("0000:13:00.3", "0x1022", "0x15b6", 5);
    const fs::path cam = sys.device(hub, "5-1", "3474", "4281", "Camera");
    FakeSys::put(cam / "5-1:1.0" / "bInterfaceClass", "0e");  // video control: no driver link
    FakeSys::put(cam / "5-1:1.1" / "bInterfaceClass", "0e");
    const fs::path mouse = sys.device(hub, "5-2", "046d", "c52b", "Receiver");
    FakeSys::put(mouse / "5-2:1.0" / "bInterfaceClass", "03");  // not video: ignored
    const fs::path webcam = sys.device(hub, "5-3", "046d", "0943", "Brio");
    FakeSys::put(webcam / "5-3:1.0" / "bInterfaceClass", "0e");
    fs::create_directories(sys.root / "bus" / "usb" / "drivers" / "uvcvideo");
    fs::create_directory_symlink(sys.root / "bus" / "usb" / "drivers" / "uvcvideo", webcam / "5-3:1.0" / "driver");
    const auto unbound = unboundVideoDevices(sys.root);
    REQUIRE(unbound.size() == 1);
    CHECK(unbound[0].port == "5-1");
    CHECK(unbound[0].id.vid == 0x3474);
    CHECK(unbound[0].id.pid == 0x4281);
    CHECK(unbound[0].product == "Camera");
    CHECK(unboundVideoDevices(sys.root / "nope").empty());
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// V4L2 enumeration and format choice against a fake sysfs tree. Capture itself needs the camera (HC-1).

#include <filesystem>
#include <fstream>
#include <random>
#include <string>

#include "doctest.h"
#include "ircam/camera/v4l2_backend.h"

namespace fs = std::filesystem;
using ircam::cam::DeviceInfo;

namespace {

struct FakeSys {
    fs::path root;
    FakeSys() : root(fs::temp_directory_path() / ("ircam_sys_" + std::to_string(std::random_device{}()))) {
        fs::create_directories(root / "class" / "video4linux");
    }
    ~FakeSys() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    static void put(const fs::path& p, const std::string& text) {
        fs::create_directories(p.parent_path());
        std::ofstream(p) << text << "\n";
    }
    // A USB camera at port `port` with video nodes `nodes` (name, index) on interface 1.0.
    void usbCamera(const std::string& port, const std::string& vid, const std::string& pid, const std::string& product,
                   const std::vector<std::pair<std::string, int>>& nodes) {
        const fs::path usb = root / "devices" / "pci0000:00" / "usb3" / port;
        put(usb / "idVendor", vid);
        put(usb / "idProduct", pid);
        put(usb / "product", product);
        for (const auto& [node, index] : nodes) {
            const fs::path dev = usb / (port + ":1.0") / "video4linux" / node;
            put(dev / "index", std::to_string(index));
            put(dev / "name", product);
            fs::create_directory_symlink(fs::relative(dev, root / "class" / "video4linux"), root / "class" / "video4linux" / node);
        }
    }
};

}  // namespace

TEST_CASE("V4L2 enumeration: the P2's capture node by VID:PID, not its metadata node or other cameras") {
    FakeSys sys;
    sys.usbCamera("3-2", "3474", "4281", "Camera", {{"video2", 0}, {"video3", 1}});
    sys.usbCamera("3-1", "04f2", "b6dd", "Integrated Webcam", {{"video0", 0}, {"video1", 1}});
    const auto devices = ircam::cam::enumerateV4l2(sys.root, "/dev");
    REQUIRE(devices.size() == 1);
    const DeviceInfo& d = devices[0];
    CHECK(d.backend == "v4l2");
    CHECK(d.node == "/dev/video2");
    CHECK(d.usb == ircam::UsbId{0x3474, 0x4281});
    REQUIRE_FALSE(d.models.empty());
    CHECK(d.models.front() == ircam::kThermalMasterP2);
    CHECK(d.name.find("Thermal Master P2") != std::string::npos);

    const auto all = ircam::cam::enumerateV4l2(sys.root, "/dev", true);
    REQUIRE(all.size() == 2);
    CHECK(all[0].node == "/dev/video0");  // sorted by node
    CHECK(all[0].models.empty());
    CHECK(all[0].name == "Integrated Webcam");
}

TEST_CASE("V4L2 enumeration: no sysfs, no cameras, no crash") {
    CHECK(ircam::cam::enumerateV4l2("/nonexistent/sys", "/dev").empty());
    FakeSys sys;
    CHECK(ircam::cam::enumerateV4l2(sys.root, "/dev").empty());
}

TEST_CASE("V4L2 format: the documented sensor size of the camera's pool, YUYV") {
    DeviceInfo p2;
    p2.models = {ircam::kThermalMasterP2};
    const auto f = ircam::cam::preferredFormat(p2);
    REQUIRE(f.has_value());
    CHECK(f->width == 256);
    CHECK(f->height == 386);
    CHECK(f->pixelFormat == ircam::cam::kFourccYUYV);
    CHECK(f->fps == 25.0);
    DeviceInfo t2l;  // pools 1/3: no fixed stream, keep the node's format
    t2l.models = {2};
    CHECK_FALSE(ircam::cam::preferredFormat(t2l).has_value());
    DeviceInfo p3;  // pool 5 is not a V4L2 camera
    p3.models = {25};
    CHECK_FALSE(ircam::cam::preferredFormat(p3).has_value());
    DeviceInfo thor;  // pool 6: the H264-labelled raw stream, from its profile
    thor.models = {26};
    const auto t = ircam::cam::preferredFormat(thor);
    REQUIRE(t.has_value());
    CHECK(ircam::cam::fourccText(t->pixelFormat) == "H264");
    CHECK(t->width == 256);
    CHECK(t->height == 192);
    DeviceInfo unknown;
    CHECK_FALSE(ircam::cam::preferredFormat(unknown).has_value());
}

TEST_CASE("V4L2 backend: opening a node that is not a camera fails cleanly") {
    ircam::cam::V4l2Backend backend;
    DeviceInfo d;
    d.backend = "v4l2";
    d.node = "/nonexistent/video9";
    std::string error;
    CHECK_FALSE(backend.open(d, &error));
    CHECK_FALSE(error.empty());
    CHECK_FALSE(backend.isOpen());
    CHECK_FALSE(backend.start([](const ircam::cam::Frame&) {}, &error));
    d.node = "/dev/null";  // opens, but VIDIOC_QUERYCAP fails
    CHECK_FALSE(backend.open(d, &error));
    CHECK_FALSE(backend.isOpen());
}

TEST_CASE("uevent parsing: kernel messages, not udev's re-broadcasts") {
    const char msg[] = "add@/devices/pci0000:00/usb3/3-2/3-2:1.0/video4linux/video2\0ACTION=add\0"
                       "DEVPATH=/devices/pci0000:00/usb3/3-2/3-2:1.0/video4linux/video2\0SUBSYSTEM=video4linux\0"
                       "MAJOR=81\0MINOR=2\0DEVNAME=video2\0SEQNUM=4242";
    const auto e = ircam::cam::parseUevent({msg, sizeof msg - 1});
    REQUIRE(e.has_value());
    CHECK(e->action == "add");
    CHECK(e->devpath == "/devices/pci0000:00/usb3/3-2/3-2:1.0/video4linux/video2");
    CHECK(e->subsystem == "video4linux");
    CHECK(e->vars.at("DEVNAME") == "video2");
    CHECK(e->vars.at("SEQNUM") == "4242");

    const char udev[] = "libudev\0\xfe\xed\xca\xfe";
    CHECK_FALSE(ircam::cam::parseUevent({udev, sizeof udev - 1}).has_value());
    const char junk[] = "no at sign";
    CHECK_FALSE(ircam::cam::parseUevent({junk, sizeof junk - 1}).has_value());
    const char mismatch[] = "add@/devices/x\0ACTION=remove\0SUBSYSTEM=usb";
    CHECK_FALSE(ircam::cam::parseUevent({mismatch, sizeof mismatch - 1}).has_value());
    CHECK_FALSE(ircam::cam::parseUevent({}).has_value());
}

TEST_CASE("hot-plug: Removed and Added from two enumerations") {
    DeviceInfo a, b, c;
    a.backend = b.backend = c.backend = "v4l2";
    a.id = "/sys/a";
    b.id = "/sys/b";
    c.id = "/sys/c";
    const auto events = ircam::cam::diffDevices({a, b}, {b, c});
    REQUIRE(events.size() == 2);
    CHECK(events[0].kind == ircam::cam::HotplugEvent::Kind::Removed);
    CHECK(events[0].device.id == "/sys/a");
    CHECK(events[1].kind == ircam::cam::HotplugEvent::Kind::Added);
    CHECK(events[1].device.id == "/sys/c");
    CHECK(ircam::cam::diffDevices({a}, {a}).empty());
}

TEST_CASE("hot-plug: the uevent monitor starts and stops without privileges") {
    ircam::cam::UeventMonitor monitor;
    std::string error;
    if (!monitor.start([](const ircam::cam::Uevent&) {}, &error)) {
        MESSAGE("netlink uevents unavailable here (container?): " << error);  // works on a desktop; HC-1 checks replug
        return;
    }
    CHECK(monitor.running());
    monitor.stop();
    CHECK_FALSE(monitor.running());
    ircam::cam::V4l2Backend backend({"/nonexistent/sys", "/dev", false, 4});
    backend.setHotplugCallback([](const ircam::cam::HotplugEvent&) {});
    backend.setHotplugCallback({});
}

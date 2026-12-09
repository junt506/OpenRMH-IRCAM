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

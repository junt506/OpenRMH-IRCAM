// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// CAM-01: 27 entries with fixed indices, alphabetical display order; CAM-17: VID:PID lookup.

#include <algorithm>
#include <cctype>
#include <string>

#include "doctest.h"
#include "ircam/cameras.h"

namespace {
std::string lower(std::string_view s) {
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return out;
}
}  // namespace

TEST_CASE("CAM-01: 27 entries, fixed indices, every camera has a pool") {
    REQUIRE(ircam::cameraCount() == 27);
    CHECK(ircam::camera(ircam::kSnapshotAnalysisMode)->name == "Snapshot Analysis Mode");
    CHECK(ircam::camera(ircam::kRecordingAnalysisMode)->name == "Recording Analysis Mode");
    CHECK(ircam::camera(0)->isAnalysisMode());
    for (int i = 2; i < 27; ++i) {
        auto c = ircam::camera(i);
        REQUIRE(c.has_value());
        CAPTURE(c->name);
        CHECK(c->pool >= 1);
        CHECK(c->pool <= 6);
        CHECK(c->frameRate == 25.0);
        CHECK_FALSE(c->deviceNames.empty());
    }
    CHECK_FALSE(ircam::camera(27).has_value());
}

TEST_CASE("Thermal Master P2 is index 18, pool 4, name 'Camera', USB 3474:4281") {
    auto p2 = ircam::camera(ircam::kThermalMasterP2);
    REQUIRE(p2.has_value());
    CHECK(p2->name == "Thermal Master P2");
    CHECK(p2->pool == 4);
    CHECK(p2->supportsHighRange);
    REQUIRE(p2->deviceNames.size() == 1);
    CHECK(p2->deviceNames[0] == "Camera");
    REQUIRE(p2->usbIds.size() == 1);
    CHECK(p2->usbIds[0] == ircam::UsbId{0x3474, 0x4281});
    CHECK(ircam::camerasForUsbId({0x3474, 0x4281}) == std::vector<int>{ircam::kThermalMasterP2});
    // The P2 Pro is a different camera on a different pool - never confuse them.
    auto p2pro = ircam::camerasForUsbId({0x0BDA, 0x5830});
    REQUIRE(p2pro.size() == 1);
    CHECK(ircam::camera(p2pro[0])->pool == 2);
}

TEST_CASE("display order: analysis modes first, then alphabetical (case-insensitive)") {
    const auto& order = ircam::cameraDisplayOrder();
    REQUIRE(order.size() == 27);
    CHECK(order[0] == 0);
    CHECK(order[1] == 1);
    for (std::size_t i = 3; i < order.size(); ++i)
        CHECK(lower(ircam::camera(order[i - 1])->name) <= lower(ircam::camera(order[i])->name));
    for (int i = 0; i < 27; ++i) CHECK(ircam::cameraIndexAtDisplayPosition(ircam::cameraDisplayPosition(i)) == i);
    CHECK(ircam::cameraIndexAtDisplayPosition(-1) == ircam::kSnapshotAnalysisMode);
    CHECK(ircam::cameraDisplayPosition(99) == -1);
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Camera profiles (core/cameras/*.json, ADR-012): every field the author's resource header also defines must agree
// with it, so a profile can never quietly change what the legacy code paths do.

#include <set>
#include <string>

#include "doctest.h"
#include <RMH_SupportedIRCameras_Resources.h>

#include "ircam/camera_profile.h"
#include "ircam/cameras.h"
#include "ircam/live_camera.h"

using ircam::CameraProfile;
using ircam::ControlPath;

namespace {

// A valid pool 1 profile to break one field at a time.
const char* kValid = R"({
  "schema": 1, "camera": 2, "name": "InfiRay T2L", "pool": 1, "fps": 25.0, "transport": "uvc", "stream": null,
  "pixelOffset": {"x": 0, "y": 0},
  "range": {"high": false, "control": "uvc-zoom", "lowCommand": "0x8020", "highCommand": "0x8021"},
  "nuc": {"control": "uvc-zoom", "command": "0x8000"},
  "config": {"control": "uvc-zoom"},
  "firmware": {"emissivity": null, "reflectedC": null}
})";

std::string replaced(std::string s, const std::string& from, const std::string& to) {
    const auto at = s.find(from);
    REQUIRE(at != std::string::npos);
    return s.replace(at, from.size(), to);
}

std::string parseError(const std::string& json) {
    std::string error;
    CHECK_FALSE(ircam::parseCameraProfile(json, &error).has_value());
    return error;
}

}  // namespace

TEST_CASE("every live camera has exactly one built-in profile") {
    const auto& profiles = ircam::cameraProfiles();
    std::set<int> seen;
    for (const auto& p : profiles) CHECK(seen.insert(p.camera).second);
    for (int i = 0; i < ircam::cameraCount(); i++) {
        const auto m = ircam::camera(i);
        REQUIRE(m);
        CHECK_MESSAGE((ircam::cameraProfile(i) != nullptr) == !m->isAnalysisMode(), "camera " << i);
    }
    CHECK(profiles.size() == static_cast<size_t>(ircam::cameraCount() - 2));
    CHECK(ircam::cameraProfile(ircam::kSnapshotAnalysisMode) == nullptr);
    CHECK(ircam::cameraProfile(999) == nullptr);
}

TEST_CASE("profiles agree with the author's camera table") {
    for (const auto& p : ircam::cameraProfiles()) {
        CAPTURE(p.name);
        const auto m = ircam::camera(p.camera);
        REQUIRE(m);
        CHECK(p.name == m->name);
        CHECK(p.pool == m->pool);
        CHECK(p.fps == m->frameRate);
        CHECK(p.supportsHighRange == m->supportsHighRange);
    }
}

TEST_CASE("profile geometry agrees with the legacy connect path") {
    for (const auto& p : ircam::cameraProfiles()) {
        CAPTURE(p.name);
        // Pools 1/3 take any frame size; 256x196 is a T2L-like frame with 4 metadata rows.
        const std::uint32_t w = p.stream ? p.stream->width : 256, h = p.stream ? p.stream->height : 196;
        std::string error;
        const auto cam = ircam::setupLiveCamera(p.camera, w, h, &error);
        REQUIRE_MESSAGE(cam, error);
        CHECK((*cam)->FrameWidthPixelOffset == p.pixelOffsetX);
        CHECK((*cam)->FrameHeightPixelOffset == p.pixelOffsetY);
        if (p.stream) {
            CHECK((*cam)->FrameWidth == p.stream->width);
            CHECK((*cam)->FrameHeight == p.stream->height);
        }
    }
}

TEST_CASE("profile streams match the pool macros") {
    for (const auto& p : ircam::cameraProfiles()) {
        CAPTURE(p.name);
        switch (p.pool) {
            case 1:
            case 3:
                CHECK_FALSE(p.stream);
                CHECK(p.transport == CameraProfile::Transport::Uvc);
                break;
            case 2:
                REQUIRE(p.stream);
                CHECK(p.stream->width == _SupporteredeThermalCameraPool2_SensorWidthWithThermalData);
                CHECK(p.stream->height == _SupporteredeThermalCameraPool2_SensorHeightWithThermalData);
                CHECK(p.stream->pixelFormat == "YUYV");
                break;
            case 4:
            case 5:  // the P3 delivers the P2's 256x386 YUY2 layout over its vendor interface
                REQUIRE(p.stream);
                CHECK(p.stream->width == _SupporteredeThermalCameraPool4_SensorWidthWithThermalData);
                CHECK(p.stream->height == _SupporteredeThermalCameraPool4_SensorHeightWithThermalData);
                CHECK(p.stream->pixelFormat == "YUYV");
                CHECK(p.transport == (p.pool == 5 ? CameraProfile::Transport::VendorUsb : CameraProfile::Transport::Uvc));
                break;
            case 6:
                REQUIRE(p.stream);
                CHECK(p.stream->width == _SupporteredeThermalCameraPool6_SensorWidthWithThermalData);
                CHECK(p.stream->height == _SupporteredeThermalCameraPool6_SensorHeightWithThermalData);
                CHECK(p.stream->pixelFormat == "H264");
                CHECK(p.stream->rawBytes == _SupporteredeThermalCameraPool6_RawFrameSizeBytes);
                break;
            default:
                FAIL("unexpected pool");
        }
    }
}

TEST_CASE("profile controls are the ones the legacy routines implement") {
    // RMH_IRThermalCamera_CalibrateIRCamera / _SetIRCameraTemperatureRange / _SaveConfigParametersToCamera
    for (const auto& p : ircam::cameraProfiles()) {
        CAPTURE(p.name);
        if (p.pool == 1 || p.pool == 3) {
            CHECK(p.nucControl == ControlPath::UvcZoom);
            CHECK(p.rangeControl == ControlPath::UvcZoom);
            CHECK(p.configControl == ControlPath::UvcZoom);
            CHECK(p.nucCommand == (p.pool == 1 ? _IRCameraPool1_NUCCalibrationCommand : _IRCameraPool3_NUCCalibrationCommand));
            CHECK(p.rangeLowCommand ==
                  (p.pool == 1 ? _IRCameraPool1_TemperatureRange_LowRangeREG : _IRCameraPool3_TemperatureRange_LowRangeREG));
            CHECK(p.rangeHighCommand ==
                  (p.pool == 1 ? _IRCameraPool1_TemperatureRange_HighRangeREG : _IRCameraPool3_TemperatureRange_HighRangeREG));
        } else if (p.pool == 5) {
            CHECK(p.nucControl == ControlPath::VendorUsb);
            CHECK(p.rangeControl == ControlPath::VendorUsb);
            CHECK(p.configControl == ControlPath::None);
        } else {
            CHECK(p.nucControl == ControlPath::None);
            CHECK(p.rangeControl == ControlPath::None);
            CHECK(p.configControl == ControlPath::None);
        }
        // Unknown until measured at HC-3; a profile must not guess.
        CHECK_FALSE(p.firmwareEmissivity);
        CHECK_FALSE(p.firmwareReflectedC);
    }
}

TEST_CASE("the profile parser is strict") {
    std::string error;
    const auto ok = ircam::parseCameraProfile(kValid, &error);
    REQUIRE_MESSAGE(ok, error);
    CHECK(ok->nucCommand == 0x8000);
    CHECK(ok->rangeHighCommand == 0x8021);

    CHECK(parseError("{") == "not valid JSON");
    CHECK(parseError("[]") == "profile: expected an object");
    CHECK(parseError(replaced(kValid, "\"schema\": 1", "\"schema\": 2")) == "profile.schema: only schema 1 is known");
    CHECK(parseError(replaced(kValid, "\"fps\": 25.0", "\"fps\": 25.0, \"fsp\": 1")) == "profile: unknown key \"fsp\"");
    CHECK(parseError(replaced(kValid, "\"fps\": 25.0", "\"fps\": \"25\"")) == "profile.fps: expected a number");
    CHECK(parseError(replaced(kValid, "\"fps\": 25.0", "\"fps\": 0")) == "profile.fps: expected a positive number");
    CHECK(parseError(replaced(kValid, "\"pool\": 1", "\"pool\": 7")) == "profile.pool: expected an integer 0..6");
    CHECK(parseError(replaced(kValid, "\"command\": \"0x8000\"", "\"command\": \"32768\"")) ==
          "nuc.command: expected a hex command like \"0x8000\"");
    CHECK(parseError(replaced(kValid, "\"command\": \"0x8000\"", "\"command\": \"0x10000\"")) ==
          "nuc.command: expected a hex command like \"0x8000\"");
    CHECK(parseError(replaced(kValid, "\"transport\": \"uvc\"", "\"transport\": \"vendor-usb\"")) ==
          "profile: a vendor-usb camera has no UVC zoom control");
    CHECK(parseError(replaced(kValid, "\"config\": {\"control\": \"uvc-zoom\"}", "\"config\": {\"control\": \"vendor-usb\"}")) ==
          "profile: vendor-usb control on a uvc camera");
    CHECK(ircam::parseCameraProfile(
        replaced(kValid, "\"stream\": null", "\"stream\": {\"width\": 256, \"height\": 192, \"pixelFormat\": \"YUYV\"}")));
    CHECK(parseError(replaced(replaced(kValid, "\"stream\": null", "\"stream\": {\"width\": 256, \"height\": 192, \"pixelFormat\": \"YUYV\"}"),
                              "\"y\": 0", "\"y\": 192")) == "pixelOffset: outside the stream");
    CHECK(parseError(replaced(kValid, "\"stream\": null", "\"stream\": {\"width\": 256, \"height\": 192, \"pixelFormat\": \"YUY\"}")) ==
          "stream.pixelFormat: expected a four-character code");
    CHECK(parseError(replaced(kValid, "\"emissivity\": null", "\"emissivity\": 1.5")) == "firmware.emissivity: expected 0 < e <= 1");
    CHECK(parseError(replaced(kValid, "\"nuc\": {\"control\": \"uvc-zoom\", \"command\": \"0x8000\"}", "\"nuc\": {\"control\": \"none\", \"command\": \"0x8000\"}")) ==
          "nuc: unknown key \"command\"");
    CHECK(parseError(replaced(kValid, "\"nuc\": {\"control\": \"uvc-zoom\", \"command\": \"0x8000\"}", "\"nuc\": {}")) ==
          "nuc: missing \"control\"");
}

TEST_CASE("camera identity: USB id first, then the exact device name") {
    CHECK(ircam::identifyCamera({0x3474, 0x4281}, "anything") == std::vector<int>{ircam::kThermalMasterP2});
    // An unknown id falls back to the name; T2L and T2L V2 share "T2L", as in the legacy lists.
    CHECK(ircam::identifyCamera({0x1234, 0x5678}, "T2L") ==
          std::vector<int>{_SupportedThermalCamera_InfiRayT2L, _SupportedThermalCamera_InfiRayT2LV2});
    CHECK(ircam::identifyCamera({0x1234, 0x5678}, "t2l").empty());  // exact, like the legacy comparison
    CHECK(ircam::identifyCamera({0x1234, 0x5678}, "").empty());
    CHECK(ircam::identifyCamera({}, "Integrated Webcam").empty());
}

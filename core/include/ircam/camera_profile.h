// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Camera profiles (handover Phase 2 item 3, ADR-012): one JSON file per supported camera in core/cameras/, built
// into the library. A profile describes what the port needs beyond the author's camera table: the stream to ask
// for, where the thermal block starts, which controls exist and how they are reached, and the firmware's own
// radiometric assumptions. Every field the author's resource header also defines (pool, frame rate, high-range
// support, offsets, commands) must agree with it; tests/core/test_camera_profile.cpp checks that.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ircam/cameras.h"

namespace ircam {

// How a control reaches the camera. UvcZoom: the legacy trick of writing a command word to the UVC zoom control
// (pools 1/3). VendorUsb: a vendor protocol on its own USB interface (pool 5, Thermal Master P3).
enum class ControlPath { None, UvcZoom, VendorUsb };

struct CameraProfile {
    int camera = 0;            // stable camera index (cameras.h)
    std::string name;          // == SupportedCamerasModelNames[camera]
    int pool = 0;
    double fps = 0.0;
    enum class Transport { Uvc, VendorUsb } transport = Transport::Uvc;

    struct Stream {
        std::uint32_t width = 0, height = 0;
        std::string pixelFormat;    // "YUYV", or "H264" for the THOR001's H264-labelled raw stream
        std::uint32_t rawBytes = 0; // exact sample size when the format label does not say it, else 0
    };
    std::optional<Stream> stream;  // empty: no fixed size, use what the camera offers (pools 1/3)

    std::uint32_t pixelOffsetX = 0, pixelOffsetY = 0;  // start of the thermal block in the frame

    bool supportsHighRange = false;
    ControlPath rangeControl = ControlPath::None;
    std::uint16_t rangeLowCommand = 0, rangeHighCommand = 0;  // UvcZoom only
    ControlPath nucControl = ControlPath::None;
    std::uint16_t nucCommand = 0;                             // UvcZoom only
    ControlPath configControl = ControlPath::None;

    // The firmware's own assumptions behind its temperature output (handover §6): unknown until measured (HC-3).
    std::optional<double> firmwareEmissivity;
    std::optional<double> firmwareReflectedC;
};

// Strict: unknown keys, wrong types and inconsistent combinations are errors (profiles are ours; typos must fail).
std::optional<CameraProfile> parseCameraProfile(std::string_view json, std::string* error = nullptr);

const std::vector<CameraProfile>& cameraProfiles();  // the built-in profiles, by camera index
const CameraProfile* cameraProfile(int cameraIndex); // nullptr for the analysis modes or an unknown index

// Camera identity (handover Phase 2 item 3): the USB VID:PID first; if no camera claims it, the device name
// compared exactly, as the legacy app compares DirectShow friendly names. Camera indices in index order.
std::vector<int> identifyCamera(UsbId usb, std::string_view deviceName);

}  // namespace ircam

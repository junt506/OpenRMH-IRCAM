// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The supported-camera table of IRCAM Thermal Viewer, served from the author's
// src/RMH_SupportedIRCameras_Resources.h (source of truth) and the camera -> pool switch in
// RMH_IRThermalCamera_ConnectToThermalCamera(). Indices are stable: saved sessions store them.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ircam {

inline constexpr int kSnapshotAnalysisMode = 0;   // _SnapShotAnalysisMode
inline constexpr int kRecordingAnalysisMode = 1;  // _RecordingAnalysisMode
inline constexpr int kThermalMasterP2 = 18;       // _SupportedThermalCamera_ThermalMasterP2

struct UsbId {
    std::uint16_t vid = 0;
    std::uint16_t pid = 0;
    friend bool operator==(const UsbId&, const UsbId&) = default;
};

struct CameraModel {
    int index = 0;                              // stable legacy macro index
    std::string_view name;                      // SupportedCamerasModelNames[index]
    int pool = 0;                               // 1..6, 0 for the two analysis modes
    double frameRate = 0.0;                     // _SupportedThermalCamera_*_FrameRate
    bool supportsHighRange = false;             // _SupportedThermalCamera_*_SupportsHighRange
    std::span<const std::string> deviceNames;   // DirectShow friendly names the legacy app matches
    std::span<const UsbId> usbIds;              // new: VID:PID identities (defect D7); empty if unknown
    bool isAnalysisMode() const { return pool == 0; }
};

int cameraCount() noexcept;                       // 27
std::optional<CameraModel> camera(int index) noexcept;
const std::vector<int>& cameraDisplayOrder();     // == SupportedCamerasDisplayOrder (alphabetical, 0 and 1 first)
int cameraDisplayPosition(int index) noexcept;    // == RMH_FindCameraDisplayPosition, -1 if unknown
int cameraIndexAtDisplayPosition(int position) noexcept;  // == RMH_GetCameraIndexAtDisplayPosition

// Cameras whose usbIds contain id, in index order (several models can share an id, e.g. P2 Pro clones).
std::vector<int> camerasForUsbId(UsbId id);

}  // namespace ircam

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Camera table built from the author's resource header, compiled verbatim (ADR-005).
// IRCAM_CAMERAS mirrors the switch in RMH_IRThermalCamera_ConnectToThermalCamera() (src/RMH_ThermalCameraSupport_Library.cpp);
// tests/port/check_camera_table.py verifies it against that switch.

#include "ircam/cameras.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include <RMH_SupportedIRCameras_Resources.h>

namespace ircam {
namespace {

// X(macro suffix, pool, device-name vector)
#define IRCAM_CAMERAS(X)                                         \
    X(InfiRayT2L, 1, InfiRayT2LDeviceNames)                      \
    X(InfiRayT2LV2, 3, InfiRayT2LV2DeviceNames)                  \
    X(InfiRayT2Search, 1, InfiRayT2SearchDeviceNames)            \
    X(InfiRayT2SearchV2, 3, InfiRayT2SearchV2DeviceNames)        \
    X(InfiRayT2Sp, 1, InfiRayT2SpDeviceNames)                    \
    X(InfiRayT2SpV2, 3, InfiRayT2SpV2DeviceNames)                \
    X(InfiRayT2Pro, 1, InfiRayT2ProDeviceNames)                  \
    X(InfiRayT2ProV2, 3, InfiRayT2ProV2DeviceNames)              \
    X(InfiRayT3Search, 1, InfiRayT3SearchDeviceNames)            \
    X(InfiRayT3S, 1, InfiRayT3SDeviceNames)                      \
    X(InfiRayT3Pro, 1, InfiRayT3ProDeviceNames)                  \
    X(InfiRayP2, 2, InfiRayP2DeviceNames)                        \
    X(ThermalMasterP2, 4, ThermalMasterP2DeviceNames)            \
    X(InfiRayP2Pro, 2, InfiRayP2ProDeviceNames)                  \
    X(InfiRayDVDL13, 1, InfiRayDVDL13DeviceNames)                \
    X(InfiRayS0Series, 1, InfiRayS0SeriesDeviceNames)            \
    X(InfiRayTiny1C, 2, InfiRayTiny1CDeviceNames)                \
    X(HTIHT301, 1, HTIHT301DeviceNames)                          \
    X(UNITUTi260M, 2, UNITUTi260MDeviceNames)                    \
    X(TOPDONTC001, 2, TOPDONTC001DeviceNames)                    \
    X(TOPDONTC002, 2, TOPDONTC002DeviceNames)                    \
    X(Victor328B, 2, Victor328BDeviceNames)                      \
    X(LODESTARL2, 2, LODESTARL2DeviceNames)                      \
    X(ThermalMasterP3, 5, ThermalMasterP3DeviceNames)            \
    X(ThermalMasterTHOR001, 6, ThermalMasterTHOR001DeviceNames)

// USB identities. Only ids with a documented source are listed (docs/port/HANDOVER.md §2.3);
// the P2 Pro id is shared by InfiRay P2 Pro clones, so matching it still needs the user's choice.
const UsbId kP2Ids[] = {{0x3474, 0x4281}};      // Thermal Master P2 (verify at HC-0)
const UsbId kP2ProIds[] = {{0x0BDA, 0x5830}};   // InfiRay / Thermal Master P2 Pro
const UsbId kP3Ids[] = {{0x3474, 0x45A2}};      // Thermal Master P3

std::span<const UsbId> usbIdsFor(int index) {
    switch (index) {
        case _SupportedThermalCamera_ThermalMasterP2: return kP2Ids;
        case _SupportedThermalCamera_InfiRayP2Pro: return kP2ProIds;
        case _SupportedThermalCamera_ThermalMasterP3: return kP3Ids;
        default: return {};
    }
}

struct Row {
    int index;
    int pool;
    double frameRate;
    bool highRange;
    const std::vector<std::string>* names;
};

#define IRCAM_CAMERA_ROW(N, POOL, NAMES)                                                                           \
    Row{_SupportedThermalCamera_##N, POOL, _SupportedThermalCamera_##N##_FrameRate,                                 \
        _SupportedThermalCamera_##N##_SupportsHighRange, &NAMES},
const Row kRows[] = {IRCAM_CAMERAS(IRCAM_CAMERA_ROW)};
#undef IRCAM_CAMERA_ROW

}  // namespace

int cameraCount() noexcept { return static_cast<int>(SupportedCamerasModelNames.size()); }

std::optional<CameraModel> camera(int index) noexcept {
    if (index < 0 || index >= cameraCount()) return std::nullopt;
    CameraModel m;
    m.index = index;
    m.name = SupportedCamerasModelNames[static_cast<std::size_t>(index)];
    if (index == _SnapShotAnalysisMode || index == _RecordingAnalysisMode) return m;
    for (const Row& r : kRows) {
        if (r.index != index) continue;
        m.pool = r.pool;
        m.frameRate = r.frameRate;
        m.supportsHighRange = r.highRange;
        m.deviceNames = std::span<const std::string>(*r.names);
        m.usbIds = usbIdsFor(index);
        return m;
    }
    return std::nullopt;
}

const std::vector<int>& cameraDisplayOrder() { return SupportedCamerasDisplayOrder; }
int cameraDisplayPosition(int index) noexcept { return RMH_FindCameraDisplayPosition(index); }
int cameraIndexAtDisplayPosition(int position) noexcept { return RMH_GetCameraIndexAtDisplayPosition(position); }

std::vector<int> camerasForUsbId(UsbId id) {
    std::vector<int> out;
    for (int i = 0; i < cameraCount(); ++i)
        for (const UsbId& u : usbIdsFor(i))
            if (u == id) out.push_back(i);
    return out;
}

}  // namespace ircam

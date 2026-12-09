// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The camera setup the legacy app makes when it connects to a live camera, without the GUI and without DirectShow:
// RMH_IRThermalCamera_ConnectToThermalCamera (frame size check, metadata size, InitIRCameraConstants) followed by
// the pixel offsets of RMH_IRThermalCamera_ThermalCameraInitialConnectionEvents_PoolN.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include <RMH_ThermalCameraSupport_Core.h>

namespace ircam {

// cameraIndex: the legacy camera table index; frameWidth x frameHeight: the video format the camera delivers
// (pool 6 always uses its fixed 256 x 192, as the legacy app does). Settings (correction, ambient, reflected,
// humidity, emissivity, distance) are the legacy defaults, which is what the legacy app ends up with for cameras
// whose configuration it cannot read (pool 4; pools 1/3 read theirs from the camera, Phase 6).
// Returns nullopt with the legacy status message for an unsupported frame size or an analysis-mode index.
std::optional<std::unique_ptr<ThermalCameraDevice::IRCameraDeviceFormat>> setupLiveCamera(int cameraIndex, std::uint32_t frameWidth,
                                                                                          std::uint32_t frameHeight,
                                                                                          std::string* error = nullptr);

}  // namespace ircam

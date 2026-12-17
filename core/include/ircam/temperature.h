// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Pixel temperatures under the selected temperature model (ADR-045). Every reading of the port goes through these
// instead of the author's routines directly:
//   - Original: the author's routines, unchanged (RMH_IRThermalCamera_ReadPixelTemperature and friends).
//   - Radiometric (the viewer's default; the library starts with Original): for the cameras that send firmware temperatures (pools 2, 4 and 5: the P2, P2 Pro,
//     P3...) the emissivity, reflected temperature, air temperature, humidity and distance are applied in the radiance
//     domain (ircam/radiometry.h). Other pools have their own physics in the author's code and read as Original.
// For a radiometric camera a 65,536-entry raw -> degC table is built when its settings change and shared by every
// reading (cached per thread, so the per-pixel cost is one lookup). The temperature correction setting is added after.
#pragma once

#include <cstdint>

#include <RMH_ThermalCameraSupport_Core.h>

#include "ircam/radiometry.h"

namespace ircam {

enum class TemperatureModel { Original = 0, Radiometric = 1 };
void setTemperatureModel(TemperatureModel model);  // process-wide; the next reading uses it
TemperatureModel temperatureModel();
// The camera's correction from a check against a thermometer (ADR-051): process-wide, used by the Radiometric model only.
void setApparentCorrection(const radiometry::ApparentCorrection& correction);
radiometry::ApparentCorrection apparentCorrection();
std::uint64_t temperatureTablesBuilt();  // how many raw -> degC tables were built (for tests)

// True when readings of this camera use the radiometric model (the model is Radiometric and the pool is 2, 4 or 5).
bool isRadiometric(const ThermalCameraDevice::IRCameraDeviceFormat& camera);

// RMH_IRThermalCamera_ReadPixelTemperature under the model.
double pixelTemperature(const ThermalCameraDevice::IRCameraDeviceFormat& camera, unsigned short raw);
// RMH_IRThermalCamera_ReadFramePixelTemperature under the model (the same index guard).
double framePixelTemperature(const ThermalCameraDevice::IRCameraDeviceFormat& camera, const unsigned short* thermal,
                             unsigned short x, unsigned short y);
// RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea under the model.
ROIAreaPixelInfoFormat roiAreaPixelInfo(const ThermalCameraDevice::IRCameraDeviceFormat& camera, const unsigned short* thermal,
                                        unsigned int frameWidth, unsigned int x0, unsigned int y0, unsigned int width,
                                        unsigned int height, bool returnPixels, unsigned short* pixels);
// RMH_IRThermalCamera_LinearAutomaticGainControlTemp under the model.
void temperatureAgc(const ThermalCameraDevice::IRCameraDeviceFormat& camera, const unsigned short* thermal, unsigned short* gray,
                    unsigned int width, unsigned int height, double maxOut, double minOut, double maxIn, double minIn,
                    float unitScale, float unitOffset);

}  // namespace ircam

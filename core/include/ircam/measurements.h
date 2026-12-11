// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Readings of the live view's measurement elements through the author's routines: a spot (TM1-TM10,
// RMH_ThermalViewer_ReadAndFormatTempMeasurementsAndLabels) and a region of interest
// (RMH_ThermalViewer_ReadAndFormatROITempAndLabels), with the unit conversion those apply. Positions are image pixels
// (doubles): a spot's are truncated and an ROI's rounded, as the legacy code does.
#pragma once

#include <cstdint>

#include <RMH_ThermalCameraSupport_Core.h>

namespace ircam {

// RMH_IRThermalCamera_ReadFramePixelTemperature x unitScale + unitOffset. The position is truncated, then clamped
// to the image: the original let a spot dragged to the edge read pixel w+1, i.e. the next row (defect D32).
double spotTemperature(ThermalCameraDevice::IRCameraDeviceFormat* camera, const unsigned short* raw, std::uint32_t width,
                       std::uint32_t height, double x, double y, float unitScale, float unitOffset);

struct RoiStatistics {
    double max = 0.0, min = 0.0, average = 0.0;  // in the display unit
    std::uint32_t maxX = 0, maxY = 0, minX = 0, minY = 0;
    std::uint32_t pixels = 0;
};

// RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea over the rectangle, rounded and clipped to the image,
// then max/min/avg x unitScale + unitOffset. A rectangle wholly outside the image has 0 pixels and NaN values.
RoiStatistics roiStatistics(ThermalCameraDevice::IRCameraDeviceFormat* camera, const unsigned short* raw, std::uint32_t width,
                            std::uint32_t height, double x0, double y0, double w, double h, float unitScale, float unitOffset);

}  // namespace ircam

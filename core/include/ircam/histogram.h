// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Histogram binning from the author's OpenGLHistogram (src/RMH_OpenGL_Histogram.h): RMH_OpenGL_FormatHistogramBinData
// Raw / Temp / Line, without the drawing. Arithmetic types follow the original (GLfloat bin width and index, unsigned
// counters, temperatures read as double and stored as float); values outside [min, max] are not counted.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include <RMH_ThermalCameraSupport_Core.h>

namespace ircam {

inline constexpr unsigned kDefaultHistogramBins = 256;  // NumberOfHistogramBins
inline constexpr unsigned kMaxHistogramBins = 16384;     // size of HistDistributionData

struct Histogram {
    std::vector<unsigned int> bins;  // HistDistributionData[0 .. bins)
    unsigned int highest = 0;        // HistHighestBinValue
    // HistBinDataFitScaleFactor = HistogramMaxBinLength / HistHighestBinValue (infinite when nothing was counted).
    float fitScale(unsigned int maxBinLength) const;
};

// Raw sensor values between minBin and maxBin.
Histogram histogramRaw(std::span<const std::uint16_t> raw, unsigned bins, std::uint16_t maxBin, std::uint16_t minBin);

// Pixel temperatures (RMH_IRThermalCamera_ReadPixelTemperature, then * unitScale + unitOffset) between minBin and maxBin.
Histogram histogramTemperature(ThermalCameraDevice::IRCameraDeviceFormat& camera, std::span<const std::uint16_t> raw,
                               unsigned bins, float maxBin, float minBin, float unitScale, float unitOffset);

// Temperatures along a line (RMH_IRThermalCamera_ReadFramePixelTemperature at each point; coordinates truncate to
// unsigned short as the legacy call converts them).
Histogram histogramLine(ThermalCameraDevice::IRCameraDeviceFormat& camera, const std::uint16_t* frame, std::span<const float> xs,
                        std::span<const float> ys, unsigned bins, float maxBin, float minBin, float unitScale, float unitOffset);

}  // namespace ircam

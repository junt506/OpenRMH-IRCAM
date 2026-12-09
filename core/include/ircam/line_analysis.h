// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Temperature lines and the live-view histogram:
//   * line pixel walk: RMH_OpenGL_ReadLineType / RMH_OpenGL_ReadLinePixelCoordinates (src/RMH_OpenGL_Winforms.h);
//   * line max/min/average: the line loop of the live-view update (src/RMH_Application_ThermalViewer.cpp);
//   * histogram binning: RMH_OpenGL_FormatHistogramBinData{Raw,Temp,Line} (src/RMH_OpenGL_Histogram.h).
// GLfloat is float; the float/double mix of the original is kept so results match to the bit.
#pragma once

#include <cstdint>
#include <vector>

#include <RMH_ThermalCameraSupport_Core.h>

namespace ircam {

inline constexpr unsigned kLineMaxPixelLength = 680;  // _MovableLinesMaxPixelLength

struct LineSpecs {
    std::uint16_t type = 0;           // 1-4 diagonal quadrants, 5/6 horizontal, 7/8 vertical, 0 = a single point
    float slope = 0.0f;
    std::uint16_t pixelLength = 0;    // number of samples; the end point itself is not sampled
    float xOffset = 0.0f, yOffset = 0.0f;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    std::vector<float> xs, ys;        // sample coordinates, rounded (RMH_Math_Round) to whole pixels
};

LineSpecs lineType(float x0, float y0, float x1, float y1);
LineSpecs linePixelCoordinates(float x0, float y0, float x1, float y1);

struct LineStatistics {
    double max = 0.0, min = 0.0, average = 0.0;  // in the display unit (scale/offset applied)
    float maxX = 0, maxY = 0, minX = 0, minY = 0;  // line coordinates of the extremes
    std::vector<double> values;                    // per-sample temperatures in the display unit
};

// Line samples are mapped through the live-view rotation (0, 90, 180, 270 degrees) with the native image size and
// aspect ratio, truncated to unsigned short, and read with RMH_IRThermalCamera_ReadFramePixelTemperature.
// Max starts at -10000 and min at 10000 (°C, before the unit conversion); a line of length 0 averages to NaN.
LineStatistics lineStatistics(ThermalCameraDevice::IRCameraDeviceFormat* camera, unsigned short* raw, const LineSpecs& line,
                              double rotationDegrees, double nativeWidth, double nativeHeight, double nativeAspect,
                              float unitScale, float unitOffset);

struct Histogram {
    std::vector<unsigned> bins;
    unsigned highest = 0;     // HistHighestBinValue
    float fitScale = 0.0f;    // HistBinDataFitScaleFactor = maxBinLength / highest (+inf when every bin is empty)
};

// Bin width (max - min) / (bins - 1); index = (value - min) / width, truncated; values outside [0, bins - 1] are
// skipped, so the top bin only collects values at max. A NaN index (max == min) lands in bin 0, which is what the
// x86-64 conversion of NaN to an unsigned index gives in the legacy app (defect D21).
Histogram histogramRaw(const unsigned short* raw, unsigned count, unsigned short maxBin, unsigned short minBin,
                       unsigned binCount = 256, unsigned maxBinLength = 0);
Histogram histogramTemperature(ThermalCameraDevice::IRCameraDeviceFormat* camera, const unsigned short* raw, unsigned count,
                               float maxBin, float minBin, float unitScale, float unitOffset, unsigned short pool,
                               unsigned binCount = 256, unsigned maxBinLength = 0);
Histogram histogramLine(ThermalCameraDevice::IRCameraDeviceFormat* camera, unsigned short* raw, const LineSpecs& line,
                        float maxBin, float minBin, float unitScale, float unitOffset, unsigned binCount = 256,
                        unsigned maxBinLength = 0);

}  // namespace ircam

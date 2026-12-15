// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/line_analysis.h"
#include "ircam/temperature.h"

#include <cmath>
#include <cstdint>
#include <limits>

#include <RMH_MathConversions_Core.h>

namespace ircam {

namespace {

// double/float -> unsigned short as MSVC x64 compiles it (convert to int32, keep the low 16 bits); identical to the
// C++ conversion for every in-range value, and defined for the rest.
std::uint16_t toU16(double v) {
    if (!(v > -2147483648.0 && v < 2147483648.0)) return 0;
    return static_cast<std::uint16_t>(static_cast<std::int32_t>(v));
}

// (unsigned int)BinIndex for a float that passed the range check; NaN gives 0 as on x86-64 (cvttss2si).
unsigned binOf(float index) { return std::isnan(index) ? 0u : static_cast<unsigned>(index); }

void addToBin(Histogram& h, float index, unsigned binCount) {
    // if (BinIndex > NumberOfHistogramBins - 1 || BinIndex < 0) {} else { ... }
    if (index > static_cast<float>(binCount - 1) || index < 0.0f) return;
    const unsigned b = binOf(index);
    h.bins[b] += 1;
    if (h.bins[b] > h.highest) h.highest = h.bins[b];
}

void finish(Histogram& h, unsigned maxBinLength) {
    h.fitScale = h.highest == 0 ? std::numeric_limits<float>::infinity()
                                : static_cast<float>(maxBinLength) / static_cast<float>(h.highest);
}

}  // namespace

LineSpecs lineType(float LineX0, float LineY0, float LineX1, float LineY1) {
    // RMH_OpenGL_ReadLineType, transcribed; the eight cases are independent ifs as in the original.
    LineSpecs p;
    if ((LineX0 < LineX1) && (LineY0 < LineY1)) {
        p.type = 1;
        if ((LineX1 - LineX0) >= (LineY1 - LineY0)) {
            p.pixelLength = static_cast<std::uint16_t>(LineX1 - LineX0);
            p.slope = (LineY1 - LineY0) / (LineX1 - LineX0);
            p.xOffset = 1;
            p.yOffset = p.slope;
        } else {
            p.pixelLength = static_cast<std::uint16_t>(LineY1 - LineY0);
            p.slope = (LineX0 - LineX1) / (LineY1 - LineY0);
            p.xOffset = -p.slope;
            p.yOffset = 1;
        }
    }
    if ((LineX0 > LineX1) && (LineY0 < LineY1)) {
        p.type = 2;
        if ((LineX0 - LineX1) >= (LineY1 - LineY0)) {
            p.pixelLength = static_cast<std::uint16_t>(LineX0 - LineX1);
            p.slope = (LineY1 - LineY0) / (LineX0 - LineX1);
            p.xOffset = -1;
            p.yOffset = p.slope;
        } else {
            p.pixelLength = static_cast<std::uint16_t>(LineY1 - LineY0);
            p.slope = (LineX1 - LineX0) / (LineY1 - LineY0);
            p.xOffset = p.slope;
            p.yOffset = 1;
        }
    }
    if ((LineX0 > LineX1) && (LineY0 > LineY1)) {
        p.type = 3;
        if ((LineX0 - LineX1) >= (LineY0 - LineY1)) {
            p.pixelLength = static_cast<std::uint16_t>(LineX0 - LineX1);
            p.slope = (LineY0 - LineY1) / (LineX0 - LineX1);
            p.xOffset = -1;
            p.yOffset = -p.slope;
        } else {
            p.pixelLength = static_cast<std::uint16_t>(LineY0 - LineY1);
            p.slope = (LineX1 - LineX0) / (LineY0 - LineY1);
            p.xOffset = p.slope;
            p.yOffset = -1;
        }
    }
    if ((LineX0 < LineX1) && (LineY0 > LineY1)) {
        p.type = 4;
        if ((LineX1 - LineX0) >= (LineY0 - LineY1)) {
            p.pixelLength = static_cast<std::uint16_t>(LineX1 - LineX0);
            p.slope = (LineY0 - LineY1) / (LineX1 - LineX0);
            p.xOffset = 1;
            p.yOffset = -p.slope;
        } else {
            p.pixelLength = static_cast<std::uint16_t>(LineY0 - LineY1);
            p.slope = (LineX0 - LineX1) / (LineY0 - LineY1);
            p.xOffset = -p.slope;
            p.yOffset = -1;
        }
    }
    if ((LineY0 == LineY1) && (LineX0 < LineX1)) {
        p.type = 5;
        p.pixelLength = static_cast<std::uint16_t>(LineX1 - LineX0);
        p.slope = 1;
        p.xOffset = 1;
        p.yOffset = 0;
    }
    if ((LineY0 == LineY1) && (LineX0 > LineX1)) {
        p.type = 6;
        p.pixelLength = static_cast<std::uint16_t>(LineX0 - LineX1);
        p.slope = 1;
        p.xOffset = -1;
        p.yOffset = 0;
    }
    if ((LineX0 == LineX1) && (LineY0 < LineY1)) {
        p.type = 7;
        p.pixelLength = static_cast<std::uint16_t>(LineY1 - LineY0);
        p.slope = 1;
        p.xOffset = 0;
        p.yOffset = 1;
    }
    if ((LineX0 == LineX1) && (LineY0 > LineY1)) {
        p.type = 8;
        p.pixelLength = static_cast<std::uint16_t>(LineY0 - LineY1);
        p.slope = 1;
        p.xOffset = 0;
        p.yOffset = -1;
    }
    return p;
}

LineSpecs linePixelCoordinates(float LineX0, float LineY0, float LineX1, float LineY1) {
    LineSpecs p = lineType(LineX0, LineY0, LineX1, LineY1);
    p.x0 = LineX0;
    p.y0 = LineY0;
    p.x1 = LineX1;
    p.y1 = LineY1;
    // The legacy arrays hold _MovableLinesMaxPixelLength samples; lines inside any supported frame are shorter.
    const unsigned n = p.pixelLength < kLineMaxPixelLength ? p.pixelLength : kLineMaxPixelLength;
    p.xs.resize(n);
    p.ys.resize(n);
    for (unsigned i = 0; i < n; i++) {
        p.xs[i] = static_cast<float>(RMH_Math_Round(LineX0));
        p.ys[i] = static_cast<float>(RMH_Math_Round(LineY0));
        LineX0 = LineX0 + p.xOffset;
        LineY0 = LineY0 + p.yOffset;
    }
    return p;
}

LineStatistics lineStatistics(ThermalCameraDevice::IRCameraDeviceFormat* camera, unsigned short* raw, const LineSpecs& line,
                              double rotationDegrees, double nativeWidth, double nativeHeight, double nativeAspect,
                              float unitScale, float unitOffset) {
    LineStatistics s;
    double lineMax = -10000;
    double lineMin = 10000;
    double lineSum = 0.0;
    const std::size_t n = line.xs.size();
    s.values.resize(n);
    for (std::size_t j = 0; j < n; j++) {
        std::uint16_t x = 0, y = 0;
        if (rotationDegrees == 0) {
            x = toU16(line.xs[j]);
            y = toU16(line.ys[j]);
        }
        if (rotationDegrees == 90) {
            x = toU16(nativeWidth - line.ys[j] * nativeAspect);
            y = toU16(line.xs[j] / nativeAspect);
        }
        if (rotationDegrees == 180) {
            x = toU16(nativeWidth - line.xs[j]);
            y = toU16(nativeHeight - line.ys[j]);
        }
        if (rotationDegrees == 270) {
            x = toU16(line.ys[j] * nativeAspect);
            y = toU16(nativeHeight - line.xs[j] / nativeAspect);
        }
        const double t = ircam::framePixelTemperature(*camera, raw, x, y);
        s.values[j] = (t * unitScale) + unitOffset;
        if (t > lineMax) {
            lineMax = t;
            s.maxX = line.xs[j];
            s.maxY = line.ys[j];
        }
        if (t < lineMin) {
            lineMin = t;
            s.minX = line.xs[j];
            s.minY = line.ys[j];
        }
        lineSum = lineSum + t;
    }
    const double average = lineSum / static_cast<double>(line.pixelLength);
    s.max = (lineMax * unitScale) + unitOffset;
    s.min = (lineMin * unitScale) + unitOffset;
    s.average = (average * unitScale) + unitOffset;
    return s;
}

Histogram histogramRaw(const unsigned short* raw, unsigned count, unsigned short maxBin, unsigned short minBin, unsigned binCount,
                       unsigned maxBinLength) {
    Histogram h;
    h.bins.assign(binCount, 0);
    const float width = (static_cast<float>(maxBin) - static_cast<float>(minBin)) / (static_cast<float>(binCount) - 1.0f);
    for (unsigned i = 0; i < count; i++) {
        const float index = static_cast<float>(raw[i] - minBin) / width;  // int difference, then float division
        addToBin(h, index, binCount);
    }
    finish(h, maxBinLength);
    return h;
}

Histogram histogramTemperature(ThermalCameraDevice::IRCameraDeviceFormat* camera, const unsigned short* raw, unsigned count,
                               float maxBin, float minBin, float unitScale, float unitOffset, unsigned short pool,
                               unsigned binCount, unsigned maxBinLength) {
    Histogram h;
    h.bins.assign(binCount, 0);
    const float width = (maxBin - minBin) / (static_cast<float>(binCount) - 1.0f);
    for (unsigned i = 0; i < count; i++) {
        float t = static_cast<float>(pool == camera->ThermalCameraSupportPool ? ircam::pixelTemperature(*camera, raw[i])
                                                                               : RMH_IRThermalCamera_ReadPixelTemperature(camera, raw[i], pool));
        t = (t * unitScale) + unitOffset;
        addToBin(h, (t - minBin) / width, binCount);
    }
    finish(h, maxBinLength);
    return h;
}

Histogram histogramLine(ThermalCameraDevice::IRCameraDeviceFormat* camera, unsigned short* raw, const LineSpecs& line,
                        float maxBin, float minBin, float unitScale, float unitOffset, unsigned binCount, unsigned maxBinLength) {
    Histogram h;
    h.bins.assign(binCount, 0);
    const float width = (maxBin - minBin) / (static_cast<float>(binCount) - 1.0f);
    for (std::size_t i = 0; i < line.xs.size(); i++) {
        float t = static_cast<float>(ircam::framePixelTemperature(*camera, raw, toU16(line.xs[i]), toU16(line.ys[i])));
        t = (t * unitScale) + unitOffset;
        addToBin(h, (t - minBin) / width, binCount);
    }
    finish(h, maxBinLength);
    return h;
}

}  // namespace ircam

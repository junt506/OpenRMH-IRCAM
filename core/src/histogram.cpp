// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/histogram.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ircam {
namespace {

// (unsigned int)BinIndex. With max == min the bin width is 0 and a value equal to min gives 0/0 = NaN, which passes
// both range tests; converting NaN is undefined behaviour in C++. MSVC x64 converts through a 64-bit integer
// (cvttss2si gives 0x8000000000000000) and keeps the low 32 bits, so the legacy app counts it in bin 0 (D28).
unsigned int legacyBinIndex(float index) {
    if (std::isnan(index)) return 0;
    return static_cast<unsigned int>(static_cast<long long>(index));
}

class Binner {
public:
    Binner(unsigned bins, float maxBin, float minBin) : bins_(std::min(bins, kMaxHistogramBins)) {
        out_.bins.assign(bins_, 0);
        // ((GLfloat)Max - (GLfloat)Min) / ((GLfloat)N - 1.0): computed in double, stored in a GLfloat.
        width_ = static_cast<float>(static_cast<double>(maxBin - minBin) / (static_cast<double>(static_cast<float>(bins_)) - 1.0));
        min_ = minBin;
    }
    float min() const { return min_; }
    // `numerator` is (value - MinBinVal) computed as the legacy routine does for its input type.
    void add(float numerator) {
        const float index = numerator / width_;
        if (index > static_cast<float>(bins_ - 1) || index < 0) return;
        unsigned int& bin = out_.bins[legacyBinIndex(index)];
        bin = bin + 1;
        if (bin > out_.highest) out_.highest = bin;
    }
    Histogram take() { return std::move(out_); }

private:
    unsigned bins_;
    float width_ = 0.0f, min_ = 0.0f;
    Histogram out_;
};

}  // namespace

float Histogram::fitScale(unsigned int maxBinLength) const {
    return static_cast<float>(maxBinLength) / static_cast<float>(highest);
}

Histogram histogramRaw(std::span<const std::uint16_t> raw, unsigned bins, std::uint16_t maxBin, std::uint16_t minBin) {
    Binner b(bins, static_cast<float>(maxBin), static_cast<float>(minBin));
    // (RawThermalData[i] - MinBinVal) is an int; the division by the GLfloat width happens in float.
    for (std::uint16_t v : raw) b.add(static_cast<float>(int(v) - int(minBin)));
    return b.take();
}

Histogram histogramTemperature(ThermalCameraDevice::IRCameraDeviceFormat& camera, std::span<const std::uint16_t> raw,
                               unsigned bins, float maxBin, float minBin, float unitScale, float unitOffset) {
    Binner b(bins, maxBin, minBin);
    for (std::uint16_t v : raw) {
        float t = static_cast<float>(RMH_IRThermalCamera_ReadPixelTemperature(&camera, v, camera.ThermalCameraSupportPool));
        t = (t * unitScale) + unitOffset;
        b.add(t - b.min());
    }
    return b.take();
}

Histogram histogramLine(ThermalCameraDevice::IRCameraDeviceFormat& camera, const std::uint16_t* frame, std::span<const float> xs,
                        std::span<const float> ys, unsigned bins, float maxBin, float minBin, float unitScale, float unitOffset) {
    Binner b(bins, maxBin, minBin);
    const std::size_t n = std::min(xs.size(), ys.size());
    for (std::size_t i = 0; i < n; i++) {
        float t = static_cast<float>(RMH_IRThermalCamera_ReadFramePixelTemperature(
            &camera, const_cast<std::uint16_t*>(frame), static_cast<unsigned short>(xs[i]), static_cast<unsigned short>(ys[i]),
            camera.ThermalCameraSupportPool));
        t = (t * unitScale) + unitOffset;
        b.add(t - b.min());
    }
    return b.take();
}

}  // namespace ircam

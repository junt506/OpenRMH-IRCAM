// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/measurements.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ircam {
namespace {

// Truncate towards zero as the legacy (unsigned short) casts do, then clamp into [0, limit - 1].
std::uint32_t pixelIndex(double v, std::uint32_t limit) {
    if (limit == 0) return 0;
    const double t = std::trunc(v);
    if (!(t > 0.0)) return 0;  // negatives and NaN
    return static_cast<std::uint32_t>(std::min(t, double(limit - 1)));
}

}  // namespace

double spotTemperature(ThermalCameraDevice::IRCameraDeviceFormat* camera, const unsigned short* raw, std::uint32_t width,
                       std::uint32_t height, double x, double y, float unitScale, float unitOffset) {
    const auto px = static_cast<unsigned short>(pixelIndex(x, width));
    const auto py = static_cast<unsigned short>(pixelIndex(y, height));
    const double t = RMH_IRThermalCamera_ReadFramePixelTemperature(camera, const_cast<unsigned short*>(raw), px, py,
                                                                   camera->ThermalCameraSupportPool);
    return (t * unitScale) + unitOffset;
}

RoiStatistics roiStatistics(ThermalCameraDevice::IRCameraDeviceFormat* camera, const unsigned short* raw, std::uint32_t width,
                            std::uint32_t height, double x0, double y0, double w, double h, float unitScale, float unitOffset) {
    RoiStatistics out;
    // RMH_OpenGL_RenderMovableRectangle rounds all four (RMH_Math_Round: half away from zero, as std::round) before
    // ReadAndFormatROITempAndLabels reads them, so the pixels read are the pixels drawn.
    const double rx = std::round(x0), ry = std::round(y0);
    const double left = std::max(0.0, rx), top = std::max(0.0, ry);
    const double right = std::min(double(width), rx + std::round(w));
    const double bottom = std::min(double(height), ry + std::round(h));
    if (!(right > left) || !(bottom > top)) {
        out.max = out.min = out.average = std::numeric_limits<double>::quiet_NaN();
        return out;
    }
    const auto ax = static_cast<unsigned>(left), ay = static_cast<unsigned>(top);
    const auto aw = static_cast<unsigned>(right - left), ah = static_cast<unsigned>(bottom - top);
    const ROIAreaPixelInfoFormat r = RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea(
        camera, const_cast<unsigned short*>(raw), width, ax, ay, aw, ah, false, nullptr, camera->ThermalCameraSupportPool);
    out.max = (r.MaxValue * unitScale) + unitOffset;
    out.min = (r.MinValue * unitScale) + unitOffset;
    out.average = (r.AvgValue * unitScale) + unitOffset;
    out.maxX = r.ROIMaxPixelWidth;
    out.maxY = r.ROIMaxPixelHeight;
    out.minX = r.ROIMinPixelWidth;
    out.minY = r.ROIMinPixelHeight;
    out.pixels = aw * ah;
    return out;
}

}  // namespace ircam

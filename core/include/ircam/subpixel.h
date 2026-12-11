// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Where an extreme (the hottest or coldest pixel) really lies, between pixels: per axis, a parabola through the
// pixel and its two neighbours. Used to place tracker crosshairs smoothly; the temperature reported stays the pixel's.
#pragma once

#include <cstdint>
#include <span>

namespace ircam {

struct SubPixelPoint {
    double x = 0.0, y = 0.0;
};

// d = (a - c) / (2 (a - 2b + c)) per axis, clamped to [-0.5, 0.5]; 0 on an axis where a neighbour is outside the
// image or the three values are collinear. Works for maxima and minima. A pixel outside the image is returned as is.
SubPixelPoint subPixelExtreme(std::span<const std::uint16_t> image, std::uint32_t width, std::uint32_t height,
                              std::uint32_t x, std::uint32_t y);

}  // namespace ircam

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/subpixel.h"

#include <algorithm>

namespace ircam {
namespace {

double vertexOffset(double a, double b, double c) {
    const double denominator = 2.0 * (a - 2.0 * b + c);
    if (denominator == 0.0) return 0.0;
    return std::clamp((a - c) / denominator, -0.5, 0.5);
}

}  // namespace

SubPixelPoint subPixelExtreme(std::span<const std::uint16_t> image, std::uint32_t width, std::uint32_t height,
                              std::uint32_t x, std::uint32_t y) {
    SubPixelPoint p{double(x), double(y)};
    if (x >= width || y >= height || image.size() < std::size_t(width) * height) return p;
    auto at = [&](std::uint32_t px, std::uint32_t py) { return double(image[std::size_t(py) * width + px]); };
    const double b = at(x, y);
    if (x > 0 && x + 1 < width) p.x += vertexOffset(at(x - 1, y), b, at(x + 1, y));
    if (y > 0 && y + 1 < height) p.y += vertexOffset(at(x, y - 1), b, at(x, y + 1));
    return p;
}

}  // namespace ircam

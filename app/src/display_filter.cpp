// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "display_filter.h"

#include <algorithm>
#include <cmath>

namespace ircam::app {

const std::vector<std::uint16_t>& TemporalDenoise::apply(std::span<const std::uint16_t> field, std::uint32_t width, std::uint32_t height) {
    const std::size_t n = std::min(std::size_t(width) * height, field.size());
    if (acc_.size() != n || width != width_ || height != height_) {
        width_ = width;
        height_ = height;
        acc_.assign(field.begin(), field.begin() + std::ptrdiff_t(n));
    } else {
        for (std::size_t i = 0; i < n; i++) {
            const float v = field[i], d = v - acc_[i];
            acc_[i] = std::fabs(d) > kMotionThreshold ? v : acc_[i] + kAlpha * d;
        }
    }
    out_.resize(n);
    for (std::size_t i = 0; i < n; i++) out_[i] = static_cast<std::uint16_t>(std::lround(acc_[i]));
    return out_;
}

}  // namespace ircam::app

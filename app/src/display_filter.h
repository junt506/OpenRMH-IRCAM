// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Display-only temporal noise reduction for the live image (design §9; handover §7/§8 "temporal denoise"). Each
// pixel of the AGC field is averaged over recent frames (exponential, weight kAlpha on the new frame), except where
// it changes by more than kMotionThreshold (a real change: a hand, a moving camera), which is shown at once with no
// ghost. Only what is drawn passes through it; temperatures, labels, logs and exports never do.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace ircam::app {

class TemporalDenoise {
public:
    static constexpr float kAlpha = 0.35f;                 // ~3-frame average for still scenes
    static constexpr float kMotionThreshold = 800.0f;      // of the 0..16383 AGC range (~5 %)

    // The filtered field for this frame (same size). A new size or the first frame is shown as is.
    const std::vector<std::uint16_t>& apply(std::span<const std::uint16_t> field, std::uint32_t width, std::uint32_t height);
    void reset() { acc_.clear(); }

private:
    std::vector<float> acc_;
    std::vector<std::uint16_t> out_;
    std::uint32_t width_ = 0, height_ = 0;
};

}  // namespace ircam::app

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Clear view (design 2026-12-12 Part C): a frame's values cleaned of sensor noise without losing edges or smearing
// motion. The live pipeline runs it on a copy of the raw frame before the AGC (so the per-frame AGC re-stretch is not
// mistaken for motion, and the noise level is in stable raw units), for display only:
//   1. the noise level: the larger of the frame's fine-grain noise (Immerkaer's Laplacian method) and its
//      frame-to-frame noise (the robust median of the differences to the running average, which also sees the slow,
//      blotchy part of the P2's noise);
//   2. a motion-adaptive temporal average: still pixels average over about ten frames, a change of more than three
//      noise levels replaces the pixel at once (no trails);
//   3. a 5 x 5 edge-preserving (bilateral) filter, its range tied to the noise level;
//   4. fine detail above the noise floor lifted (cored), so small temperature differences read as crisp edges.
// Display only: it never touches temperatures. The mean level of a uniform area is kept; no tone mapping.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace ircam {

class ClearView {
public:
    // Cleans `field` (width x height, values 0..maxValue) in place. The first frame, or a frame of another size,
    // starts the history over. Fields smaller than 3 x 3 are left as they are.
    void apply(std::span<std::uint16_t> field, std::uint32_t width, std::uint32_t height, std::uint16_t maxValue = 16383);
    void reset();
    double noiseSigma() const { return sigma_; }  // the smoothed noise level, in field units (0 before any frame)

private:
    std::uint32_t w_ = 0, h_ = 0;
    bool have_ = false;
    double sigma_ = 0.0;
    std::vector<float> acc_, filtered_, base_, rows_;
    std::vector<float> rangeLut_, sample_;
};

}  // namespace ircam

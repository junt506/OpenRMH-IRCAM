// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Clear view (design 2026-12-12 Part C): the live view's display field (the 14-bit AGC field, 0..16383) cleaned of
// sensor noise without losing edges or smearing motion, before the original sharpening:
//   1. the noise level, estimated per frame (Immerkaer's Laplacian method) and smoothed over frames;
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
    // Cleans `field` (width x height, values 0..16383) in place. The first frame, or a frame of another size, starts
    // the history over. Fields smaller than 3 x 3 are left as they are.
    void apply(std::span<std::uint16_t> field, std::uint32_t width, std::uint32_t height);
    void reset();
    double noiseSigma() const { return sigma_; }  // the smoothed noise level, in field units (0 before any frame)

private:
    std::uint32_t w_ = 0, h_ = 0;
    bool have_ = false;
    double sigma_ = 0.0;
    std::vector<float> acc_, filtered_, base_, rows_;
    std::vector<float> rangeLut_;
};

}  // namespace ircam

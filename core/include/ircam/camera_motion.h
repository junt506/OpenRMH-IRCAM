// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// How the whole picture moved since the last frame, because the camera did (a handheld P2 moves it 20-40 pixels a frame).
// Smart tracking moves its targets and its still background along, as multi-object trackers do (camera motion
// compensation). Block matching: the shift with the least mean capped difference between the frames, on quarter-size
// pictures first, then half-size ones, then between the pixels. Capped, so a person walking by counts for little.
// Reads temperatures only.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace ircam {

struct FrameMotion {
    double dx = 0, dy = 0;  // what was at (x, y) is now at (x + dx, y + dy), image pixels; 0, 0 when none was found
    // Seen all over the picture (parts of it in at least three quarters of the frame moved, few stood still): the camera
    // moved, not only a large thing in front of a plain wall.
    bool camera = false;
};

class CameraMotion {
public:
    static constexpr int kMaxShift = 48;  // pixels a frame, each way: a faster swing is not followed
    // The motion from the last frame given to this one; none for the first, or after another size or reset().
    FrameMotion update(std::span<const float> celsius, std::uint32_t width, std::uint32_t height);
    void reset();

private:
    struct Level {
        int w = 0, h = 0;
        std::vector<float> t;
    };
    static void shrink(std::span<const float> t, int width, int height, int by, Level& out);
    std::uint32_t w_ = 0, h_ = 0;
    Level quarter_, half_, lastQuarter_, lastHalf_;
    std::vector<float> steps_;
};

}  // namespace ircam

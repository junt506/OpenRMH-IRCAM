// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Smart tracking (design 2026-12-12 Part B): things warmer than their surroundings, found in a frame's temperature
// field (WarmDetector) and followed over time (WarmTracker). No AI: presets tune what counts as a target (warmth over
// the surroundings, size, plausible surface temperature, movement), not what it is. Reads temperatures only.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ircam {

struct WarmPreset {
    const char* name;
    double warmth;             // at least this much warmer than the surroundings, deg C
    int minArea, maxArea;      // pixels at 256 x 192 (scaled by the frame's pixel count)
    double minTemp, maxTemp;   // plausible surface temperature, deg C
    bool aboveAmbient;         // minTemp is "ambient + 3" instead (Electronics)
    bool movement;             // Movement on by default
};

// Human, Animal, Electronics, Drone, Vehicle, Custom (index 5; its values come from the user).
const std::array<WarmPreset, 6>& warmPresets();
constexpr int kCustomPreset = 5;

struct WarmObject {
    double cx = 0, cy = 0;            // centroid, image pixels
    int x = 0, y = 0, w = 0, h = 0;   // bounding box
    int area = 0;
    double peak = 0;                  // hottest temperature, deg C
    double warmth = 0;                // the most it stands out from its surroundings, deg C
    bool moving = false;              // against the still background (computed when movement is asked for)
};

class WarmDetector {
public:
    // The warm objects of one frame. warmthOverride > 0 replaces the preset's warmth (the sensitivity slider).
    std::vector<WarmObject> detect(std::span<const float> celsius, std::uint32_t width, std::uint32_t height, const WarmPreset& preset,
                                   double warmthOverride, bool movement);
    bool movementPaused() const { return paused_; }  // the camera itself is moving: Movement waits
    void reset();

private:
    std::uint32_t w_ = 0, h_ = 0;
    bool paused_ = false;
    std::vector<double> integral_;
    std::vector<float> background_, slow_, previous_, sample_;
    std::vector<int> queue_, start_, members_;
    std::vector<std::uint8_t> grown_;
    std::vector<int> labels_, parent_;
    std::vector<std::uint8_t> moving_;
};

}  // namespace ircam

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/camera_motion.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace ircam {
namespace {

constexpr float kNoise = 0.1f;        // deg C: differences up to this (the P2's noise, averaged here) count for nothing
constexpr float kMinCap = 0.5f;       // deg C: differences count up to the cap, at least this ...
constexpr float kCapSteps = 6.0f;     // ... or this many typical steps between neighbouring pixels
constexpr double kSomething = 5e-4;   // deg C on average: less than this left by standing still, and nothing moved
constexpr double kMustImprove = 0.75; // a shift must leave less than this share of the difference standing still leaves
constexpr double kPartMoved = 0.85;   // the same for one part of the picture, to say it moved (or, reversed, stood still)
constexpr int kParts = 4;             // the picture in 4 x 4 parts
constexpr double kPartFloor = 2e-3;   // deg C: a part where no shift leaves more than this says nothing (a plain wall)

struct Overlap {
    int x0, y0, x1, y1;  // in the earlier picture
};

Overlap overlap(int w, int h, int dx, int dy) {
    return {std::max(0, -dx), std::max(0, -dy), std::min(w, w - dx), std::min(h, h - dy)};
}

// The sum of the capped differences between a at (x, y) and b at (x + dx, y + dy) over [x0, x1) x [y0, y1).
double difference(const std::vector<float>& a, const std::vector<float>& b, int w, int dx, int dy, int x0, int y0, int x1, int y1, float cap) {
    double sum = 0.0;
    for (int y = y0; y < y1; y++) {
        const float* p = a.data() + std::ptrdiff_t(y) * w;
        const float* q = b.data() + std::ptrdiff_t(y + dy) * w + dx;
        float row = 0.0f;
        for (int x = x0; x < x1; x++) row += std::clamp(std::fabs(p[x] - q[x]) - kNoise, 0.0f, cap);
        sum += row;
    }
    return sum;
}

double meanDifference(const std::vector<float>& a, const std::vector<float>& b, int w, int h, int dx, int dy, float cap) {
    const Overlap o = overlap(w, h, dx, dy);
    if (o.x1 <= o.x0 || o.y1 <= o.y0) return cap;
    return difference(a, b, w, dx, dy, o.x0, o.y0, o.x1, o.y1, cap) / (double(o.x1 - o.x0) * (o.y1 - o.y0));
}

// Where between the pixels the least lies: the bottom of the parabola through three neighbouring costs (-0.5 .. 0.5).
double between(double left, double middle, double right) {
    const double bend = left - 2.0 * middle + right;
    return bend > 1e-12 ? std::clamp(0.5 * (left - right) / bend, -0.5, 0.5) : 0.0;
}

}  // namespace

void CameraMotion::shrink(std::span<const float> t, int width, int height, int by, Level& out) {
    out.w = width / by;
    out.h = height / by;
    out.t.resize(std::size_t(out.w) * std::size_t(out.h));
    for (int y = 0; y < out.h; y++)
        for (int x = 0; x < out.w; x++) {
            float sum = 0.0f;
            for (int j = 0; j < by; j++)
                for (int i = 0; i < by; i++) sum += t[std::size_t(y * by + j) * std::size_t(width) + std::size_t(x * by + i)];
            out.t[std::size_t(y) * std::size_t(out.w) + std::size_t(x)] = sum / float(by * by);
        }
}

void CameraMotion::reset() { w_ = h_ = 0; }

FrameMotion CameraMotion::update(std::span<const float> t, std::uint32_t width, std::uint32_t height) {
    FrameMotion out;
    if (width < 64 || height < 64 || t.size() < std::size_t(width) * height) {
        reset();
        return out;
    }
    const bool follows = width == w_ && height == h_;
    w_ = width;
    h_ = height;
    std::swap(quarter_, lastQuarter_);
    std::swap(half_, lastHalf_);
    shrink(t, int(width), int(height), 2, half_);
    shrink(half_.t, half_.w, half_.h, 2, quarter_);
    if (!follows) return out;

    // The cap: a few of the picture's own typical steps, so strong edges of one thing do not outweigh everything else.
    steps_.clear();
    for (std::size_t i = 1; i < quarter_.t.size(); i++) {
        const float step = std::fabs(quarter_.t[i] - quarter_.t[i - 1]);
        if (!std::isfinite(step)) return out;  // a damaged frame
        steps_.push_back(step);
    }
    std::nth_element(steps_.begin(), steps_.begin() + std::ptrdiff_t(steps_.size() / 2), steps_.end());
    const float cap = std::max(kMinCap, kCapSteps * steps_[steps_.size() / 2]);

    int qx = 0, qy = 0;
    double least = meanDifference(lastQuarter_.t, quarter_.t, quarter_.w, quarter_.h, 0, 0, cap);
    constexpr int kReach = kMaxShift / 4;
    for (int dy = -kReach; dy <= kReach; dy++)
        for (int dx = -kReach; dx <= kReach; dx++) {
            const double d = meanDifference(lastQuarter_.t, quarter_.t, quarter_.w, quarter_.h, dx, dy, cap);
            if (d < least) {
                least = d;
                qx = dx;
                qy = dy;
            }
        }

    const auto half = [&](int dx, int dy) { return meanDifference(lastHalf_.t, half_.t, half_.w, half_.h, dx, dy, cap); };
    const double still = half(0, 0);
    int hx = 2 * qx, hy = 2 * qy;
    double best = half(hx, hy);
    for (int dy = 2 * qy - 2; dy <= 2 * qy + 2; dy++)
        for (int dx = 2 * qx - 2; dx <= 2 * qx + 2; dx++) {
            const double d = half(dx, dy);
            if (d < best) {
                best = d;
                hx = dx;
                hy = dy;
            }
        }
    if ((hx == 0 && hy == 0) || still < kSomething || !(best < kMustImprove * still)) return out;

    // Which parts of the picture moved with it, and which stood still.
    const Overlap o = overlap(half_.w, half_.h, hx, hy);
    int moved = 0, stood = 0;
    std::array<bool, 4> quarters{};
    for (int j = 0; j < kParts; j++)
        for (int i = 0; i < kParts; i++) {
            const int x0 = std::max(o.x0, i * half_.w / kParts), x1 = std::min(o.x1, (i + 1) * half_.w / kParts);
            const int y0 = std::max(o.y0, j * half_.h / kParts), y1 = std::min(o.y1, (j + 1) * half_.h / kParts);
            if (x1 - x0 < 4 || y1 - y0 < 4) continue;
            const double n = double(x1 - x0) * (y1 - y0);
            const double here = difference(lastHalf_.t, half_.t, half_.w, 0, 0, x0, y0, x1, y1, cap) / n;
            const double there = difference(lastHalf_.t, half_.t, half_.w, hx, hy, x0, y0, x1, y1, cap) / n;
            if (std::max(here, there) < kPartFloor) continue;
            if (there < kPartMoved * here) {
                moved++;
                quarters[std::size_t((j * 2 / kParts) * 2 + i * 2 / kParts)] = true;
            } else if (here < kPartMoved * there) {
                stood++;
            }
        }
    if (stood >= moved) return out;  // one large thing moved, the rest did not
    out.dx = 2.0 * (hx + between(half(hx - 1, hy), best, half(hx + 1, hy)));
    out.dy = 2.0 * (hy + between(half(hx, hy - 1), best, half(hx, hy + 1)));
    out.camera = std::count(quarters.begin(), quarters.end(), true) >= 3 && moved >= 2 * stood;
    return out;
}

}  // namespace ircam

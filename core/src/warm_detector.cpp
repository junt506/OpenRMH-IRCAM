// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include <algorithm>
#include <cmath>
#include <limits>

#include "ircam/warm_tracking.h"

namespace ircam {
namespace {

constexpr double kSlowBackground = 0.2;   // the still background's update weight per frame
constexpr double kMovingFloor = 1.0;      // deg C: a pixel moves if it differs from the still background by this much
constexpr double kPausedFraction = 0.30;  // more of the frame moving than this: the camera moves
constexpr double kObjectMoving = 0.10;    // an object moves if this share of its pixels moves

int find(std::vector<int>& parent, int a) {
    while (parent[std::size_t(a)] != a) {
        parent[std::size_t(a)] = parent[std::size_t(parent[std::size_t(a)])];
        a = parent[std::size_t(a)];
    }
    return a;
}

}  // namespace

const std::array<WarmPreset, 6>& warmPresets() {
    static const std::array<WarmPreset, 6> presets{{
        {"Human", 2.0, 40, 6000, 26.0, 38.0, false, false},
        {"Animal", 1.5, 12, 8000, 20.0, 40.0, false, false},
        {"Electronics", 3.0, 2, 2000, -1000.0, 1000.0, true, false},
        {"Drone", 1.0, 2, 400, -1000.0, 1000.0, false, true},
        {"Vehicle", 3.0, 200, 20000, 30.0, 120.0, false, false},
        {"Custom", 1.5, 4, 8000, -1000.0, 1000.0, false, false},
    }};
    return presets;
}

void WarmDetector::reset() {
    w_ = h_ = 0;
    paused_ = false;
    slow_.clear();
    previous_.clear();
}

std::vector<WarmObject> WarmDetector::detect(std::span<const float> t, std::uint32_t width, std::uint32_t height, const WarmPreset& p,
                                             double warmthOverride, bool movement) {
    std::vector<WarmObject> out;
    const std::size_t n = std::size_t(width) * height;
    if (width < 4 || height < 4 || t.size() < n) return out;
    if (width != w_ || height != h_) {
        w_ = width;
        h_ = height;
        slow_.clear();
        previous_.clear();
        paused_ = false;
    }
    const int W = int(width), H = int(height);
    const double warmth = warmthOverride > 0.0 ? warmthOverride : p.warmth;
    const double scale = double(n) / (256.0 * 192.0);

    // Ambient: the frame's median (every 4th pixel).
    sample_.clear();
    for (std::size_t i = 0; i < n; i += 4) sample_.push_back(t[i]);
    std::nth_element(sample_.begin(), sample_.begin() + std::ptrdiff_t(sample_.size() / 2), sample_.end());
    const double ambient = sample_[sample_.size() / 2];

    // Surroundings: a box mean of the temperatures, clipped so warm targets do not raise their own surroundings.
    const double clip = ambient + 2.0 * warmth;
    const int r = std::max(8, std::min(W, H) / 8);
    integral_.assign(std::size_t(W + 1) * (H + 1), 0.0);
    for (int y = 0; y < H; y++) {
        double row = 0.0;
        for (int x = 0; x < W; x++) {
            row += std::min(double(t[std::size_t(y) * width + x]), clip);
            integral_[std::size_t(y + 1) * (W + 1) + x + 1] = integral_[std::size_t(y) * (W + 1) + x + 1] + row;
        }
    }
    background_.resize(n);
    for (int y = 0; y < H; y++) {
        const int y0 = std::max(0, y - r), y1 = std::min(H, y + r + 1);
        for (int x = 0; x < W; x++) {
            const int x0 = std::max(0, x - r), x1 = std::min(W, x + r + 1);
            const double sum = integral_[std::size_t(y1) * (W + 1) + x1] - integral_[std::size_t(y0) * (W + 1) + x1] -
                               integral_[std::size_t(y1) * (W + 1) + x0] + integral_[std::size_t(y0) * (W + 1) + x0];
            background_[std::size_t(y) * width + x] = float(sum / double((x1 - x0) * (y1 - y0)));
        }
    }

    // Movement against a slowly updated still background; the camera itself moving shows as much of the frame
    // changing from one frame to the next.
    moving_.assign(n, 0);
    if (slow_.size() != n) slow_.assign(t.begin(), t.begin() + std::ptrdiff_t(n));
    if (previous_.size() != n) previous_.assign(t.begin(), t.begin() + std::ptrdiff_t(n));
    std::size_t changed = 0;
    const double movingLimit = std::max(warmth, kMovingFloor);
    for (std::size_t i = 0; i < n; i++) {
        if (std::fabs(double(t[i]) - slow_[i]) >= movingLimit) moving_[i] = 1;
        if (std::fabs(double(t[i]) - previous_[i]) >= kMovingFloor) changed++;
        slow_[i] += float(kSlowBackground * (double(t[i]) - slow_[i]));
        previous_[i] = t[i];
    }
    paused_ = double(changed) > kPausedFraction * double(n);

    // Warm pixels, then 4-connected regions (union-find).
    labels_.assign(n, -1);
    parent_.clear();
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const std::size_t i = std::size_t(y) * width + x;
            const double v = t[i];
            if (v - background_[i] < warmth) continue;
            const int left = x > 0 ? labels_[i - 1] : -1, up = y > 0 ? labels_[i - width] : -1;
            if (left < 0 && up < 0) {
                labels_[i] = int(parent_.size());
                parent_.push_back(int(parent_.size()));
            } else if (left >= 0 && up >= 0) {
                const int a = find(parent_, left), b = find(parent_, up);
                labels_[i] = std::min(a, b);
                parent_[std::size_t(std::max(a, b))] = std::min(a, b);
            } else {
                labels_[i] = left >= 0 ? left : up;
            }
        }
    struct Acc {
        double sx = 0, sy = 0, peak = -std::numeric_limits<double>::infinity(), warmth = 0;
        int area = 0, moving = 0, x0 = std::numeric_limits<int>::max(), y0 = std::numeric_limits<int>::max(), x1 = -1, y1 = -1;
    };
    std::vector<Acc> acc(parent_.size());
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const std::size_t i = std::size_t(y) * width + x;
            if (labels_[i] < 0) continue;
            Acc& a = acc[std::size_t(find(parent_, labels_[i]))];
            a.sx += x;
            a.sy += y;
            a.area++;
            a.moving += moving_[i];
            a.peak = std::max(a.peak, double(t[i]));
            a.warmth = std::max(a.warmth, double(t[i]) - background_[i]);
            a.x0 = std::min(a.x0, x);
            a.y0 = std::min(a.y0, y);
            a.x1 = std::max(a.x1, x);
            a.y1 = std::max(a.y1, y);
        }
    const double minArea = std::max(1.0, p.minArea * scale), maxArea = p.maxArea * scale;
    // Each region grows into its connected pixels down to a little below its coolest starting pixel: a target's
    // whole outline (a blurred edge started it, its core belongs to it), and the whole of a large warm area whose rim
    // alone stood out (then dropped as too big). Its size, peak and warmth are those of the grown region, and the
    // preset's temperature range applies to its peak (a 50 degC kettle is no person, whatever its edge reads).
    grown_.assign(n, 0);
    std::vector<double> coolest(acc.size(), std::numeric_limits<double>::infinity());
    start_.assign(acc.size() + 1, 0);
    for (std::size_t i = 0; i < n; i++)
        if (labels_[i] >= 0) {
            const std::size_t root = std::size_t(find(parent_, labels_[i]));
            labels_[i] = int(root);
            coolest[root] = std::min(coolest[root], double(t[i]));
            start_[root + 1]++;
        }
    for (std::size_t k = 1; k < start_.size(); k++) start_[k] += start_[k - 1];
    members_.assign(std::size_t(start_.back()), 0);
    {
        std::vector<int> fill(start_.begin(), start_.end() - 1);
        for (std::size_t i = 0; i < n; i++)
            if (labels_[i] >= 0) members_[std::size_t(fill[std::size_t(labels_[i])]++)] = int(i);
    }
    const double peakMin = p.aboveAmbient ? ambient + 3.0 : p.minTemp;
    for (std::size_t root = 0; root < acc.size(); root++) {
        if (start_[root + 1] == start_[root]) continue;
        const double floor = coolest[root] - 0.5 * warmth;
        queue_.clear();
        for (int k = start_[root]; k < start_[root + 1]; k++) {
            const int i = members_[std::size_t(k)];
            if (grown_[std::size_t(i)]) continue;  // already part of a neighbour's region
            grown_[std::size_t(i)] = 1;
            queue_.push_back(i);
        }
        if (queue_.empty()) continue;
        Acc g;
        for (std::size_t q = 0; q < queue_.size() && double(queue_.size()) <= maxArea + 1.0; q++) {
            const int i = queue_[q], x = i % W, y = i / W;
            g.sx += x;
            g.sy += y;
            g.area++;
            g.moving += moving_[std::size_t(i)];
            g.peak = std::max(g.peak, double(t[std::size_t(i)]));
            g.warmth = std::max(g.warmth, double(t[std::size_t(i)]) - background_[std::size_t(i)]);
            g.x0 = std::min(g.x0, x);
            g.y0 = std::min(g.y0, y);
            g.x1 = std::max(g.x1, x);
            g.y1 = std::max(g.y1, y);
            const int next[4] = {x > 0 ? i - 1 : -1, x + 1 < W ? i + 1 : -1, y > 0 ? i - W : -1, y + 1 < H ? i + W : -1};
            for (int j : next) {
                if (j < 0 || grown_[std::size_t(j)] || double(t[std::size_t(j)]) < floor) continue;
                grown_[std::size_t(j)] = 1;
                queue_.push_back(j);
            }
        }
        if (double(queue_.size()) > maxArea || g.area < minArea) continue;
        if (g.peak < peakMin || g.peak > p.maxTemp) continue;
        WarmObject o;
        o.cx = g.sx / g.area;
        o.cy = g.sy / g.area;
        o.x = g.x0;
        o.y = g.y0;
        o.w = g.x1 - g.x0 + 1;
        o.h = g.y1 - g.y0 + 1;
        o.area = g.area;
        o.peak = g.peak;
        o.warmth = g.warmth;
        o.moving = movement && double(g.moving) >= kObjectMoving * g.area;
        out.push_back(o);
    }
    return out;
}

}  // namespace ircam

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
constexpr double kSwing = 10.0;           // pixels a frame: a camera swinging faster smears the picture; Movement waits ...
constexpr int kSettle = 3;                // ... and for this many frames after it
constexpr double kObjectMoving = 0.10;    // an object moves if this share of its pixels moves
constexpr double kRoomShare = 0.30;       // the room: this share of the frame is at or below it (a person may fill 70 %)
constexpr double kStretch = 1.5;          // a whole object (hotter parts at its edge) may exceed the largest size this much
constexpr double kHardShare = 0.90;       // ... but never fill more of the frame than this
constexpr double kTypical = 0.90;         // the share of an object's pixels at or under its "typical" temperature
constexpr double kHaloShare = 0.35;       // a halo: under this share of a neighbour's warmth ...
constexpr double kHaloReach = 0.5;        // ... within this share of the neighbour's box diagonal of it ...
constexpr double kHaloGap = 16.0;         // ... and at most this many pixels from it (at 256 x 192)

// A new visit mark: one more, or, at the int limit, 1 again with the array cleared (it only ever counts up).
int nextMark(int& mark, std::vector<int>& marks) {
    if (mark >= std::numeric_limits<int>::max() - 1) {
        std::fill(marks.begin(), marks.end(), 0);
        mark = 0;
    }
    return ++mark;
}

int findRoot(std::vector<int>& parent, int a) {
    while (parent[std::size_t(a)] != a) {
        parent[std::size_t(a)] = parent[std::size_t(parent[std::size_t(a)])];
        a = parent[std::size_t(a)];
    }
    return a;
}

}  // namespace

const std::array<WarmPreset, 7>& warmPresets() {
    // Sizes are pixels at 256 x 192 (49152). A person close to the camera can fill more than half the frame. The temperature
    // range applies to the hottest point (minTemp: a person shows some skin) and to the typical temperature
    // (maxTemp: a person holding a hot mug is still a person; a 50 degC kettle is not).
    static const std::array<WarmPreset, 7> presets{{
        {"Any", 1.5, 2, 29491, -1000.0, 1000.0, false},
        {"Human", 2.0, 40, 29491, 26.0, 38.0, false},
        {"Animal", 1.5, 12, 24576, 20.0, 40.0, false},
        {"Electronics", 3.0, 2, 4000, -1000.0, 1000.0, true, false},
        {"Drone", 1.0, 2, 400, -1000.0, 1000.0, false},
        {"Vehicle", 3.0, 200, 29491, 30.0, 120.0, false},
        {"Custom", 1.5, 4, 24576, -1000.0, 1000.0, false},
    }};
    return presets;
}

void WarmDetector::reset() {
    w_ = h_ = 0;
    paused_ = false;
    unsettled_ = 0;
    slow_.clear();
    previous_.clear();
}

void WarmDetector::moveBackground(std::span<const float> t, const FrameMotion& motion) {
    // What was at (x, y) is at (x + dx, y + dy) now, between the pixels; what came into view starts as it is.
    const int W = int(w_), H = int(h_);
    shifted_.resize(slow_.size());
    for (std::vector<float>* field : {&slow_, &previous_}) {
        for (int y = 0; y < H; y++) {
            const double fy = y - motion.dy;
            const int y0 = int(std::floor(fy));
            const float ay = float(fy - y0);
            for (int x = 0; x < W; x++) {
                const double fx = x - motion.dx;
                const int x0 = int(std::floor(fx));
                const float ax = float(fx - x0);
                const std::size_t i = std::size_t(y) * std::size_t(W) + std::size_t(x);
                if (x0 < 0 || y0 < 0 || x0 + 1 >= W || y0 + 1 >= H) {
                    shifted_[i] = t[i];
                    continue;
                }
                const float* p = field->data() + std::ptrdiff_t(y0) * W + x0;
                shifted_[i] = (1 - ay) * ((1 - ax) * p[0] + ax * p[1]) + ay * ((1 - ax) * p[W] + ax * p[W + 1]);
            }
        }
        field->swap(shifted_);
    }
}

void WarmDetector::core(std::span<const float> t, double level, WarmObject& o) {
    // The connected parts (8-neighbours) of the object at or above `level`; the kMaxCores holding the most heat above
    // it, the hottest first.
    const int W = int(w_), H = int(h_);
    nextMark(insideMark_, inside_);
    nextMark(seenMark_, seen_);
    for (int i : objectPx_)
        if (double(t[std::size_t(i)]) >= level) inside_[std::size_t(i)] = insideMark_;
    o.coreCount = 0;
    for (int start : objectPx_) {
        if (inside_[std::size_t(start)] != insideMark_ || seen_[std::size_t(start)] == seenMark_) continue;
        seen_[std::size_t(start)] = seenMark_;
        queue_.clear();
        queue_.push_back(start);
        double heat = 0.0, sx = 0.0, sy = 0.0;
        int x0 = W, y0 = H, x1 = -1, y1 = -1;
        for (std::size_t q = 0; q < queue_.size(); q++) {
            const int i = queue_[q], x = i % W, y = i / W;
            heat += double(t[std::size_t(i)]) - level;
            sx += x;
            sy += y;
            x0 = std::min(x0, x);
            y0 = std::min(y0, y);
            x1 = std::max(x1, x);
            y1 = std::max(y1, y);
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    const int nx = x + dx, ny = y + dy;
                    if ((dx == 0 && dy == 0) || nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
                    const std::size_t j = std::size_t(ny) * std::size_t(W) + std::size_t(nx);
                    if (inside_[j] != insideMark_ || seen_[j] == seenMark_) continue;
                    seen_[j] = seenMark_;
                    queue_.push_back(int(j));
                }
        }
        const WarmCore c{sx / double(queue_.size()), sy / double(queue_.size()), x0, y0, x1 - x0 + 1, y1 - y0 + 1, heat};
        // Kept in order, hottest first; the coolest falls off when full.
        int at = o.coreCount;
        while (at > 0 && o.cores[std::size_t(at - 1)].heat < heat) at--;
        if (at >= WarmObject::kMaxCores) continue;
        for (int k = std::min(o.coreCount, WarmObject::kMaxCores - 1); k > at; k--) o.cores[std::size_t(k)] = o.cores[std::size_t(k - 1)];
        o.cores[std::size_t(at)] = c;
        o.coreCount = std::min(o.coreCount + 1, WarmObject::kMaxCores);
    }
    if (o.coreCount > 0) {
        const WarmCore& c = o.cores[0];
        o.ax = c.ax;
        o.ay = c.ay;
        o.kx = c.kx;
        o.ky = c.ky;
        o.kw = c.kw;
        o.kh = c.kh;
    }
}

std::vector<WarmObject> WarmDetector::detect(std::span<const float> t, std::uint32_t width, std::uint32_t height, const WarmPreset& p,
                                             double warmthOverride, bool movement, const FrameMotion& motion) {
    std::vector<WarmObject> out;
    const std::size_t n = std::size_t(width) * height;
    if (width < 4 || height < 4 || t.size() < n) return out;
    if (width != w_ || height != h_) {
        w_ = width;
        h_ = height;
        slow_.clear();
        previous_.clear();
        paused_ = false;
        seen_.assign(n, 0);
        inside_.assign(n, 0);
        seenMark_ = insideMark_ = 0;
    }
    const int W = int(width);
    const double warmth = warmthOverride > 0.0 ? warmthOverride : p.warmth;
    const double scale = double(n) / (256.0 * 192.0);

    // The room: the temperature kRoomShare of the frame is at or below (every 4th pixel), so a person filling more
    // than half of it close up is still warmer than the room.
    sample_.clear();
    for (std::size_t i = 0; i < n; i += 4) sample_.push_back(t[i]);
    const std::size_t at = std::size_t(kRoomShare * double(sample_.size()));
    std::nth_element(sample_.begin(), sample_.begin() + std::ptrdiff_t(at), sample_.end());
    const double room = sample_[at];

    // Movement against a slowly updated still background; the camera itself moving shows as much of the frame
    // changing from one frame to the next.
    moving_.assign(n, 0);
    if (slow_.size() != n) slow_.assign(t.begin(), t.begin() + std::ptrdiff_t(n));
    if (previous_.size() != n) previous_.assign(t.begin(), t.begin() + std::ptrdiff_t(n));
    unsettled_ = motion.camera && std::hypot(motion.dx, motion.dy) > kSwing ? kSettle + 1 : std::max(0, unsettled_ - 1);
    if (motion.camera) moveBackground(t, motion);
    // While the camera moves, a pixel must differ from the background around it too: an edge a fraction of a pixel off
    // its place has not moved.
    const int H = int(height);
    const auto stands = [&](std::size_t i, double limit) {
        const int x = int(i) % W, y = int(i) / W;
        for (int ny = std::max(0, y - 1); ny <= std::min(H - 1, y + 1); ny++)
            for (int nx = std::max(0, x - 1); nx <= std::min(W - 1, x + 1); nx++)
                if (std::fabs(double(t[i]) - slow_[std::size_t(ny) * std::size_t(W) + std::size_t(nx)]) < limit) return true;
        return false;
    };
    std::size_t changed = 0;
    const double movingLimit = std::max(warmth, kMovingFloor);
    for (std::size_t i = 0; i < n; i++) {
        if (std::fabs(double(t[i]) - slow_[i]) >= movingLimit && !(motion.camera && stands(i, movingLimit))) moving_[i] = 1;
        if (std::fabs(double(t[i]) - previous_[i]) >= kMovingFloor) changed++;
    }
    for (std::size_t i = 0; i < n; i++) {
        slow_[i] += float(kSlowBackground * (double(t[i]) - slow_[i]));
        previous_[i] = t[i];
    }
    paused_ = double(changed) > kPausedFraction * double(n) || unsettled_ > 0;

    // Everything with a sharp outline of its own (WarmRegions), a warmth above what is around it.
    const double maxArea = p.maxArea * scale, minArea = std::max(1.0, p.minArea * scale);
    const double wholeMax = std::min(kHardShare * double(n), kStretch * maxArea);  // a whole object kept past maxArea
    std::vector<std::vector<int>> found;
    for (WarmRegion& region : regions_.find(t, W, H, warmth, minArea, maxArea, wholeMax)) found.push_back(std::move(region.pixels));

    // Regions whose boxes overlap or nearly touch are one object.
    struct Box {
        int x0, y0, x1, y1;
    };
    std::vector<Box> boxes;
    for (const auto& px : found) {
        Box b{std::numeric_limits<int>::max(), std::numeric_limits<int>::max(), -1, -1};
        for (int i : px) {
            const int x = i % W, y = i / W;
            b = {std::min(b.x0, x), std::min(b.y0, y), std::max(b.x1, x), std::max(b.y1, y)};
        }
        boxes.push_back(b);
    }
    const int gap = std::max(2, int(std::lround(2.0 * std::sqrt(scale))));
    std::vector<int> parent(found.size());
    for (std::size_t k = 0; k < parent.size(); k++) parent[k] = int(k);
    for (std::size_t a = 0; a < boxes.size(); a++)
        for (std::size_t b = a + 1; b < boxes.size(); b++) {
            const Box &A = boxes[a], &B = boxes[b];
            if (A.x0 - gap <= B.x1 + 1 && B.x0 - gap <= A.x1 + 1 && A.y0 - gap <= B.y1 + 1 && B.y0 - gap <= A.y1 + 1) {
                const int ra = findRoot(parent, int(a)), rb = findRoot(parent, int(b));
                parent[std::size_t(std::max(ra, rb))] = std::min(ra, rb);
            }
        }
    const double peakMin = p.aboveAmbient ? room + 3.0 : p.minTemp;
    for (std::size_t root = 0; root < found.size(); root++) {
        if (findRoot(parent, int(root)) != int(root)) continue;
        double sx = 0, sy = 0, peak = -std::numeric_limits<double>::infinity();
        int area = 0, moving = 0, x0 = std::numeric_limits<int>::max(), y0 = x0, x1 = -1, y1 = -1;
        sample_.clear();
        objectPx_.clear();
        for (std::size_t k = 0; k < found.size(); k++) {
            if (findRoot(parent, int(k)) != int(root)) continue;
            objectPx_.insert(objectPx_.end(), found[k].begin(), found[k].end());
            for (int i : found[k]) {
                const int x = i % W, y = i / W;
                const double v = t[std::size_t(i)];
                sx += x;
                sy += y;
                area++;
                moving += moving_[std::size_t(i)];
                peak = std::max(peak, v);
                x0 = std::min(x0, x);
                y0 = std::min(y0, y);
                x1 = std::max(x1, x);
                y1 = std::max(y1, y);
                sample_.push_back(float(v));
            }
        }
        if (area < minArea || area > wholeMax || peak < peakMin) continue;
        const std::size_t k90 = std::min(sample_.size() - 1, std::size_t(kTypical * double(sample_.size())));
        std::nth_element(sample_.begin(), sample_.begin() + std::ptrdiff_t(k90), sample_.end());
        if (double(sample_[k90]) > p.maxTemp) continue;
        WarmObject o;
        o.cx = sx / area;
        o.cy = sy / area;
        o.x = x0;
        o.y = y0;
        o.w = x1 - x0 + 1;
        o.h = y1 - y0 + 1;
        o.area = area;
        o.peak = peak;
        o.warmth = peak - room;
        o.moving = movement && double(moving) >= kObjectMoving * area;
        core(t, room + kCoreShare * (peak - room), o);
        out.push_back(o);
    }
    // Halos: an object much less warm than one right beside it (warmed air, a warmed cushion, a reflection) is that
    // one's halo. Flagged, not dropped: a track already following it keeps it; it starts none (ADR-042).
    if (p.halos) {
        const double reachCap = kHaloGap * std::sqrt(scale);
        for (std::size_t a = 0; a < out.size(); a++)
            for (std::size_t b = 0; b < out.size() && !out[a].halo; b++) {
                const WarmObject &weak = out[a], &strong = out[b];
                if (a == b || weak.warmth >= kHaloShare * strong.warmth) continue;
                const int dx = std::max({0, strong.x - (weak.x + weak.w), weak.x - (strong.x + strong.w)});
                const int dy = std::max({0, strong.y - (weak.y + weak.h), weak.y - (strong.y + strong.h)});
                const double reach = std::min(kHaloReach * std::hypot(double(strong.w), double(strong.h)), reachCap);
                out[a].halo = std::hypot(double(dx), double(dy)) <= reach;
            }
    }
    return out;
}

}  // namespace ircam

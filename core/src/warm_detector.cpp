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
constexpr double kRoomShare = 0.30;       // the room: this share of the frame is at or below it (a person may fill 70 %)
constexpr double kStretch = 1.5;          // a whole object (hotter parts at its edge) may exceed the largest size this much
constexpr double kHardShare = 0.90;       // ... but never fill more of the frame than this
constexpr int kOutline = 8;               // pixels: a hotter part this close to a region's outer edge is part of it
constexpr int kRingFrom = 2, kRingTo = 5; // the ring outside a region (pixels away), past the optics' blur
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
    slow_.clear();
    previous_.clear();
}

void WarmDetector::regions(std::span<const float> t, const std::vector<int>& pool, double floor, double seed,
                           std::vector<std::vector<int>>& out) {
    const int W = int(w_), H = int(h_);
    nextMark(poolMark_, pool_);
    nextMark(seenMark_, seen_);
    for (int i : pool) pool_[std::size_t(i)] = poolMark_;
    for (int start : pool) {
        if (seen_[std::size_t(start)] == seenMark_ || double(t[std::size_t(start)]) < floor) continue;
        seen_[std::size_t(start)] = seenMark_;
        queue_.clear();
        queue_.push_back(start);
        bool seeded = false;
        for (std::size_t q = 0; q < queue_.size(); q++) {
            const int i = queue_[q], x = i % W, y = i / W;
            seeded = seeded || double(t[std::size_t(i)]) >= seed;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    const int nx = x + dx, ny = y + dy;
                    if ((dx == 0 && dy == 0) || nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
                    const std::size_t j = std::size_t(ny) * std::size_t(W) + std::size_t(nx);
                    if (pool_[j] != poolMark_ || seen_[j] == seenMark_ || double(t[j]) < floor) continue;
                    seen_[j] = seenMark_;
                    queue_.push_back(int(j));
                }
        }
        if (seeded) out.push_back(queue_);
    }
}

double WarmDetector::ringContrast(std::span<const float> t, const std::vector<int>& px) {
    // The region's mean against the mean of a ring kRingFrom..kRingTo pixels outside it (grown layer by layer).
    const int W = int(w_), H = int(h_);
    nextMark(insideMark_, inside_);
    nextMark(seenMark_, seen_);
    double inside = 0.0;
    for (int i : px) {
        inside_[std::size_t(i)] = insideMark_;
        seen_[std::size_t(i)] = seenMark_;
        inside += t[std::size_t(i)];
    }
    inside /= double(px.size());
    std::vector<int>& layer = queue_;
    layer.assign(px.begin(), px.end());
    std::vector<int> next;
    double ring = 0.0;
    std::size_t count = 0;
    for (int d = 1; d <= kRingTo && !layer.empty(); d++) {
        next.clear();
        for (int i : layer) {
            const int x = i % W, y = i / W;
            const int around[4] = {x > 0 ? i - 1 : -1, x + 1 < W ? i + 1 : -1, y > 0 ? i - W : -1, y + 1 < H ? i + W : -1};
            for (int j : around) {
                if (j < 0 || seen_[std::size_t(j)] == seenMark_) continue;
                seen_[std::size_t(j)] = seenMark_;
                next.push_back(j);
                if (d >= kRingFrom) {
                    ring += t[std::size_t(j)];
                    count++;
                }
            }
        }
        layer.swap(next);
    }
    return count ? inside - ring / double(count) : 0.0;
}

bool WarmDetector::nearOutline(const std::vector<int>& region, const std::vector<std::vector<int>>& parts) {
    // Layers kOutline deep into the region from its outer edge (where it meets cooler pixels, not the frame's edge).
    const int W = int(w_), H = int(h_);
    nextMark(insideMark_, inside_);
    nextMark(seenMark_, seen_);
    for (int i : region) inside_[std::size_t(i)] = insideMark_;
    std::vector<int>& layer = queue_;
    layer.clear();
    for (int i : region) {
        const int x = i % W, y = i / W;
        const int around[4] = {x > 0 ? i - 1 : -1, x + 1 < W ? i + 1 : -1, y > 0 ? i - W : -1, y + 1 < H ? i + W : -1};
        for (int j : around)
            if (j >= 0 && inside_[std::size_t(j)] != insideMark_) {
                seen_[std::size_t(i)] = seenMark_;
                layer.push_back(i);
                break;
            }
    }
    std::vector<int> next;
    for (int d = 1; d < kOutline && !layer.empty(); d++) {
        next.clear();
        for (int i : layer) {
            const int x = i % W, y = i / W;
            const int around[4] = {x > 0 ? i - 1 : -1, x + 1 < W ? i + 1 : -1, y > 0 ? i - W : -1, y + 1 < H ? i + W : -1};
            for (int j : around) {
                if (j < 0 || inside_[std::size_t(j)] != insideMark_ || seen_[std::size_t(j)] == seenMark_) continue;
                seen_[std::size_t(j)] = seenMark_;
                next.push_back(j);
            }
        }
        layer.swap(next);
    }
    for (const auto& part : parts)
        for (int i : part)
            if (seen_[std::size_t(i)] == seenMark_) return true;
    return false;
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

bool WarmDetector::wide(const std::vector<int>& px) const {
    const int W = int(w_), H = int(h_);
    bool left = false, right = false, top = false, bottom = false;
    for (int i : px) {
        const int x = i % W, y = i / W;
        left = left || x == 0;
        right = right || x == W - 1;
        top = top || y == 0;
        bottom = bottom || y == H - 1;
    }
    return int(left) + int(right) + int(top) + int(bottom) >= 2;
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
        all_.resize(n);
        for (std::size_t i = 0; i < n; i++) all_[i] = int(i);
        pool_.assign(n, 0);
        seen_.assign(n, 0);
        inside_.assign(n, 0);
        poolMark_ = seenMark_ = insideMark_ = 0;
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
    std::size_t changed = 0;
    const double movingLimit = std::max(warmth, kMovingFloor);
    for (std::size_t i = 0; i < n; i++) {
        if (std::fabs(double(t[i]) - slow_[i]) >= movingLimit) moving_[i] = 1;
        if (std::fabs(double(t[i]) - previous_[i]) >= kMovingFloor) changed++;
        slow_[i] += float(kSlowBackground * (double(t[i]) - slow_[i]));
        previous_[i] = t[i];
    }
    paused_ = double(changed) > kPausedFraction * double(n);

    // Regions half a warmth above the room holding a pixel a full warmth above it. One too big, or a wide one touching
    // two frame edges that is not a full warmth above the ring around it (a gradient, a warm wall), is cut again at its
    // own typical (median) temperature.
    const double maxArea = p.maxArea * scale, minArea = std::max(1.0, p.minArea * scale);
    const double wholeMax = std::min(kHardShare * double(n), kStretch * maxArea);  // a whole object kept past maxArea
    struct Work {
        std::vector<int> px;
        double floor;
        int depth;
    };
    std::vector<Work> work;
    std::vector<std::vector<int>> parts, found;
    regions(t, all_, room + 0.5 * warmth, room + warmth, parts);
    for (auto& part : parts) work.push_back({std::move(part), room + 0.5 * warmth, 0});
    while (!work.empty()) {
        Work w = std::move(work.back());
        work.pop_back();
        const double area = double(w.px.size());
        const bool tooBig = area > maxArea, along = wide(w.px);
        if (!tooBig && !along) {
            found.push_back(std::move(w.px));
            continue;
        }
        // Big, or along two frame edges: a close object, a warm wall with something on it, or a gradient. Cut it at
        // its own median and look at the hotter parts: a gradient (not clearly above the ring around it) or a region
        // past wholeMax always splits; otherwise hotter parts at its outer edge (a close person's face, hands and arms)
        // mean the region is one object, and hotter parts deep inside it (a person on a warm wall) mean it is a
        // background with objects on it.
        const bool gradient = along && ringContrast(t, w.px) < warmth;
        sample_.clear();
        for (int i : w.px) sample_.push_back(t[std::size_t(i)]);
        std::nth_element(sample_.begin(), sample_.begin() + std::ptrdiff_t(sample_.size() / 2), sample_.end());
        const double floor = std::max(w.floor + 0.5 * warmth, double(sample_[sample_.size() / 2]) + 0.5 * warmth);
        parts.clear();
        regions(t, w.px, floor, floor + 0.5 * warmth, parts);
        // No hotter parts at all: a uniform warm thing, whole if it fits the preset (too big: a warm wall or floor).
        const bool whole = !gradient && area <= wholeMax && (parts.empty() ? !tooBig : nearOutline(w.px, parts));
        if (whole) {
            found.push_back(std::move(w.px));
            continue;
        }
        if (w.depth >= kMaxSplits) continue;
        for (auto& part : parts) work.push_back({std::move(part), floor, w.depth + 1});
    }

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

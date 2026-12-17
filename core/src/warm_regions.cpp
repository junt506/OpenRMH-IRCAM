// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/warm_regions.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace ircam {
namespace {

constexpr double kOutlineShare = 0.6;     // the outline stands this share of a warmth above what is around it (the peak a full one)
constexpr double kStepsPerWarmth = 15.0;  // levels in one warmth
constexpr double kFinestStep = 0.05;      // deg C: the P2's noise
constexpr int kMostLevels = 4000;
constexpr double kBlur = 12.0;            // pixels: how far a thing's edge may spread (P2 edges: about a dozen pixels)
constexpr double kOwnShare = 0.6;         // a thing on another one: a warmth below its outline it is still at most this share of it
constexpr double kRise = 0.75;            // ... and it rises above that one by this share of that one's own rise, or
constexpr double kShare = 0.05;           // is at least this share of it, its hottest point ...
constexpr double kTopRise = 1.25;         // ... this many times (clothes before a wall, with a face; not a body's warmer chest)
constexpr double kTighten = 0.25;         // the outline reported: this share of the way from the background to its typical temperature
constexpr double kPersonShare = 0.5;      // presets whose largest size is this share of the frame follow people close up: those may fill more
constexpr double kRoomShare = 0.75;       // a region along three or four of the frame's edges is the room if it fills more than this ...
constexpr double kRoomRise = 2.5;         // ... or, along all four, if a thing in it rises above it by this many times its own rise
constexpr double kBigRise = 1.5;          // more than half the frame: typically this many warmths above what is around it
constexpr int kEdgeDepth = 8;             // pixels: a hotter part this close to a region's outer edge is part of it

}  // namespace

int WarmRegions::find(int a) {
    while (up_[std::size_t(a)] != a) {
        up_[std::size_t(a)] = up_[std::size_t(up_[std::size_t(a)])];
        a = up_[std::size_t(a)];
    }
    return a;
}

void WarmRegions::build(std::span<const float> t) {
    const std::size_t n = std::size_t(w_) * std::size_t(h_);
    // The pixels by level, hottest first (a counting sort).
    level_.resize(n);
    int top = 0;
    for (std::size_t i = 0; i < n; i++) {
        level_[i] = int((double(t[i]) - low_) / step_);
        top = std::max(top, level_[i]);
    }
    start_.assign(std::size_t(top) + 2, 0);
    for (std::size_t i = 0; i < n; i++) start_[std::size_t(top - level_[i]) + 1]++;
    for (std::size_t k = 1; k < start_.size(); k++) start_[k] += start_[k - 1];
    order_.resize(n);
    std::vector<int> at(start_.begin(), start_.end() - 1);
    for (std::size_t i = 0; i < n; i++) order_[std::size_t(at[std::size_t(top - level_[i])]++)] = int(i);

    up_.assign(n, -1);
    part_.resize(n);
    nodes_.clear();
    std::vector<std::pair<int, int>> joined;  // a node whose region was joined to the one now holding this pixel
    std::vector<int> touched;
    for (int k = 0; k <= top; k++) {
        const int from = start_[std::size_t(k)], to = start_[std::size_t(k) + 1];
        if (from == to) continue;
        joined.clear();
        touched.clear();
        for (int q = from; q < to; q++) {
            const int i = order_[std::size_t(q)], x = i % w_, y = i / w_;
            up_[std::size_t(i)] = i;
            part_[std::size_t(i)] = {1, 0, x, y, x, y, -1};
            int outline = 0;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= w_ || ny >= h_) continue;
                    const int j = ny * w_ + nx;
                    const bool side = dx == 0 || dy == 0, in = up_[std::size_t(j)] >= 0;
                    if (side) outline += in ? -1 : 1;
                    if (!in) continue;
                    int a = find(i), b = find(j);
                    if (a == b) continue;
                    if (part_[std::size_t(a)].area < part_[std::size_t(b)].area) std::swap(a, b);
                    Part &A = part_[std::size_t(a)], &B = part_[std::size_t(b)];
                    if (A.node >= 0 && B.node >= 0) joined.emplace_back(B.node, i);
                    else if (B.node >= 0) A.node = B.node;
                    A.area += B.area;
                    A.outline += B.outline;
                    A.x0 = std::min(A.x0, B.x0);
                    A.y0 = std::min(A.y0, B.y0);
                    A.x1 = std::max(A.x1, B.x1);
                    A.y1 = std::max(A.y1, B.y1);
                    up_[std::size_t(b)] = a;
                }
            part_[std::size_t(find(i))].outline += outline;
            touched.push_back(i);
        }
        // Each region that changed at this level is a new node over its last one and those joined to it.
        const auto link = [&](int child, int parent) {
            nodes_[std::size_t(child)].parent = parent;
            nodes_[std::size_t(child)].next = nodes_[std::size_t(parent)].child;
            nodes_[std::size_t(parent)].child = child;
        };
        const int firstNew = int(nodes_.size());
        for (int i : touched) {
            Part& p = part_[std::size_t(find(i))];
            if (p.node >= firstNew || double(p.area) < minArea_) continue;
            const int id = int(nodes_.size());
            nodes_.push_back({top - k, p.area, p.outline, p.x0, p.y0, p.x1, p.y1, -1, -1, -1, i});
            if (p.node >= 0) link(p.node, id);
            p.node = id;
        }
        for (const auto& [child, pixel] : joined) {
            const int parent = part_[std::size_t(find(pixel))].node;
            if (parent != child && nodes_[std::size_t(child)].parent < 0) link(child, parent);
        }
    }
}

int WarmRegions::outlineLevel(int node, double limit) const {
    const Node& k = nodes_[std::size_t(node)];
    // The outline's length, without what noise adds to it where it crosses a slope.
    const double around = std::min(double(k.outline), 3.0 * ((k.x1 - k.x0 + 1) + (k.y1 - k.y0 + 1)));
    const double most = std::min(limit, k.area + kBlur * around + std::numbers::pi * kBlur * kBlur);
    // The first region it grows into that is more than its blur; the outline stands steps_ above that one's level.
    int at = k.parent;
    while (at >= 0 && double(nodes_[std::size_t(at)].area) <= most) at = nodes_[std::size_t(at)].parent;
    const int level = std::max((at >= 0 ? nodes_[std::size_t(at)].level : -1) + steps_ + 1,
                               k.parent >= 0 ? nodes_[std::size_t(k.parent)].level + 1 : 0);
    return level <= k.level ? level : -1;
}

int WarmRegions::sides(int node) const {
    const Node& k = nodes_[std::size_t(node)];
    return int(k.x0 == 0) + int(k.y0 == 0) + int(k.x1 == w_ - 1) + int(k.y1 == h_ - 1);
}

void WarmRegions::pixelsOf(std::span<const float>, int node, std::vector<int>& out) {
    const Node& k = nodes_[std::size_t(node)];
    out.clear();
    mark_++;
    seen_[std::size_t(k.pixel)] = mark_;
    out.push_back(k.pixel);
    for (std::size_t q = 0; q < out.size(); q++) {
        const int i = out[q], x = i % w_, y = i / w_;
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                const int nx = x + dx, ny = y + dy;
                if (nx < 0 || ny < 0 || nx >= w_ || ny >= h_) continue;
                const std::size_t j = std::size_t(ny) * std::size_t(w_) + std::size_t(nx);
                if (seen_[j] == mark_ || level_[j] < k.level) continue;
                seen_[j] = mark_;
                out.push_back(int(j));
            }
    }
}

// The outermost sharply outlined regions inside `node` from level `from` up that are things of their own.
void WarmRegions::sharpInside(int node, int from, double limit, std::vector<int>& out) const {
    for (int c = nodes_[std::size_t(node)].child; c >= 0; c = nodes_[std::size_t(c)].next) {
        if (outlineLevel(c, limit) >= from) out.push_back(c);
        else sharpInside(c, from, limit, out);
    }
}

// Marks the pixels of `region` up to kEdgeDepth deep from its outer edge (where it meets cooler pixels, not the frame's).
void WarmRegions::markEdge(const std::vector<int>& region) {
    const int inside = ++edgeMark_;
    edge_.resize(seen_.size(), 0);
    edgeMark_++;  // edgeMark_ - 1: in the region; edgeMark_: in its edge
    for (int i : region) edge_[std::size_t(i)] = inside;
    const auto around = [&](int i, auto&& f) {
        const int x = i % w_, y = i / w_;
        if (x > 0) f(i - 1);
        if (x + 1 < w_) f(i + 1);
        if (y > 0) f(i - w_);
        if (y + 1 < h_) f(i + w_);
    };
    std::vector<int> layer, next;
    for (int i : region) {
        bool outer = false;
        around(i, [&](int j) { outer = outer || edge_[std::size_t(j)] < inside; });
        if (outer) layer.push_back(i);
    }
    for (int i : layer) edge_[std::size_t(i)] = edgeMark_;
    for (int d = 1; d < kEdgeDepth && !layer.empty(); d++) {
        next.clear();
        for (int i : layer)
            around(i, [&](int j) {
                if (edge_[std::size_t(j)] != inside) return;
                edge_[std::size_t(j)] = edgeMark_;
                next.push_back(j);
            });
        layer.swap(next);
    }
}

std::vector<WarmRegion> WarmRegions::find(std::span<const float> t, int width, int height, double warmth, double minArea, double maxArea,
                                          double wholeMax) {
    std::vector<WarmRegion> found;
    const std::size_t n = std::size_t(width) * std::size_t(height);
    if (width < 4 || height < 4 || t.size() < n || !(warmth > 0.0)) return found;
    const auto [low, high] = std::minmax_element(t.begin(), t.begin() + std::ptrdiff_t(n));
    if (!std::isfinite(*low) || !std::isfinite(*high) || double(*high) - *low < warmth) return found;
    for (std::size_t i = 0; i < n; i++)
        if (!std::isfinite(t[i])) return found;
    if (w_ != width || h_ != height || mark_ > 1'000'000'000 || edgeMark_ > 1'000'000'000) {
        seen_.assign(n, 0);
        edge_.assign(n, 0);
        mark_ = edgeMark_ = 0;
    }
    w_ = width;
    h_ = height;
    low_ = *low;
    step_ = std::max({warmth / kStepsPerWarmth, kFinestStep, (double(*high) - *low) / kMostLevels});
    steps_ = std::max(1, int(std::lround(kOutlineShare * warmth / step_)));
    minArea_ = minArea;
    build(t);

    std::vector<int> work, parts, region, part;
    for (int k = 0; k < int(nodes_.size()); k++)
        if (nodes_[std::size_t(k)].parent < 0) work.push_back(k);
    const auto descend = [&](int node) {
        for (int c = nodes_[std::size_t(node)].child; c >= 0; c = nodes_[std::size_t(c)].next) work.push_back(c);
    };
    const auto typical = [&](std::vector<int>& px) {
        std::nth_element(px.begin(), px.begin() + std::ptrdiff_t(px.size() / 2), px.end(),
                         [&](int a, int b) { return t[std::size_t(a)] < t[std::size_t(b)]; });
        return double(t[std::size_t(px[px.size() / 2])]);
    };
    while (!work.empty()) {
        const int node = work.back();
        work.pop_back();
        const Node k = nodes_[std::size_t(node)];
        const int level = double(k.area) > wholeMax ? -1 : outlineLevel(node, double(n));
        if (level < 0) {
            descend(node);
            continue;
        }
        pixelsOf(t, node, region);
        const double background = low_ + (level - steps_) * step_, body = typical(region);
        double peak = background;
        for (int i : region) peak = std::max(peak, double(t[std::size_t(i)]));
        if (peak - background < warmth) continue;  // nothing in it is warm enough
        if (double(k.area) > 0.5 * double(n) && body - background < kBigRise * warmth) {  // a room a little warmer than a cold corner
            sharpInside(node, level + steps_, double(n), work);
            continue;
        }
        const bool tooBig = double(k.area) > maxArea;
        if (tooBig || sides(node) >= 2) {
            // Cut off by the frame: a close object, or a background with objects on it.
            parts.clear();
            sharpInside(node, level + steps_, kOwnShare * k.area, parts);
            const bool around = sides(node) == 4;
            bool own = false, atEdge = false;
            if (!parts.empty()) markEdge(region);
            // Along most of the frame's edges and most of it: the room, with something cool in it.
            bool room = sides(node) >= 3 && double(k.area) > kRoomShare * double(n);
            for (int p : parts) {
                pixelsOf(t, p, part);
                const double rise = typical(part) - body;
                double top = body;
                for (int i : part) top = std::max(top, double(t[std::size_t(i)]));
                if (rise >= kRise * (body - background) || (rise >= kOutlineShare * warmth && double(part.size()) >= kShare * double(k.area) &&
                                                            top - body >= kTopRise * (body - background)))
                    own = true;
                room = room || (around && rise >= kRoomRise * (body - background));
                atEdge = atEdge || std::any_of(part.begin(), part.end(), [&](int i) { return edge_[std::size_t(i)] == edgeMark_; });
            }
            if (room || (own && !atEdge)) {
                if (own) work.insert(work.end(), parts.begin(), parts.end());
                else sharpInside(node, level + steps_, double(n), work);  // what is sharp well above it
                continue;
            }
            if (tooBig && !atEdge && (around || maxArea <= kPersonShare * double(n))) {
                sharpInside(node, level + steps_, double(n), work);  // what is sharp well above it
                continue;
            }
        }
        // Its outline a little up its edge: the blur and the glow around something hot are not part of it.
        const double outline = background + kTighten * (body - background);
        WarmRegion out;
        out.background = background;
        for (int i : region)
            if (double(t[std::size_t(i)]) >= outline) out.pixels.push_back(i);
        std::sort(out.pixels.begin(), out.pixels.end());
        if (double(out.pixels.size()) >= minArea) found.push_back(std::move(out));
    }
    return found;
}

}  // namespace ircam

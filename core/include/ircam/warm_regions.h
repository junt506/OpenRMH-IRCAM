// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The outlines of the warm things in a temperature field, each at its own level (2026-12-16). The connected regions at
// or above a level, for every level from the hottest down, form a tree (a component tree; Nister & Stewenius' linear
// MSER): lowering the level grows regions and joins them. A region is a thing when its outline is sharp: a good half
// `warmth` lower it has grown by no more than the optics' blur all around it. A gradient, a wall lit by the sun or the glow
// beside something hot has no such level; a person has one whether they fill a tenth of the frame or most of it,
// standing free or cut off by the frame's edges. So no estimate of "the room's temperature" is needed.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace ircam {

struct WarmRegion {
    std::vector<int> pixels;   // indices, row by row (y * width + x)
    double background = 0;     // the temperature right around it (just below its outline's level)
};

class WarmRegions {
public:
    // At least `warmth` above what is around it and minArea pixels. Up to maxArea; up to wholeMax when its hotter parts
    // reach its outer edge (a close person) or when it leaves one of the frame's sides free. A region along two frame
    // edges with sharply outlined hotter things deep inside it (a person before a warm wall) gives those instead.
    std::vector<WarmRegion> find(std::span<const float> celsius, int width, int height, double warmth, double minArea, double maxArea,
                                 double wholeMax);

private:
    struct Node {
        int level, area, outline;        // the level (in steps), pixels, length of the outline (the frame's edge is none)
        int x0, y0, x1, y1;
        int parent = -1, child = -1, next = -1;  // the region it grows into; its first child; its next sibling
        int pixel;                       // one of its pixels
    };
    struct Part {  // a growing region, by its union-find root
        int area, outline, x0, y0, x1, y1, node;
    };
    int find(int a);
    void build(std::span<const float> t);
    // The lowest level at which it is this region with a sharp outline (steps_ lower it has grown by no more than the
    // blur, and is at most `limit` pixels); -1: none.
    int outlineLevel(int node, double limit) const;
    void pixelsOf(std::span<const float> t, int node, std::vector<int>& out);
    int sides(int node) const;           // how many of the frame's edges it touches
    void sharpInside(int node, int from, double limit, std::vector<int>& out) const;
    bool nearOutline(const std::vector<int>& region, const std::vector<int>& parts, std::span<const float> t);

    int w_ = 0, h_ = 0, steps_ = 0;      // steps_: the outline's stand above its surroundings, in levels
    double low_ = 0, step_ = 0, minArea_ = 0;
    std::vector<int> level_, order_, start_, up_;
    std::vector<Part> part_;
    std::vector<Node> nodes_;
    std::vector<int> queue_, seen_;
    int mark_ = 0;
};

}  // namespace ircam

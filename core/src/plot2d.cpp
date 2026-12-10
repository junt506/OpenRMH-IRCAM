// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/plot2d.h"

#include <algorithm>

namespace ircam {
namespace {
// The legacy checks are `Index < 0 || Index > _2DPlotMaxNumberOfDataSets`, which lets index 10 through and then
// writes past the arrays (D29); the port rejects it.
bool valid(int set) { return set >= 0 && set < Plot2DModel::kDataSets; }
}  // namespace

Plot2DModel::Plot2DModel() = default;

void Plot2DModel::enable(int set, bool on) {
    if (valid(set)) enabled_[static_cast<std::size_t>(set)] = on;
}

bool Plot2DModel::enabled(int set) const { return valid(set) && enabled_[static_cast<std::size_t>(set)]; }

void Plot2DModel::addPoint(float value, int set) {
    if (!enabled(set)) return;
    auto& p = sets_[static_cast<std::size_t>(set)].points;
    std::copy(p.begin() + 1, p.end(), p.begin());
    p[kLength - 1] = value;
}

void Plot2DModel::resetRenderOffset(int set) {
    if (valid(set)) sets_[static_cast<std::size_t>(set)].offset = kLength;
}

void Plot2DModel::clear() {
    yMax_ = kMaxReset;
    yMin_ = kMinReset;
    for (int i = 0; i < kDataSets; i++) {
        sets_[static_cast<std::size_t>(i)].max = yMax_;
        sets_[static_cast<std::size_t>(i)].min = yMin_;
        resetRenderOffset(i);
    }
}

void Plot2DModel::updateYRange() {
    yMax_ = kMaxReset;
    yMin_ = kMinReset;
    for (int i = 0; i < kDataSets; i++) {
        if (!enabled_[static_cast<std::size_t>(i)]) continue;
        const DataSet& d = sets_[static_cast<std::size_t>(i)];
        if (d.max > yMax_) yMax_ = d.max;
        if (d.min < yMin_) yMin_ = d.min;
    }
}

Plot2DModel::Point Plot2DModel::toPixel(float x, float y, float xMax, float xMin, float yMax, float yMin, float xAxisPixels,
                                        float yAxisPixels) {
    const float xRes = (xMax - xMin) / xAxisPixels;
    const float yRes = (yMax - yMin) / yAxisPixels;
    Point p;
    p.x = (x - xMin) / xRes + kLeftPadding;
    p.y = (yMax - y) / yRes + kTopPadding;
    return p;
}

std::vector<Plot2DModel::SetLines> Plot2DModel::plot(float xAxisPixels, float yAxisPixels) {
    std::vector<SetLines> out;
    const float xMax = static_cast<float>(kLength), xMin = 0.0f;
    for (int s = 0; s < kDataSets; s++) {
        if (!enabled_[static_cast<std::size_t>(s)]) continue;
        DataSet& d = sets_[static_cast<std::size_t>(s)];
        SetLines lines;
        lines.set = s;
        d.max = kMaxReset;
        d.min = kMinReset;
        for (unsigned int i = d.offset; i < xMax - 1; i++) {  // the newest sample only ends a segment
            const float first = d.points[i], second = d.points[i + 1];
            if (first > d.max) d.max = first;
            if (first < d.min) d.min = first;
            lines.segments.push_back({toPixel(static_cast<float>(i), first, xMax, xMin, yMax_, yMin_, xAxisPixels, yAxisPixels),
                                      toPixel(static_cast<float>(i + 1), second, xMax, xMin, yMax_, yMin_, xAxisPixels, yAxisPixels)});
        }
        if (d.offset != 0) d.offset = d.offset - 1;
        out.push_back(std::move(lines));
    }
    return out;
}

}  // namespace ircam

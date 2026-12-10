// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The 2D plot's data handling from the author's OpenGL2DPlot (src/RMH_OpenGL_2DPlot.h), without the drawing: up to 10
// data sets of the last 1000 samples, the render offset that reveals new data from the right, per-set max/min, the
// Y-axis range and the axes-to-pixel mapping. The legacy order matters and is kept as separate calls, per frame:
// addPoint() for each set, updateYRange() (from the max/min of the previous plot pass), then plot() (draws with that
// range and recomputes the max/min, skipping the newest sample as the legacy loop does).
#pragma once

#include <array>
#include <vector>

namespace ircam {

class Plot2DModel {
public:
    static constexpr int kDataSets = 10;              // _2DPlotMaxNumberOfDataSets
    static constexpr int kLength = 1000;              // _2DPlotXAxesLength
    static constexpr float kMaxReset = -10000.0f;     // _2DPlotYAxesMaximumRangeResetValue
    static constexpr float kMinReset = 10000.0f;      // _2DPlotYAxesMinimumRangeResetValue
    static constexpr float kLeftPadding = 75.0f, kTopPadding = 40.0f;  // _2DPlotLeft/TopPixelPadding

    Plot2DModel();

    // RMH_OpenGL_EnablePlotOfDataSetx / ReadPlotDataSetEnabledState. Out-of-range indices are ignored (D29).
    void enable(int set, bool on);
    bool enabled(int set) const;
    // RMH_OpenGL_AddDataPointToPlotDataSet: shift left, append; only for an enabled set.
    void addPoint(float value, int set);
    void resetRenderOffset(int set);  // RMH_OpenGL_ResetDataSetLineDataIndexRenderOffset: hide the set's history
    void clear();                     // RMH_OpenGL_Clear2DPlot

    void updateYRange();  // RMH_OpenGL_ReadDataSetsMaxMinDataRangeValues
    float yMax() const { return yMax_; }
    float yMin() const { return yMin_; }

    struct Point {
        float x = 0.0f, y = 0.0f;
    };
    struct Segment {
        Point a, b;
    };
    struct SetLines {
        int set = 0;
        std::vector<Segment> segments;  // pixel coordinates, top-left origin, ready to draw
    };
    // RMH_OpenGL_PlotDataSets for axes of xAxisPixels by yAxisPixels (XAxesLinePixelLength / YAxesLinePixelLength):
    // the enabled sets in rendering order, each set's max/min recomputed, render offsets advanced.
    std::vector<SetLines> plot(float xAxisPixels, float yAxisPixels);

    // RMH_OpenGL_2DPLotConvertXYAxesCoordinatesToPixelCoordinates.
    static Point toPixel(float x, float y, float xMax, float xMin, float yMax, float yMin, float xAxisPixels, float yAxisPixels);

    float setMax(int set) const { return sets_[static_cast<std::size_t>(set)].max; }
    float setMin(int set) const { return sets_[static_cast<std::size_t>(set)].min; }
    float sample(int set, int index) const { return sets_[static_cast<std::size_t>(set)].points[static_cast<std::size_t>(index)]; }
    int renderOffset(int set) const { return static_cast<int>(sets_[static_cast<std::size_t>(set)].offset); }

private:
    struct DataSet {
        std::array<float, kLength> points{};
        float max = kMaxReset, min = kMinReset;
        unsigned int offset = kLength;  // PlotLineDataIndexRenderOffset starts at _2DPlotXAxesLength
    };
    std::array<DataSet, kDataSets> sets_{};
    std::array<bool, kDataSets> enabled_{};
    float yMax_ = kMaxReset, yMin_ = kMinReset;
};

}  // namespace ircam

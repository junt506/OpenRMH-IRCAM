// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The 3D surface plot's geometry from the author's OpenGL surface plot (src/RMH_OpenGL_SurfacePlot.h), without GL:
// the mesh (one quad per pixel in its colour, corner heights from the raw frame) and the projection / view / model
// matrices the original built with gluPerspective, gluLookAt, glTranslatef and glRotatef. D38–D40 fixed (surface
// design 2026-12-14): every pixel is drawn, and the Z scale menu's "+60%" and "0%" have their intended values.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ircam {

// The view the mouse moves (SurfacePlotX/Y/ZTranstaledPos, SurfacePlotXAngle / YAngle / YXAngle); all 0 by default.
struct SurfaceViewState {
    float x = 0, y = 0, z = 0;
    float xAngle = 0, yAngle = 0, yxAngle = 0;
};

// Two triangles per pixel quad, six floats per vertex (x y z r g b). The mesh is (w / h) * panelHeight wide and
// panelHeight high, centred; corner heights z = (raw - rawMin) * 1 / ((rawMax - rawMin) / (panelHeight * maxZHeight)),
// drawn at -z (0 for a flat frame); colours are RGB16 / 65536. The last row / column repeat their neighbours' heights.
std::vector<float> surfaceMesh(const std::uint16_t* rgb16, const std::uint16_t* raw, unsigned w, unsigned h, float rawMax,
                               float rawMin, float panelHeight, float maxZHeight);

// Smooth Surface (an addition, not the original's): one vertex per pixel at its centre, nine floats each
// (x y z r g b nx ny nz): the pixel's colour, its height (as surfaceMesh) smoothed 1 2 1 / 4 each way with the edges
// repeated, and the unit normal of the smoothed surface. Empty below 2 x 2.
std::vector<float> surfaceSmoothMesh(const std::uint16_t* rgb16, const std::uint16_t* raw, unsigned w, unsigned h, float rawMax,
                                     float rawMin, float panelHeight, float maxZHeight);
// The triangles joining a w x h grid of vertices, two per cell: (i, i+1, i+w+1), (i, i+w+1, i+w).
std::vector<std::uint32_t> surfaceGridIndices(unsigned w, unsigned h);

// projection * lookAt * model, column-major, for a panel W x H.
std::array<float, 16> surfaceMvp(float W, float H, const SurfaceViewState& view);

// The image pixel under a point of the drawn surface (an addition: the 3D read-out). ndcX / ndcY in -1..1 (right, up),
// depth 0..1 as the depth buffer holds it; back through the inverse of mvp to the mesh of a w x h image panelHeight
// high. None for the background (depth 1), a singular matrix or a point off the image.
std::optional<std::array<int, 2>> surfacePickPixel(const std::array<float, 16>& mvp, float ndcX, float ndcY, float depth, unsigned w,
                                                   unsigned h, float panelHeight);

// Steady Surface's state: the height values and their range (raw and in temperature), averaged over consecutive
// frames. apply() replaces them with their averages for frame `id`: the same id again does not advance the average
// (the same frame shown again), an id that does not follow the last (or the first) starts over.
class SurfaceSteadyState {
public:
    void reset() { have_ = false; values_.clear(); }
    void apply(std::vector<std::uint16_t>& values, float& rawMin, float& rawMax, double& low, double& high, std::uint64_t id, float keep);

private:
    bool have_ = false;
    std::uint64_t id_ = 0;
    std::vector<float> values_;
    float min_ = 0, max_ = 0;
    double low_ = 0, high_ = 0;
};

// Save Surface As STL (an addition): a binary STL of a closed solid, w x h heights (millimetres, row-major, the image's
// first row first) on a base `baseMm` thick, `pixelMm` apart: the top surface (two triangles a cell), the walls and the
// bottom. The image's first row lies at the back (+y). Empty below 2 x 2.
std::string surfaceStl(const std::vector<float>& heightsMm, unsigned w, unsigned h, float pixelMm, float baseMm);
// A pixel's point on the drawn surface (mesh coordinates): the smooth surface's vertex at its centre, or, on the
// classic quads, a point on the quad's diagonal a tenth of the way from its first corner (where its height is drawn)
// to the opposite one, so it lies on both triangles and picks back as this pixel. The item point (x right, y down,
// W x H) of it; behind the eye, a point far
// outside the item on the side the pixel lies (a marker pins to that edge). For the max / min markers.
// A pixel's drawn height (mesh units, drawn at -z): the classic quad's first corner, or the smooth surface's smoothed
// value (1 2 1 / 4 each way, the edges repeated). From the raw values alone.
float surfacePixelHeight(const std::uint16_t* raw, unsigned w, unsigned h, unsigned x, unsigned y, float rawMax, float rawMin,
                         float panelHeight, float maxZHeight, bool smooth);
std::array<float, 3> surfacePixelPoint(const std::uint16_t* raw, unsigned w, unsigned h, unsigned x, unsigned y, float rawMax, float rawMin,
                                       float panelHeight, float maxZHeight, bool smooth);
std::optional<std::array<float, 2>> surfacePixelOnScreen(const std::array<float, 16>& mvp, float W, float H, const std::uint16_t* raw,
                                                         unsigned w, unsigned h, unsigned x, unsigned y, float rawMax, float rawMin,
                                                         float maxZHeight, bool smooth);

// "Surface Z Height Scale": 21 entries, -90% .. +90% (SurfacePlotMaxZHeight); index 4 is the default 0.5.
int surfaceZScaleCount();
float surfaceZScale(int index);
std::string surfaceZScaleLabel(int index);

}  // namespace ircam

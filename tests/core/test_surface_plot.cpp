// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The 3D surface's mesh and matrices (surface design 2026-12-14), from src/RMH_OpenGL_SurfacePlot.h.
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "doctest.h"
#include "ircam/surface_plot.h"

using namespace ircam;

namespace {

std::array<float, 4> apply(const std::array<float, 16>& m, float x, float y, float z) {  // column-major
    std::array<float, 4> o{};
    for (int r = 0; r < 4; r++) o[std::size_t(r)] = m[std::size_t(r)] * x + m[std::size_t(4 + r)] * y + m[std::size_t(8 + r)] * z + m[std::size_t(12 + r)];
    return o;
}

}  // namespace

TEST_CASE("surface mesh: one quad per pixel, corner heights and flat colours as RenderSurfacePlotPolygons") {
    const unsigned w = 4, h = 3;
    std::vector<std::uint16_t> raw(w * h), rgb(w * h * 3);
    for (unsigned i = 0; i < w * h; i++) {
        raw[i] = std::uint16_t(100 + i * 10);
        rgb[i * 3 + 0] = std::uint16_t(i * 1000);
        rgb[i * 3 + 1] = 32768;
        rgb[i * 3 + 2] = 65535;
    }
    const float H = 300.0f, maxZ = 0.5f;
    const auto mesh = surfaceMesh(rgb.data(), raw.data(), w, h, 210.0f, 100.0f, H, maxZ);
    REQUIRE(mesh.size() == std::size_t(w) * h * 6 * 6);  // two triangles, six floats per vertex
    const float scale = 1.0f / ((210.0f - 100.0f) * (1.0f / (H * maxZ)));  // ZAxesScaleFactor
    const float width = (float(w) / float(h)) * H;                          // AspectRatioCompensatedWidth
    const float qw = width / w, qh = H / h;
    // Pixel (1, 0): corners z(1,0), z(2,0), z(2,1), z(1,1), drawn at -z; the first vertex is corner 0.
    const float* v = &mesh[(0 * w + 1) * 36];
    CHECK(v[0] == doctest::Approx(-width / 2 + qw));
    CHECK(v[1] == doctest::Approx(-H / 2));
    CHECK(v[2] == doctest::Approx(-(110.0f - 100.0f) * scale));
    CHECK(v[3] == doctest::Approx(1000.0f / 65536.0f));  // RGB16 * 1/2^16 (ConversionFactor)
    CHECK(v[4] == doctest::Approx(0.5f));
    // The quad's corners in triangle order (0, 1, 2, 0, 2, 3): corner 2 is (x+1, y+1).
    const float* c2 = v + 2 * 6;
    CHECK(c2[0] == doctest::Approx(-width / 2 + 2 * qw));
    CHECK(c2[1] == doctest::Approx(-H / 2 + qh));
    CHECK(c2[2] == doctest::Approx(-(raw[1 * w + 2] - 100.0f) * scale));
    // The last row: the lower corners repeat the upper ones.
    const float* last = &mesh[((h - 1) * w + 0) * 36];
    CHECK(last[2 * 6 + 2] == doctest::Approx(last[1 * 6 + 2]));
    CHECK(last[5 * 6 + 2] == doctest::Approx(last[0 * 6 + 2]));
    // The last column: the right corners repeat the left ones.
    const float* end = &mesh[(0 * w + (w - 1)) * 36];
    CHECK(end[1 * 6 + 2] == doctest::Approx(end[0 * 6 + 2]));
}

TEST_CASE("surface mesh: a flat frame is flat, not NaN (the original divides by zero)") {
    std::vector<std::uint16_t> raw(4, 500), rgb(12, 0);
    const auto mesh = surfaceMesh(rgb.data(), raw.data(), 2, 2, 500.0f, 500.0f, 100.0f, 0.5f);
    for (std::size_t i = 2; i < mesh.size(); i += 6) CHECK(mesh[i] == 0.0f);
}

TEST_CASE("surface matrices: gluPerspective(60) + gluLookAt + the model transform") {
    const float W = 800, H = 600;
    const SurfaceViewState none{};
    const auto m = surfaceMvp(W, H, none);
    auto c = apply(m, 0, 0, 0);  // the mesh centre: the panel centre
    CHECK(c[0] / c[3] == doctest::Approx(0.0f).epsilon(1e-4));
    CHECK(c[1] / c[3] == doctest::Approx(0.0f).epsilon(1e-4));
    auto right = apply(m, 100, 0, 0);
    CHECK(right[0] / right[3] > 0.05f);  // +x stays right
    auto up = apply(m, 0, 100, 0);
    CHECK(up[1] / up[3] < -0.05f);  // rotated 180° about X: +y is drawn lower (the image's top row at the top)
    SurfaceViewState moved{};
    moved.x = 50;
    auto shifted = apply(surfaceMvp(W, H, moved), 0, 0, 0);
    CHECK(shifted[0] / shifted[3] > 0.01f);
    SurfaceViewState closer{};
    closer.z = 100;  // the wheel brings it nearer: bigger
    auto near = apply(surfaceMvp(W, H, closer), 100, 0, 0);
    CHECK(near[0] / near[3] > right[0] / right[3]);
}

TEST_CASE("surface Z height scale: the menu's values, D38 and D39 fixed") {
    REQUIRE(surfaceZScaleCount() == 21);
    CHECK(surfaceZScale(0) == doctest::Approx(0.1f));   // -90%
    CHECK(surfaceZScale(4) == doctest::Approx(0.5f));   // "-50% - Default"
    CHECK(surfaceZScale(9) == doctest::Approx(0.95f));  // -5%
    CHECK(surfaceZScale(10) == doctest::Approx(1.0f));  // 0%: the original's 0 flattened the surface (D39)
    CHECK(surfaceZScale(11) == doctest::Approx(1.05f)); // +5%
    CHECK(surfaceZScale(16) == doctest::Approx(1.5f));  // +50%
    CHECK(surfaceZScale(17) == doctest::Approx(1.6f));  // +60%: the original repeated 1.5 (D38)
    CHECK(surfaceZScale(20) == doctest::Approx(1.9f));  // +90%
    CHECK(surfaceZScaleLabel(4) == std::string("-50% - Default"));
    CHECK(surfaceZScaleLabel(17) == std::string("+60%"));
}

// Smooth Surface (owner, 2026-12-15: "are we able to improve?" the blocky, spiky surface): one vertex per pixel at its
// centre, in its colour (blended across each triangle), heights lightly smoothed (1 2 1 / 4 each way, edges repeated)
// and a normal for the lighting. Nine floats per vertex (x y z r g b nx ny nz); surfaceGridIndices joins them.
TEST_CASE("smooth surface: a vertex per pixel at its centre, in its colour") {
    const unsigned w = 4, h = 3;
    std::vector<std::uint16_t> raw(w * h, 100), rgb(w * h * 3);
    for (unsigned i = 0; i < w * h; i++) rgb[i * 3] = std::uint16_t(i * 1000);
    const float H = 300.0f;
    const auto v = surfaceSmoothMesh(rgb.data(), raw.data(), w, h, 200.0f, 100.0f, H, 0.5f);
    REQUIRE(v.size() == std::size_t(w) * h * 9);
    const float width = (float(w) / float(h)) * H, qw = width / w, qh = H / h;
    const float* p = &v[(1 * w + 2) * 9];  // pixel (2, 1)
    CHECK(p[0] == doctest::Approx(-width / 2 + 2.5f * qw));
    CHECK(p[1] == doctest::Approx(-H / 2 + 1.5f * qh));
    CHECK(p[2] == doctest::Approx(0.0f));
    CHECK(p[3] == doctest::Approx(6000.0f / 65536.0f));
    CHECK(p[8] == doctest::Approx(1.0f));  // flat: the normal is +z
    const auto idx = surfaceGridIndices(w, h);
    REQUIRE(idx.size() == std::size_t(w - 1) * (h - 1) * 6);
    CHECK(idx[0] == 0);
    CHECK(idx[1] == 1);
    CHECK(idx[2] == w + 1);
    CHECK(idx[5] == w);
}

TEST_CASE("smooth surface: a lone spike is softened, its neighbours raised") {
    const unsigned w = 5, h = 5;
    std::vector<std::uint16_t> raw(w * h, 100), rgb(w * h * 3, 0);
    raw[2 * w + 2] = 260;
    const float H = 100.0f, maxZ = 0.5f;
    const float full = -(260.0f - 100.0f) * (1.0f / ((260.0f - 100.0f) * (1.0f / (H * maxZ))));  // the classic height
    const auto v = surfaceSmoothMesh(rgb.data(), raw.data(), w, h, 260.0f, 100.0f, H, maxZ);
    CHECK(v[(2 * w + 2) * 9 + 2] == doctest::Approx(full * 4.0f / 16.0f));
    CHECK(v[(2 * w + 1) * 9 + 2] == doctest::Approx(full * 2.0f / 16.0f));
    CHECK(v[(1 * w + 1) * 9 + 2] == doctest::Approx(full * 1.0f / 16.0f));
    CHECK(v[(0 * w + 0) * 9 + 2] == doctest::Approx(0.0f));
    // The slope left of the spike leans its normal away from it (x), not up or down (y).
    const float* n = &v[(2 * w + 1) * 9 + 6];
    CHECK(std::fabs(n[0]) > 0.1f);
    CHECK(n[1] == doctest::Approx(0.0f));
    CHECK(std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) == doctest::Approx(1.0f));
}

TEST_CASE("smooth surface: a flat frame is flat; a frame too small gives nothing") {
    std::vector<std::uint16_t> raw(4, 500), rgb(12, 0);
    const auto v = surfaceSmoothMesh(rgb.data(), raw.data(), 2, 2, 500.0f, 500.0f, 100.0f, 0.5f);
    REQUIRE(v.size() == 36);
    for (std::size_t i = 2; i < v.size(); i += 9) CHECK(v[i] == 0.0f);
    CHECK(surfaceSmoothMesh(rgb.data(), raw.data(), 1, 4, 500.0f, 500.0f, 100.0f, 0.5f).empty());
    CHECK(surfaceGridIndices(1, 4).empty());
}

// The pixel under the mouse (2026-12-15, the 3D read-out): a screen point and the depth there go back through the
// matrices to the mesh, then to the image pixel.
TEST_CASE("surface pick: a projected pixel centre picks that pixel back") {
    const float W = 800, H = 600, panel = 600;
    const unsigned w = 256, h = 192;
    SurfaceViewState v{};
    v.xAngle = 20;
    v.yAngle = -35;
    v.z = 40;
    const auto mvp = surfaceMvp(W, H, v);
    const float width = (float(w) / float(h)) * panel, qw = width / w, qh = panel / h;
    for (const auto& [px, py, z] : {std::array<float, 3>{100, 50, -30}, {0, 0, 0}, {255, 191, -120}, {17, 140, -5}}) {
        const float mx = -width / 2 + qw * (px + 0.5f), my = -panel / 2 + qh * (py + 0.5f);
        const auto c = apply(mvp, mx, my, z);
        const float nx = c[0] / c[3], ny = c[1] / c[3], depth = c[2] / c[3] * 0.5f + 0.5f;
        const auto picked = surfacePickPixel(mvp, nx, ny, depth, w, h, panel);
        REQUIRE(picked.has_value());
        CHECK((*picked)[0] == int(px));
        CHECK((*picked)[1] == int(py));
    }
    CHECK_FALSE(surfacePickPixel(mvp, 0.0f, 0.0f, 1.0f, w, h, panel).has_value());  // the background
    // A point beyond the mesh's edge (as if the surface went on).
    const auto c = apply(mvp, -width / 2 - 3 * qw, 0, 0);
    CHECK_FALSE(surfacePickPixel(mvp, c[0] / c[3], c[1] / c[3], c[2] / c[3] * 0.5f + 0.5f, w, h, panel).has_value());
}

// Max / min markers (2026-12-15): a pixel at its drawn height, projected to the item; picking there gives it back.
TEST_CASE("surface point: a pixel at its drawn height projects to where picking finds it") {
    const unsigned w = 32, h = 24;
    std::vector<std::uint16_t> raw(w * h);
    for (unsigned i = 0; i < w * h; i++) raw[i] = std::uint16_t(1000 + (i * 37) % 400);
    raw[10 * w + 20] = 2000;
    const float W = 640, H = 480, maxZ = 0.5f;
    SurfaceViewState v{};
    v.xAngle = 15;
    v.yAngle = -25;
    const auto mvp = surfaceMvp(W, H, v);
    for (bool smooth : {false, true}) {
        CAPTURE(smooth);
        for (const auto& [px, py] : {std::array<unsigned, 2>{20, 10}, {3, 4}, {31, 23}}) {
            const auto at = surfacePixelOnScreen(mvp, W, H, raw.data(), w, h, px, py, 2000.0f, 1000.0f, maxZ, smooth);
            REQUIRE(at.has_value());
            // The depth there, from the same point through mvp (what the depth buffer would hold).
            const auto p = surfacePixelPoint(raw.data(), w, h, px, py, 2000.0f, 1000.0f, H, maxZ, smooth);
            const auto c = apply(mvp, p[0], p[1], p[2]);
            const float nx = (*at)[0] / W * 2 - 1, ny = 1 - (*at)[1] / H * 2;
            CHECK(nx == doctest::Approx(c[0] / c[3]).epsilon(1e-4));
            CHECK(ny == doctest::Approx(c[1] / c[3]).epsilon(1e-4));
            const auto picked = surfacePickPixel(mvp, nx, ny, c[2] / c[3] * 0.5f + 0.5f, w, h, H);
            REQUIRE(picked.has_value());
            CHECK((*picked)[0] == int(px));
            CHECK((*picked)[1] == int(py));
        }
    }
    // The point lies on the drawn surface (review, 2026-12-15): the smooth surface's vertex; on the classic quads a point
    // on the quad's diagonal near its first corner, between the mesh's corners 0 and 2.
    std::vector<std::uint16_t> rgb(w * h * 3, 0);
    const auto classic = surfaceMesh(rgb.data(), raw.data(), w, h, 2000.0f, 1000.0f, H, maxZ);
    const float* q = &classic[(10 * w + 20) * 36];
    const float* c0 = q;
    const float* c2 = q + 2 * 6;
    const auto pc = surfacePixelPoint(raw.data(), w, h, 20, 10, 2000.0f, 1000.0f, H, maxZ, false);
    for (int k = 0; k < 3; k++) CHECK(pc[std::size_t(k)] == doctest::Approx(c0[k] + 0.1f * (c2[k] - c0[k])));
    const auto smooth = surfaceSmoothMesh(rgb.data(), raw.data(), w, h, 2000.0f, 1000.0f, H, maxZ);
    const auto ps = surfacePixelPoint(raw.data(), w, h, 20, 10, 2000.0f, 1000.0f, H, maxZ, true);
    for (int k = 0; k < 3; k++) CHECK(ps[std::size_t(k)] == doctest::Approx(smooth[(10 * w + 20) * 9 + std::size_t(k)]));
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/surface_plot.h"

#include <algorithm>
#include <limits>
#include <bit>
#include <cmath>
#include <cstring>
#include <string>

namespace ircam {
namespace {

using Mat = std::array<float, 16>;  // column-major

Mat identity() {
    Mat m{};
    m[0] = m[5] = m[10] = m[15] = 1.0f;
    return m;
}

Mat mul(const Mat& a, const Mat& b) {
    Mat r{};
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++) {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a[std::size_t(k * 4 + row)] * b[std::size_t(c * 4 + k)];
            r[std::size_t(c * 4 + row)] = s;
        }
    return r;
}

Mat perspective(double fovy, double aspect, double zNear, double zFar) {  // gluPerspective
    const double f = 1.0 / std::tan(fovy * 3.14159265358979323846 / 360.0);
    Mat m{};
    m[0] = float(f / aspect);
    m[5] = float(f);
    m[10] = float((zFar + zNear) / (zNear - zFar));
    m[11] = -1.0f;
    m[14] = float(2.0 * zFar * zNear / (zNear - zFar));
    return m;
}

Mat lookAt(double ex, double ey, double ez, double cx, double cy, double cz, double ux, double uy, double uz) {  // gluLookAt
    double fx = cx - ex, fy = cy - ey, fz = cz - ez;
    const double fl = std::sqrt(fx * fx + fy * fy + fz * fz);
    fx /= fl, fy /= fl, fz /= fl;
    double sx = fy * uz - fz * uy, sy = fz * ux - fx * uz, sz = fx * uy - fy * ux;
    const double sl = std::sqrt(sx * sx + sy * sy + sz * sz);
    sx /= sl, sy /= sl, sz /= sl;
    const double vx = sy * fz - sz * fy, vy = sz * fx - sx * fz, vz = sx * fy - sy * fx;
    Mat m = identity();
    m[0] = float(sx), m[4] = float(sy), m[8] = float(sz);
    m[1] = float(vx), m[5] = float(vy), m[9] = float(vz);
    m[2] = float(-fx), m[6] = float(-fy), m[10] = float(-fz);
    Mat t = identity();
    t[12] = float(-ex), t[13] = float(-ey), t[14] = float(-ez);
    return mul(m, t);
}

Mat translate(float x, float y, float z) {
    Mat m = identity();
    m[12] = x, m[13] = y, m[14] = z;
    return m;
}

Mat rotate(float degrees, float x, float y, float z) {  // glRotatef (unit axes here)
    const double a = double(degrees) * 3.14159265358979323846 / 180.0;
    const float c = float(std::cos(a)), s = float(std::sin(a)), t = 1.0f - c;
    Mat m = identity();
    m[0] = t * x * x + c, m[4] = t * x * y - s * z, m[8] = t * x * z + s * y;
    m[1] = t * x * y + s * z, m[5] = t * y * y + c, m[9] = t * y * z - s * x;
    m[2] = t * x * z - s * y, m[6] = t * y * z + s * x, m[10] = t * z * z + c;
    return m;
}

struct ZScale {
    const char* label;
    float value;
};
// SurfacePlotGUI.h's "Surface Z Height Scale" items and tags; +60% was 1.5 (D38) and 0% was 0 (D39).
constexpr ZScale kZScales[21] = {{"-90%", 0.1f}, {"-80%", 0.2f},  {"-70%", 0.3f},  {"-60%", 0.4f},  {"-50% - Default", 0.5f},
                                 {"-40%", 0.6f}, {"-30%", 0.7f},  {"-20%", 0.8f},  {"-10%", 0.9f},  {"-5%", 0.95f},
                                 {"0%", 1.0f},   {"+5%", 1.05f},  {"+10%", 1.1f},  {"+20%", 1.2f},  {"+30%", 1.3f},
                                 {"+40%", 1.4f}, {"+50%", 1.5f},  {"+60%", 1.6f},  {"+70%", 1.7f},  {"+80%", 1.8f},
                                 {"+90%", 1.9f}};

}  // namespace

std::vector<float> surfaceMesh(const std::uint16_t* rgb16, const std::uint16_t* raw, unsigned w, unsigned h, float rawMax,
                               float rawMin, float panelHeight, float maxZHeight) {
    std::vector<float> out;
    if (w == 0 || h == 0 || !rgb16 || !raw) return out;
    out.reserve(std::size_t(w) * h * 36);
    const float span = rawMax - rawMin;
    // ZAxesScaleFactor = 1 / ((max - min) * (1 / (H * MaxZHeight))); a flat frame (the original's division by zero)
    // gives a flat surface.
    const float scale = span > 0.0f ? 1.0f / (span * (1.0f / (panelHeight * maxZHeight))) : 0.0f;
    const float width = (float(w) / float(h)) * panelHeight;  // AspectRatioCompensatedWidth
    const float qw = width / float(w), qh = panelHeight / float(h);
    const float x0 = -width * 0.5f, y0 = -panelHeight * 0.5f;
    const float conversion = 0.00001525902190f;  // 1 / 2^16
    const auto z = [&](unsigned x, unsigned y) { return -((float(raw[std::size_t(y) * w + x]) - rawMin) * scale); };
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++) {
            const unsigned x1 = x + 1 < w ? x + 1 : x, y1 = y + 1 < h ? y + 1 : y;
            const std::size_t p = (std::size_t(y) * w + x) * 3;
            const float r = float(rgb16[p]) * conversion, g = float(rgb16[p + 1]) * conversion, b = float(rgb16[p + 2]) * conversion;
            const float c[4][3] = {{x0 + qw * float(x), y0 + qh * float(y), z(x, y)},
                                   {x0 + qw * float(x + 1), y0 + qh * float(y), z(x1, y)},
                                   {x0 + qw * float(x + 1), y0 + qh * float(y + 1), z(x1, y1)},
                                   {x0 + qw * float(x), y0 + qh * float(y + 1), z(x, y1)}};
            for (int k : {0, 1, 2, 0, 2, 3}) out.insert(out.end(), {c[k][0], c[k][1], c[k][2], r, g, b});
        }
    return out;
}

std::vector<float> surfaceSmoothMesh(const std::uint16_t* rgb16, const std::uint16_t* raw, unsigned w, unsigned h, float rawMax,
                                     float rawMin, float panelHeight, float maxZHeight) {
    std::vector<float> out;
    if (w < 2 || h < 2 || !rgb16 || !raw) return out;
    const float span = rawMax - rawMin;
    const float scale = span > 0.0f ? 1.0f / (span * (1.0f / (panelHeight * maxZHeight))) : 0.0f;  // as surfaceMesh
    const float width = (float(w) / float(h)) * panelHeight;
    const float qw = width / float(w), qh = panelHeight / float(h);
    const float x0 = -width * 0.5f, y0 = -panelHeight * 0.5f;
    const float conversion = 0.00001525902190f;  // 1 / 2^16
    // Heights smoothed 1 2 1 / 4 across, then down (edges repeated), drawn at -z.
    const auto at = [](unsigned i, int d, unsigned n) { return unsigned(std::clamp(int(i) + d, 0, int(n) - 1)); };
    std::vector<float> across(std::size_t(w) * h), z(std::size_t(w) * h);
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++) {
            const auto r = [&](unsigned xx) { return float(raw[std::size_t(y) * w + xx]) - rawMin; };
            across[std::size_t(y) * w + x] = (r(at(x, -1, w)) + 2.0f * r(x) + r(at(x, 1, w))) * 0.25f;
        }
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++) {
            const auto a = [&](unsigned yy) { return across[std::size_t(yy) * w + x]; };
            z[std::size_t(y) * w + x] = -((a(at(y, -1, h)) + 2.0f * a(y) + a(at(y, 1, h))) * 0.25f) * scale;
        }
    out.reserve(std::size_t(w) * h * 9);
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++) {
            const std::size_t i = std::size_t(y) * w + x, p = i * 3;
            // The slope from the neighbours either side (one side at the edges); normal = (-dz/dx, -dz/dy, 1), unit.
            const unsigned xl = at(x, -1, w), xr = at(x, 1, w), yu = at(y, -1, h), yd = at(y, 1, h);
            const float dzdx = (z[std::size_t(y) * w + xr] - z[std::size_t(y) * w + xl]) / (float(xr - xl) * qw);
            const float dzdy = (z[std::size_t(yd) * w + x] - z[std::size_t(yu) * w + x]) / (float(yd - yu) * qh);
            const float length = std::sqrt(dzdx * dzdx + dzdy * dzdy + 1.0f);
            out.insert(out.end(), {x0 + qw * (float(x) + 0.5f), y0 + qh * (float(y) + 0.5f), z[i], float(rgb16[p]) * conversion,
                                   float(rgb16[p + 1]) * conversion, float(rgb16[p + 2]) * conversion, -dzdx / length,
                                   -dzdy / length, 1.0f / length});
        }
    return out;
}

std::vector<std::uint32_t> surfaceGridIndices(unsigned w, unsigned h) {
    std::vector<std::uint32_t> out;
    if (w < 2 || h < 2) return out;
    out.reserve(std::size_t(w - 1) * (h - 1) * 6);
    for (unsigned y = 0; y + 1 < h; y++)
        for (unsigned x = 0; x + 1 < w; x++) {
            const std::uint32_t i = y * w + x;
            out.insert(out.end(), {i, i + 1, i + w + 1, i, i + w + 1, i + w});
        }
    return out;
}

std::array<float, 16> surfaceMvp(float W, float H, const SurfaceViewState& v) {
    // RMH_OpenGL_UpdateTextureFieldOfView: gluPerspective(60, W/H, 5, 10000) then gluLookAt on the projection stack.
    const double distance = double(H) * 1.732051393;  // PlaneDistance = H * tan(half field of view) as written
    const Mat projection = mul(perspective(60.0, double(W) / double(H), 5.0, 10000.0),
                               lookAt(W * 0.5, H * 0.5, distance * 0.5, W * 0.5, H * 0.5, 0.0, 0.0, 1.0, 0.0));
    // RMH_OpenGL_RenderSurfacePlot (the window and the panel the same size): translate(W/2 + X, H/2 - Y, Z), then
    // rotate(180 + YAngle) about X, rotate(-XAngle) about Z, rotate(-YXAngle) about Y.
    Mat model = translate(W * 0.5f + v.x, H * 0.5f - v.y, v.z);
    model = mul(model, rotate(180.0f + v.yAngle, 1, 0, 0));
    model = mul(model, rotate(-v.xAngle, 0, 0, 1));
    model = mul(model, rotate(-v.yxAngle, 0, 1, 0));
    return mul(projection, model);
}

std::optional<std::array<int, 2>> surfacePickPixel(const std::array<float, 16>& mvp, float ndcX, float ndcY, float depth, unsigned w,
                                                   unsigned h, float panelHeight) {
    if (w == 0 || h == 0 || depth >= 1.0f || depth < 0.0f) return std::nullopt;
    // The inverse of mvp (Gauss-Jordan, partial pivoting, in double), column-major like mvp.
    double a[4][8];
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) {
            a[r][c] = double(mvp[std::size_t(c * 4 + r)]);
            a[r][c + 4] = r == c ? 1.0 : 0.0;
        }
    for (int c = 0; c < 4; c++) {
        int pivot = c;
        for (int r = c + 1; r < 4; r++)
            if (std::fabs(a[r][c]) > std::fabs(a[pivot][c])) pivot = r;
        if (std::fabs(a[pivot][c]) < 1e-12) return std::nullopt;
        if (pivot != c)
            for (int k = 0; k < 8; k++) std::swap(a[c][k], a[pivot][k]);
        const double d = a[c][c];
        for (int k = 0; k < 8; k++) a[c][k] /= d;
        for (int r = 0; r < 4; r++) {
            if (r == c) continue;
            const double f = a[r][c];
            for (int k = 0; k < 8; k++) a[r][k] -= f * a[c][k];
        }
    }
    const double in[4] = {ndcX, ndcY, 2.0 * double(depth) - 1.0, 1.0};
    double out[4] = {0, 0, 0, 0};
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) out[r] += a[r][c + 4] * in[c];
    if (std::fabs(out[3]) < 1e-12) return std::nullopt;
    const double mx = out[0] / out[3], my = out[1] / out[3];
    const double width = (double(w) / double(h)) * panelHeight;
    const double px = std::floor((mx + width * 0.5) / (width / w)), py = std::floor((my + panelHeight * 0.5) / (panelHeight / h));
    if (px < 0 || py < 0 || px >= double(w) || py >= double(h)) return std::nullopt;
    return std::array<int, 2>{int(px), int(py)};
}

void SurfaceSteadyState::apply(std::vector<std::uint16_t>& values, float& rawMin, float& rawMax, double& low, double& high, std::uint64_t id,
                               float keep) {
    const bool same = have_ && id == id_ && values_.size() == values.size();
    const bool follows = have_ && id == id_ + 1 && values_.size() == values.size();
    if (!same && !follows) {  // the first frame, a gap or another size: start over at this frame
        values_.assign(values.begin(), values.end());
        min_ = rawMin;
        max_ = rawMax;
        low_ = low;
        high_ = high;
    } else if (follows) {
        const float take = 1.0f - std::clamp(keep, 0.0f, 1.0f);
        for (std::size_t i = 0; i < values.size(); i++) values_[i] += take * (float(values[i]) - values_[i]);
        min_ += take * (rawMin - min_);
        max_ += take * (rawMax - max_);
        low_ += double(take) * (low - low_);
        high_ += double(take) * (high - high_);
    }
    have_ = true;
    id_ = id;
    for (std::size_t i = 0; i < values.size(); i++) values[i] = std::uint16_t(std::lround(std::clamp(values_[i], 0.0f, 65535.0f)));
    rawMin = min_;
    rawMax = max_;
    low = low_;
    high = high_;
}

std::string surfaceStl(const std::vector<float>& heightsMm, unsigned w, unsigned h, float pixelMm, float baseMm) {
    if (w < 2 || h < 2 || heightsMm.size() < std::size_t(w) * h) return {};
    using V = std::array<float, 3>;
    // Column c, row r: x = c, y = (h - 1 - r) (the first row at the back), top at base + height, bottom at 0.
    static_assert(std::endian::native == std::endian::little && std::numeric_limits<float>::is_iec559,
                  "binary STL is little-endian IEEE floats, copied as they are");
    // A height below 0 (a pixel under the firmware's minimum) or not a number sits on the base, never through it.
    const auto height = [&](unsigned c, unsigned r) {
        const float v = heightsMm[std::size_t(r) * w + c];
        return std::isfinite(v) ? std::max(v, 0.0f) : 0.0f;
    };
    const auto top = [&](unsigned c, unsigned r) { return V{float(c) * pixelMm, float(h - 1 - r) * pixelMm, baseMm + height(c, r)}; };
    const auto bottom = [&](unsigned c, unsigned r) { return V{float(c) * pixelMm, float(h - 1 - r) * pixelMm, 0.0f}; };
    std::string out(80, '\0');
    const std::string title = "OpenRMH-IRCAM thermal surface";
    out.replace(0, title.size(), title);
    out.append(4, '\0');
    std::uint32_t count = 0;
    const auto tri = [&](const V& a, const V& b, const V& c) {
        const V u{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        V n{u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
        const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len > 0) n = {n[0] / len, n[1] / len, n[2] / len};
        float rec[12] = {n[0], n[1], n[2], a[0], a[1], a[2], b[0], b[1], b[2], c[0], c[1], c[2]};
        out.append(reinterpret_cast<const char*>(rec), sizeof rec);
        out.append(2, '\0');  // attribute byte count
        count++;
    };
    // The top and the bottom: two triangles a cell, counter-clockwise from outside.
    for (unsigned r = 0; r + 1 < h; r++)
        for (unsigned c = 0; c + 1 < w; c++) {
            const V a = top(c, r), b = top(c + 1, r), cc = top(c + 1, r + 1), d = top(c, r + 1);
            tri(a, d, cc);  // split (c, r) to (c + 1, r + 1), as the drawn meshes
            tri(a, cc, b);
            const V ab = bottom(c, r), bb = bottom(c + 1, r), cb = bottom(c + 1, r + 1), db = bottom(c, r + 1);
            tri(ab, cb, db);
            tri(ab, bb, cb);
        }
    // The walls, along the outline counter-clockwise seen from above: front, right, back, left.
    std::vector<std::array<unsigned, 2>> loop;
    for (unsigned c = 0; c + 1 < w; c++) loop.push_back({c, h - 1});
    for (unsigned r = h - 1; r > 0; r--) loop.push_back({w - 1, r});
    for (unsigned c = w - 1; c > 0; c--) loop.push_back({c, 0});
    for (unsigned r = 0; r + 1 < h; r++) loop.push_back({0, r});
    for (std::size_t k = 0; k < loop.size(); k++) {
        const auto& p = loop[k];
        const auto& q = loop[(k + 1) % loop.size()];
        const V pb = bottom(p[0], p[1]), qb = bottom(q[0], q[1]), pt = top(p[0], p[1]), qt = top(q[0], q[1]);
        tri(pb, qb, qt);
        tri(pb, qt, pt);
    }
    std::memcpy(out.data() + 80, &count, 4);
    return out;
}

float surfacePixelHeight(const std::uint16_t* raw, unsigned w, unsigned h, unsigned x, unsigned y, float rawMax, float rawMin,
                         float panelHeight, float maxZHeight, bool smooth) {
    if (!raw || x >= w || y >= h) return 0.0f;
    const float span = rawMax - rawMin;
    const float scale = span > 0.0f ? 1.0f / (span * (1.0f / (panelHeight * maxZHeight))) : 0.0f;
    const auto r = [&](unsigned xx, unsigned yy) { return float(raw[std::size_t(yy) * w + xx]) - rawMin; };
    if (!smooth) return -r(x, y) * scale;
    // As surfaceSmoothMesh: 1 2 1 / 4 across, then down, the edges repeated.
    const auto at = [](unsigned i, int d, unsigned n) { return unsigned(std::clamp(int(i) + d, 0, int(n) - 1)); };
    const auto across = [&](unsigned yy) { return (r(at(x, -1, w), yy) + 2.0f * r(x, yy) + r(at(x, 1, w), yy)) * 0.25f; };
    return -((across(at(y, -1, h)) + 2.0f * across(y) + across(at(y, 1, h))) * 0.25f) * scale;
}

std::array<float, 3> surfacePixelPoint(const std::uint16_t* raw, unsigned w, unsigned h, unsigned x, unsigned y, float rawMax, float rawMin,
                                       float panelHeight, float maxZHeight, bool smooth) {
    const float width = (float(w) / float(h)) * panelHeight, qw = width / float(w), qh = panelHeight / float(h);
    const float x0 = -width * 0.5f, y0 = -panelHeight * 0.5f;
    if (smooth)
        return {x0 + qw * (float(x) + 0.5f), y0 + qh * (float(y) + 0.5f),
                surfacePixelHeight(raw, w, h, x, y, rawMax, rawMin, panelHeight, maxZHeight, true)};
    // The classic quad: its corner 0 carries this pixel's height, corner 2 the next row's and column's (repeated at the
    // last ones, as surfaceMesh); the point a tenth of the way along that diagonal.
    const unsigned x1 = x + 1 < w ? x + 1 : x, y1 = y + 1 < h ? y + 1 : y;
    const float z0 = surfacePixelHeight(raw, w, h, x, y, rawMax, rawMin, panelHeight, maxZHeight, false);
    const float z2 = surfacePixelHeight(raw, w, h, x1, y1, rawMax, rawMin, panelHeight, maxZHeight, false);
    constexpr float t = 0.1f;
    return {x0 + qw * (float(x) + t), y0 + qh * (float(y) + t), z0 + t * (z2 - z0)};
}

std::optional<std::array<float, 2>> surfacePixelOnScreen(const std::array<float, 16>& mvp, float W, float H, const std::uint16_t* raw,
                                                         unsigned w, unsigned h, unsigned x, unsigned y, float rawMax, float rawMin,
                                                         float maxZHeight, bool smooth) {
    if (!raw || w == 0 || h == 0 || x >= w || y >= h || W <= 0 || H <= 0) return std::nullopt;
    const auto [px, py, pz] = surfacePixelPoint(raw, w, h, x, y, rawMax, rawMin, H, maxZHeight, smooth);
    float c[4];
    for (int r = 0; r < 4; r++)
        c[r] = mvp[std::size_t(r)] * px + mvp[std::size_t(4 + r)] * py + mvp[std::size_t(8 + r)] * pz + mvp[std::size_t(12 + r)];
    if (c[3] <= 0.0f) {
        // Behind the eye: no screen position, but a side. A point far outside the item in the clip-space direction
        // (x right, y up), so a marker pins to that edge; straight behind, below the item.
        const float len = std::hypot(c[0], c[1]);
        const float dx = len > 1e-6f ? c[0] / len : 0.0f, dy = len > 1e-6f ? c[1] / len : -1.0f;
        const float far = 4.0f * std::max(W, H);
        return std::array<float, 2>{0.5f * W + dx * far, 0.5f * H - dy * far};
    }
    return std::array<float, 2>{(c[0] / c[3] + 1.0f) * 0.5f * W, (1.0f - c[1] / c[3]) * 0.5f * H};
}

int surfaceZScaleCount() { return 21; }
float surfaceZScale(int index) { return index >= 0 && index < 21 ? kZScales[index].value : 0.5f; }
std::string surfaceZScaleLabel(int index) { return index >= 0 && index < 21 ? kZScales[index].label : ""; }

}  // namespace ircam

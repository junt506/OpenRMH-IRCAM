// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "doctest.h"

#include <cmath>
#include <random>
#include <vector>

#include "ircam/camera_motion.h"

using ircam::CameraMotion;
using ircam::FrameMotion;

namespace {

constexpr int W = 256, H = 192;

// A room: a few soft warm and cool things at fixed places in the world, seen from (ox, oy), with the P2's noise.
std::vector<float> room(double ox, double oy, unsigned seed, double noise = 0.05) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> n(0.0, noise);
    static const double things[][4] = {{40, 30, 14, 2.0}, {200, 40, 25, -1.5}, {120, 100, 18, 3.0}, {60, 160, 22, 1.0},
                                       {230, 150, 16, 2.5}, {-30, 90, 20, 1.5}, {300, 100, 24, -2.0}, {150, 220, 20, 2.0}};
    std::vector<float> t(std::size_t(W * H));
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            double v = 20.0;
            for (const auto& q : things) {
                const double dx = x + ox - q[0], dy = y + oy - q[1];
                v += q[3] / (1.0 + std::exp((std::hypot(dx, dy) - q[2]) / 1.5));  // the optics' soft edge
            }
            t[std::size_t(y * W + x)] = float(v + n(rng));
        }
    return t;
}

void disc(std::vector<float>& t, double cx, double cy, double r, float value) {
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (std::hypot(x - cx, y - cy) <= r) t[std::size_t(y * W + x)] = value;
}

}  // namespace

TEST_CASE("camera motion: a still camera has none, whatever the noise") {
    CameraMotion m;
    for (unsigned k = 0; k < 10; k++) {
        const FrameMotion f = m.update(room(0, 0, k), W, H);
        CHECK(f.dx == 0.0);
        CHECK(f.dy == 0.0);
        CHECK_FALSE(f.camera);
    }
}

TEST_CASE("camera motion: pans are measured to half a pixel, slow and fast") {
    for (const auto& v : {std::pair{3.0, 0.0}, {-7.5, 2.0}, {20.0, -12.0}, {-40.0, 16.0}}) {
        CameraMotion m;
        m.update(room(0, 0, 1), W, H);
        const FrameMotion f = m.update(room(-v.first, -v.second, 2), W, H);  // the camera goes left: the picture right
        CAPTURE(v.first);
        CHECK(std::fabs(f.dx - v.first) <= 0.5);
        CHECK(std::fabs(f.dy - v.second) <= 0.5);
        CHECK(f.camera);
    }
}

TEST_CASE("camera motion: a person walking by does not move the camera") {
    CameraMotion m;
    auto a = room(0, 0, 1), b = room(0, 0, 2);
    disc(a, 100, 110, 30, 33.0f);
    disc(b, 112, 110, 30, 33.0f);
    m.update(a, W, H);
    const FrameMotion f = m.update(b, W, H);
    CHECK(f.dx == 0.0);
    CHECK(f.dy == 0.0);
    CHECK_FALSE(f.camera);
}

TEST_CASE("camera motion: something moving before a plain wall is not the camera") {
    CameraMotion m;
    auto wall = [](unsigned seed) {
        std::mt19937 rng(seed);
        std::normal_distribution<float> n(20.0f, 0.05f);
        std::vector<float> t(std::size_t(W * H));
        for (float& v : t) v = n(rng);
        return t;
    };
    auto a = wall(1), b = wall(2);
    disc(a, 60, 60, 12, 33.0f);
    disc(b, 68, 60, 12, 33.0f);
    m.update(a, W, H);
    CHECK_FALSE(m.update(b, W, H).camera);  // the shift itself cannot be told apart here
}

TEST_CASE("camera motion: another frame size, a reset and an empty frame start over") {
    CameraMotion m;
    m.update(room(0, 0, 1), W, H);
    const std::vector<float> small(std::size_t(160 * 120), 20.0f);
    CHECK(m.update(small, 160, 120).dx == 0.0);
    m.update(room(0, 0, 1), W, H);
    m.reset();
    CHECK(m.update(room(-20, 0, 2), W, H).dx == 0.0);
    CHECK(m.update({}, 0, 0).dx == 0.0);
    std::vector<float> bad(std::size_t(W * H), std::nanf(""));
    const FrameMotion f = m.update(bad, W, H);
    CHECK(f.dx == 0.0);
}

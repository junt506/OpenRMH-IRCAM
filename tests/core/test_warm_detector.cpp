// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Smart tracking (design 2026-12-12 Part B): warm objects against their surroundings, with presets and movement.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

#include "doctest.h"

#include "ircam/warm_tracking.h"

namespace {

constexpr std::uint32_t W = 256, H = 192;

struct Scene {
    std::vector<float> t = std::vector<float>(std::size_t(W) * H);
    std::mt19937 rng{20261212};
    std::normal_distribution<float> noise{0.0f, 0.05f};
    explicit Scene(float background = 20.0f) { fill(background); }
    void fill(float level) {
        for (auto& v : t) v = level + noise(rng);
    }
    void disc(double cx, double cy, double r, float level) {
        for (std::uint32_t y = 0; y < H; y++)
            for (std::uint32_t x = 0; x < W; x++)
                if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r) t[std::size_t(y) * W + x] = level + noise(rng);
    }
};

const ircam::WarmPreset& preset(const char* name) {
    for (const auto& p : ircam::warmPresets())
        if (std::string(p.name) == name) return p;
    FAIL("no preset");
    return ircam::warmPresets()[0];
}

}  // namespace

TEST_CASE("detector: warm blobs are found") {
    Scene s;
    s.disc(50, 50, 6, 34.0f);
    s.disc(150, 100, 6, 34.0f);
    s.disc(200, 160, 6, 34.0f);
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Human"), 0.0, false);
    REQUIRE(objects.size() == 3);
    for (const auto& o : objects) {
        const bool near = (std::abs(o.cx - 50) < 1 && std::abs(o.cy - 50) < 1) || (std::abs(o.cx - 150) < 1 && std::abs(o.cy - 100) < 1) ||
                          (std::abs(o.cx - 200) < 1 && std::abs(o.cy - 160) < 1);
        CHECK(near);
        CHECK(o.peak == doctest::Approx(34.0).epsilon(0.01));
        CHECK(o.warmth > 10.0);
    }
}

TEST_CASE("detector: below the warmth nothing, unless the sensitivity allows") {
    Scene s;
    s.disc(128, 96, 8, 21.0f);
    ircam::WarmDetector d;
    CHECK(d.detect(s.t, W, H, preset("Animal"), 0.0, false).empty());    // 1.5 °C needed
    CHECK(d.detect(s.t, W, H, preset("Animal"), 0.5, false).size() == 1);  // the slider at 0.5 °C
}

TEST_CASE("detector: presets filter by size and temperature") {
    Scene s;
    s.t[std::size_t(40) * W + 40] = 60.0f;  // a 2-px hot speck
    s.t[std::size_t(40) * W + 41] = 60.0f;
    ircam::WarmDetector d;
    CHECK(d.detect(s.t, W, H, preset("Electronics"), 0.0, false).size() == 1);
    CHECK(d.detect(s.t, W, H, preset("Human"), 0.0, false).empty());
    Scene hot;
    hot.disc(128, 96, 10, 50.0f);
    CHECK(d.detect(hot.t, W, H, preset("Human"), 0.0, false).empty());  // above 38 °C
    CHECK(d.detect(hot.t, W, H, preset("Electronics"), 0.0, false).size() == 1);
    Scene big;  // a warm area of about 30000 px: too big for Animal and Vehicle
    for (std::uint32_t y = 0; y < 160; y++)
        for (std::uint32_t x = 0; x < 190; x++) big.t[std::size_t(y) * W + x] = 33.0f;
    CHECK(d.detect(big.t, W, H, preset("Animal"), 0.0, false).empty());
}

TEST_CASE("detector: a uniformly warm frame or a gentle ramp gives nothing") {
    ircam::WarmDetector d;
    Scene warm(30.0f);
    CHECK(d.detect(warm.t, W, H, preset("Human"), 0.0, false).empty());
    Scene ramp;
    for (std::uint32_t y = 0; y < H; y++)
        for (std::uint32_t x = 0; x < W; x++) ramp.t[std::size_t(y) * W + x] = 20.0f + 4.0f * float(x) / W;
    CHECK(d.detect(ramp.t, W, H, preset("Animal"), 0.0, false).empty());
    std::vector<float> tiny(9, 20.0f);
    CHECK(d.detect(tiny, 3, 3, preset("Human"), 0.0, false).empty());
}

TEST_CASE("detector: movement") {
    ircam::WarmDetector d;
    std::vector<ircam::WarmObject> objects;
    for (int k = 0; k < 10; k++) {  // still
        Scene s;
        s.disc(100, 96, 6, 34.0f);
        objects = d.detect(s.t, W, H, preset("Human"), 0.0, true);
    }
    REQUIRE(objects.size() == 1);
    CHECK_FALSE(objects[0].moving);
    for (int k = 0; k < 10; k++) {  // walking 4 px per frame
        Scene s;
        s.disc(100 + 4 * k, 96, 6, 34.0f);
        objects = d.detect(s.t, W, H, preset("Human"), 0.0, true);
    }
    REQUIRE(objects.size() == 1);
    CHECK(objects[0].moving);
    CHECK_FALSE(d.movementPaused());
    ircam::WarmDetector pan;  // the camera panning over a textured scene
    for (int k = 0; k < 10; k++) {
        Scene s;
        for (std::uint32_t y = 0; y < H; y++)
            for (std::uint32_t x = 0; x < W; x++) s.t[std::size_t(y) * W + x] = 20.0f + 3.0f * float(((x + 5 * k) / 8 + y / 8) % 2);
        pan.detect(s.t, W, H, preset("Human"), 0.0, true);
    }
    CHECK(pan.movementPaused());
}

TEST_CASE("detector: a blurred hot object is judged and reported by its whole region") {
    // Real optics blur: the edge of a 50 degC disc passes through the Human range. The object is still 50 degC.
    Scene s;
    for (std::uint32_t y = 0; y < H; y++)
        for (std::uint32_t x = 0; x < W; x++) {
            const double d = std::hypot(double(x) - 128.0, double(y) - 96.0);
            const double t = d <= 10 ? 1.0 : d >= 16 ? 0.0 : (16 - d) / 6.0;  // a soft 6-px edge
            s.t[std::size_t(y) * W + x] = float(20.0 + 30.0 * t);
        }
    ircam::WarmDetector d;
    CHECK(d.detect(s.t, W, H, preset("Human"), 0.0, false).empty());  // 50 degC is no person
    const auto e = d.detect(s.t, W, H, preset("Electronics"), 0.0, false);
    REQUIRE(e.size() == 1);
    CHECK(e[0].peak == doctest::Approx(50.0).epsilon(0.01));
    CHECK(e[0].warmth > 25.0);
}

TEST_CASE("detector: everything above the preset's range gives nothing") {
    Scene s;
    s.disc(60, 60, 8, 45.0f);
    s.disc(180, 120, 8, 47.0f);
    ircam::WarmDetector d;
    CHECK(d.detect(s.t, W, H, preset("Human"), 0.0, false).empty());
}

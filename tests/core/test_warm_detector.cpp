// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Smart tracking (design 2026-12-12 Part B): warm objects against their surroundings, with presets and movement.
#include <algorithm>
#include <cmath>
#include <limits>
#include <cstdint>
#include <random>
#include <string>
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

namespace {

// A person close to the camera: 26 degC clothes, 31 degC skin, in a 22 degC room (owner's camera check 2026-12-12).
Scene person() {
    Scene s(22.0f);
    auto rect = [&](int x0, int y0, int w, int h, float level) {
        for (int y = y0; y < y0 + h && y < int(H); y++)
            for (int x = x0; x < x0 + w && x < int(W); x++) s.t[std::size_t(y) * W + x] = level + s.noise(s.rng);
    };
    rect(98, 50, 60, 90, 26.0f);   // torso (clothes)
    rect(86, 52, 12, 70, 31.0f);   // arms
    rect(158, 52, 12, 70, 31.0f);
    rect(104, 140, 14, 52, 31.0f);  // legs
    rect(138, 140, 14, 52, 31.0f);
    s.disc(128, 38, 14, 31.0f);     // head
    return s;
}

}  // namespace

TEST_CASE("detector: a person close to the camera is one object") {
    for (const char* name : {"Any", "Human"}) {
        CAPTURE(name);
        Scene s = person();
        ircam::WarmDetector d;
        const auto objects = d.detect(s.t, W, H, preset(name), 0.0, false);
        REQUIRE(objects.size() == 1);
        const auto& o = objects[0];
        CHECK(o.x <= 87);
        CHECK(o.x + o.w >= 169);
        CHECK(o.y <= 25);
        CHECK(o.y + o.h >= 191);
        CHECK(o.peak == doctest::Approx(31.0).epsilon(0.01));
    }
}

TEST_CASE("detector: a person holding something hot is still a person") {
    Scene s = person();
    s.disc(80, 120, 5, 60.0f);  // a mug in the hand, touching the arm
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Human"), 0.0, false);
    REQUIRE(objects.size() == 1);
    CHECK(objects[0].area > 8000);
}

TEST_CASE("detector: a warm object on a large warm wall") {
    // The left 55 % of the frame is a 25 degC wall in a 20 degC room (too big for Animal), with a 32 degC animal on it.
    Scene s(20.0f);
    for (std::uint32_t y = 0; y < H; y++)
        for (std::uint32_t x = 0; x < 141; x++) s.t[std::size_t(y) * W + x] = 25.0f + s.noise(s.rng);
    s.disc(51, 96, 15, 32.0f);
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Animal"), 0.0, false);
    REQUIRE(objects.size() == 1);
    CHECK(objects[0].cx == doctest::Approx(51.0).epsilon(0.03));
    CHECK(objects[0].cy == doctest::Approx(96.0).epsilon(0.03));
    CHECK(objects[0].area < 1000);
}

TEST_CASE("detector: a warm object on a gentle gradient") {
    Scene s;
    for (std::uint32_t y = 0; y < H; y++)
        for (std::uint32_t x = 0; x < W; x++) s.t[std::size_t(y) * W + x] = 20.0f + 4.0f * float(x) / W;
    s.disc(230, 96, 8, 27.0f);
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Animal"), 0.0, false);
    REQUIRE(objects.size() == 1);
    CHECK(objects[0].cx == doctest::Approx(230.0).epsilon(0.02));
}

TEST_CASE("detector: nearly touching warm parts merge, separate ones stay apart") {
    ircam::WarmDetector d;
    Scene close;
    close.disc(100, 96, 6, 34.0f);
    close.disc(114, 96, 6, 34.0f);  // a one-pixel gap
    CHECK(d.detect(close.t, W, H, preset("Human"), 0.0, false).size() == 1);
    Scene apart;
    apart.disc(100, 96, 6, 34.0f);
    apart.disc(160, 96, 6, 34.0f);
    CHECK(d.detect(apart.t, W, H, preset("Human"), 0.0, false).size() == 2);
}

TEST_CASE("detector: the presets") {
    const auto& p = ircam::warmPresets();
    REQUIRE(p.size() == 7);
    CHECK(std::string(p[0].name) == "Any");
    CHECK(std::string(p[ircam::kCustomPreset].name) == "Custom");
    CHECK(ircam::kCustomPreset == 6);
}

namespace {

// The real P2's optics: edges spread over about a dozen pixels (seen on the owner's recordings, 2026-12-12).
void soften(Scene& s, int radius, int passes) {
    std::vector<float> out(s.t.size());
    for (int p = 0; p < passes; p++) {
        for (int y = 0; y < int(H); y++)
            for (int x = 0; x < int(W); x++) {
                double sum = 0;
                int n = 0;
                for (int dy = -radius; dy <= radius; dy++)
                    for (int dx = -radius; dx <= radius; dx++) {
                        const int xx = std::clamp(x + dx, 0, int(W) - 1), yy = std::clamp(y + dy, 0, int(H) - 1);
                        sum += s.t[std::size_t(yy) * W + std::size_t(xx)];
                        n++;
                    }
                out[std::size_t(y) * W + std::size_t(x)] = float(sum / n);
            }
        s.t.swap(out);
    }
}

}  // namespace

TEST_CASE("detector: a soft-edged person is found, as one object") {
    Scene s = person();
    soften(s, 3, 3);
    for (const char* name : {"Any", "Human"}) {
        CAPTURE(name);
        ircam::WarmDetector d;
        const auto objects = d.detect(s.t, W, H, preset(name), 0.0, false);
        REQUIRE(objects.size() == 1);
        CHECK(objects[0].x <= 87);
        CHECK(objects[0].x + objects[0].w >= 169);
    }
}

TEST_CASE("detector: a person filling half the frame") {
    Scene s(20.0f);
    for (std::uint32_t y = 64; y < H; y++)
        for (std::uint32_t x = 50; x < 206; x++) s.t[std::size_t(y) * W + x] = 26.0f + s.noise(s.rng);  // clothes
    s.disc(128, 40, 26, 32.0f);  // a face, the room above it
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Human"), 0.0, false);
    REQUIRE(objects.size() == 1);
    CHECK(objects[0].area > 20000);  // the whole person, not only the face
}

namespace {

// A clothed person standing very close: clothes over the full height between x0 and x1, a face and two bare arms.
Scene closePerson(int x0, int x1) {
    Scene s(22.0f);
    for (int y = 0; y < int(H); y++)
        for (int x = x0; x < x1; x++) s.t[std::size_t(y) * W + std::size_t(x)] = 26.0f + s.noise(s.rng);
    s.disc((x0 + x1) / 2.0, 30, 22, 31.0f);
    for (int y = 60; y < 170; y++)
        for (int x = 0; x < 14; x++) {
            s.t[std::size_t(y) * W + std::size_t(x0 + x)] = 31.0f + s.noise(s.rng);
            s.t[std::size_t(y) * W + std::size_t(x1 - 1 - x)] = 31.0f + s.noise(s.rng);
        }
    soften(s, 3, 2);
    return s;
}

}  // namespace

TEST_CASE("detector: a person filling most of the frame is still one object") {
    // Up to about 70 %: beyond it the room estimate (30th percentile) falls on the clothes (a known limit, ADR-022).
    for (int fill : {63, 68}) {
        const int width = int(W) * fill / 100, x0 = (int(W) - width) / 2;
        for (const char* name : {"Any", "Human"}) {
            CAPTURE(fill);
            CAPTURE(name);
            Scene s = closePerson(x0, x0 + width);
            ircam::WarmDetector d;
            const auto objects = d.detect(s.t, W, H, preset(name), 0.0, false);
            REQUIRE(objects.size() == 1);
            CHECK(objects[0].area > int(W * H) / 2);
        }
    }
}

TEST_CASE("detector: a person in front of a warm wall, with the default preset") {
    // A 25 degC wall over the left 44 % of a 21 degC room; a person (27 degC clothes, 31 degC face and hands) on it.
    Scene s(21.0f);
    for (std::uint32_t y = 0; y < H; y++)
        for (std::uint32_t x = 0; x < 113; x++) s.t[std::size_t(y) * W + x] = 25.0f + s.noise(s.rng);
    for (std::uint32_t y = 50; y < H; y++)
        for (std::uint32_t x = 35; x < 80; x++) s.t[std::size_t(y) * W + x] = 27.0f + s.noise(s.rng);
    s.disc(57, 38, 12, 31.0f);
    s.disc(30, 120, 6, 31.0f);
    s.disc(85, 120, 6, 31.0f);
    soften(s, 2, 2);
    for (const char* name : {"Any", "Human"}) {
        CAPTURE(name);
        ircam::WarmDetector d;
        const auto objects = d.detect(s.t, W, H, preset(name), 0.0, false);
        REQUIRE(objects.size() == 1);
        CHECK(objects[0].x >= 15);             // not the wall's edge
        CHECK(objects[0].x + objects[0].w <= 100);
        CHECK(objects[0].area < 12000);        // the person, not the 21700-px wall
    }
}

// Owner, 2026-12-15: the dot pointed at a shoulder (the middle of the whole body) and the tile barely zoomed. Each
// object now also reports its hot core (the hottest connected part, holding the most heat near its peak) and an aim
// point at the core's middle.
TEST_CASE("detector: the aim is the hot core, a face rather than the middle of the body") {
    Scene s(22.0f);
    auto rect = [&](int x0, int y0, int w, int h, float level) {
        for (int y = y0; y < y0 + h; y++)
            for (int x = x0; x < x0 + w; x++) s.t[std::size_t(y) * W + std::size_t(x)] = level + s.noise(s.rng);
    };
    rect(60, 70, 130, 122, 27.0f);  // clothes, to the bottom of the frame
    rect(48, 90, 12, 70, 31.0f);    // arms, cooler than the face
    rect(190, 90, 12, 70, 31.0f);
    s.disc(125, 54, 18, 34.0f);     // the face, the hottest, touching the clothes
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Any"), 0.0, false);
    REQUIRE(objects.size() == 1);
    const auto& o = objects[0];
    CHECK(o.cy > 70);                  // the centroid lies in the body
    CHECK(std::abs(o.ax - 125) < 3);   // the aim on the face
    CHECK(std::abs(o.ay - 54) < 3);
    CHECK(o.kx >= 105);                // the core is the face alone
    CHECK(o.kx + o.kw <= 146);
    CHECK(o.ky >= 34);
    CHECK(o.ky + o.kh <= 75);
    CHECK(o.kw * o.kh < o.w * o.h / 4);
}

TEST_CASE("detector: a small uniform blob aims at its middle, its core the blob") {
    Scene s;
    s.disc(80, 120, 6, 34.0f);
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Any"), 0.0, false);
    REQUIRE(objects.size() == 1);
    CHECK(std::abs(objects[0].ax - 80) < 1.5);
    CHECK(std::abs(objects[0].ay - 120) < 1.5);
    CHECK(objects[0].kw >= 8);
    CHECK(objects[0].kh >= 8);
}

TEST_CASE("detector: the core with the most heat wins over a lone hottest pixel") {
    Scene s;
    s.disc(80, 100, 12, 33.0f);       // a face
    s.t[std::size_t(100) * W + 160] = 34.0f;  // a hot speck in the same object's clothes
    for (std::uint32_t y = 90; y < 110; y++)
        for (std::uint32_t x = 92; x < 170; x++)
            if (s.t[std::size_t(y) * W + x] < 25.0f) s.t[std::size_t(y) * W + x] = 26.0f + s.noise(s.rng);
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Any"), 0.0, false);
    REQUIRE(objects.size() == 1);
    CHECK(std::abs(objects[0].ax - 80) < 3);
    CHECK(std::abs(objects[0].ay - 100) < 3);
}

TEST_CASE("detector: an object's hot cores come hottest first, up to three") {
    Scene s(22.0f);
    for (std::uint32_t y = 80; y < 150; y++)
        for (std::uint32_t x = 40; x < 220; x++) s.t[std::size_t(y) * W + x] = 27.0f + s.noise(s.rng);  // one body
    s.disc(70, 100, 12, 34.0f);
    s.disc(180, 100, 8, 34.0f);
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Any"), 0.0, false);
    REQUIRE(objects.size() == 1);
    const auto& o = objects[0];
    REQUIRE(o.coreCount == 2);
    CHECK(o.cores[0].heat > o.cores[1].heat);
    CHECK(std::abs(o.cores[0].ax - 70) < 2);  // the bigger face first
    CHECK(std::abs(o.cores[1].ax - 180) < 2);
    CHECK(o.ax == o.cores[0].ax);
}

// Deferred review minor (2026-12-15): the detector's visit marks only ever count up; at the int limit they start
// over (the arrays cleared) instead of overflowing, and detection is unchanged.
TEST_CASE("detector: the visit marks start over at the limit") {
    Scene s;
    s.disc(60, 60, 6, 34.0f);
    s.disc(180, 120, 8, 33.0f);
    ircam::WarmDetector fresh, old;
    const auto want = fresh.detect(s.t, W, H, preset("Any"), 0.0, false);
    old.detect(s.t, W, H, preset("Any"), 0.0, false);  // sized for this frame
    old.primeMarksForTest(std::numeric_limits<int>::max() - 1);
    for (int k = 0; k < 3; k++) {
        const auto got = old.detect(s.t, W, H, preset("Any"), 0.0, false);
        REQUIRE(got.size() == want.size());
        for (std::size_t i = 0; i < got.size(); i++) {
            CHECK(got[i].area == want[i].area);
            CHECK(got[i].ax == doctest::Approx(want[i].ax));
        }
    }
    CHECK(old.smallestMarkForTest() > 0);
}

// Owner, 2026-12-15: tracking "wants to point to things that are irrelevant". A recording of the owner's arm showed a
// second target beside it: the faintly warm band next to it (21.4 against the arm's 27 degC). A target much less warm
// (under kHaloShare of the warmth) right beside a warmer one (within half its size) is that one's halo: warmed air, a
// warmed cushion, a reflection. It is not reported; a weak target on its own, or two alike side by side, still are.
TEST_CASE("detector: a faint halo beside a warm target is not a target of its own") {
    Scene s(19.5f);
    s.disc(200, 110, 22, 27.0f);  // an arm
    for (std::uint32_t y = 90; y < 170; y++)
        for (std::uint32_t x = 150; x < 168; x++) s.t[std::size_t(y) * W + x] = 21.4f + s.noise(s.rng);  // the band beside it
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Any"), 0.0, false);
    REQUIRE(objects.size() == 2);  // reported, so a track already following it keeps it (review), but flagged
    for (const auto& o : objects) CHECK(o.halo == (std::abs(o.cx - 200) > 10));
}

TEST_CASE("detector: a halo is right beside: a faint thing well away from a close person's big box is not one") {
    Scene s(19.5f);
    for (std::uint32_t y = 0; y < H; y++)
        for (std::uint32_t x = 0; x < 120; x++) s.t[std::size_t(y) * W + x] = 30.0f + s.noise(s.rng);  // a person, close
    s.disc(180, 100, 6, 21.5f);  // something faint, 54 px from the person's box
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Any"), 0.0, false);
    REQUIRE(objects.size() == 2);
    for (const auto& o : objects) CHECK_FALSE(o.halo);
}

TEST_CASE("detector: Electronics has no halos (a cool chip beside a hot regulator is what is inspected)") {
    Scene s(19.5f);
    s.disc(120, 100, 8, 45.0f);  // a regulator
    s.disc(145, 100, 6, 25.0f);  // a chip beside it
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Electronics"), 0.0, false);
    REQUIRE(objects.size() == 2);
    for (const auto& o : objects) CHECK_FALSE(o.halo);
    const auto any = d.detect(s.t, W, H, preset("Any"), 0.0, false);
    CHECK(std::count_if(any.begin(), any.end(), [](const ircam::WarmObject& o) { return o.halo; }) == 1);
}

TEST_CASE("detector: a faint target on its own, and two alike side by side, are kept") {
    Scene s(19.5f);
    s.disc(40, 40, 8, 21.5f);    // faint, far from anything
    s.disc(170, 120, 14, 30.0f); // two alike, side by side
    s.disc(215, 120, 14, 29.0f);
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Any"), 0.0, false);
    REQUIRE(objects.size() == 3);
    for (const auto& o : objects) CHECK_FALSE(o.halo);
}

// Camera motion compensation (2026-12-16): a panning camera made every warm thing "moving".
TEST_CASE("detector: panning past still things moves none of them, a walker among them moves") {
    ircam::WarmDetector d;
    ircam::CameraMotion camera;
    int movedStill = 0, movedWalker = 0, frames = 0, panning = 0;
    double ox = 0;
    for (int k = 0; k < 40; k++) {
        ox += 3.0;
        Scene s;
        for (int i = 0; i < 16; i++) s.disc(20 + 30 * i - ox, 30 + 35 * (i % 4), 9, 26.0f + float(i % 3));
        s.disc(60 + 2.5 * k, 182, 7, 33.0f);  // walks with the camera, faster than it: over the scene 5.5 pixels a frame
        const auto motion = camera.update(s.t, W, H);
        const auto objects = d.detect(s.t, W, H, preset("Any"), 0.0, true, motion);
        if (k < 10) continue;
        panning += motion.camera;
        frames++;
        for (const auto& o : objects) {
            if (o.peak > 32.0) movedWalker += o.moving;
            else movedStill += o.moving;
        }
    }
    CHECK(panning >= frames * 9 / 10);
    CHECK(movedStill <= frames / 10);
    CHECK(movedWalker >= frames * 9 / 10);
}

// Seen on the owner's recording (2026-12-16): a body cut off by the frame's edges gave no object, or a middle piece of it.
TEST_CASE("detector: a warm body cut off by three of the frame's edges is one whole object") {
    for (int from : {150, 200, 235}) {
        CAPTURE(from);
        Scene s(20.3f);
        for (std::uint32_t y = 0; y < H; y++)
            for (std::uint32_t x = 0; x < W; x++) {
                const double edge = from + 18.0 * std::sin(y / 40.0);
                if (x > edge) s.t[std::size_t(y) * W + x] = 24.5f + float(1.2 * std::sin(x / 14.0) * std::cos(y / 17.0)) + s.noise(s.rng);
            }
        soften(s, 2, 2);
        ircam::WarmDetector d;
        const auto objects = d.detect(s.t, W, H, preset("Any"), 0.0, false);
        REQUIRE(objects.size() == 1);
        CHECK(objects[0].y == 0);
        CHECK(objects[0].h == int(H));
        CHECK(objects[0].x + objects[0].w == int(W));
    }
}

TEST_CASE("detector: a room with something cold in it is not an object, a person in it is") {
    Scene s(20.5f);
    s.disc(90, 150, 22, 18.0f);  // a cold window, a drink
    ircam::WarmDetector d;
    CHECK(d.detect(s.t, W, H, preset("Any"), 0.0, false).empty());
    Scene big(20.5f);
    for (std::uint32_t y = 0; y < 100; y++)
        for (std::uint32_t x = 40; x < 190; x++) big.t[std::size_t(y) * W + x] = 18.5f + big.noise(big.rng);  // 30 % of it
    big.disc(215, 130, 24, 31.0f);  // a person
    const auto objects = d.detect(big.t, W, H, preset("Any"), 0.0, false);
    REQUIRE(objects.size() == 1);
    CHECK(objects[0].cx == doctest::Approx(215.0).epsilon(0.03));
    CHECK(objects[0].w < 60);
}

TEST_CASE("detector: a face filling the frame is one object") {
    Scene s(18.0f);
    for (std::uint32_t y = 0; y < H; y++)
        for (std::uint32_t x = 0; x < W; x++)
            if (std::hypot((x - 100.0) / 100.0, (y - 105.0) / 125.0) < 1.0) s.t[std::size_t(y) * W + x] = 30.0f + s.noise(s.rng);
    for (std::uint32_t y = 0; y < 50; y++)
        for (std::uint32_t x = 20; x < 170; x++) s.t[std::size_t(y) * W + x] = 24.0f + s.noise(s.rng);  // glasses
    soften(s, 2, 2);
    ircam::WarmDetector d;
    const auto objects = d.detect(s.t, W, H, preset("Any"), 0.0, false);
    REQUIRE(objects.size() == 1);
    CHECK(objects[0].w > 180);
    CHECK(objects[0].h > 180);
}

TEST_CASE("detector: a damaged frame gives nothing") {
    Scene s;
    s.disc(60, 60, 8, 34.0f);
    s.t[500] = std::numeric_limits<float>::quiet_NaN();
    ircam::WarmDetector d;
    CHECK(d.detect(s.t, W, H, preset("Any"), 0.0, false).empty());
}

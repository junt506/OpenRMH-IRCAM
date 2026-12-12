// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Clear view: the display field cleaned of noise without losing edges or smearing motion (design 2026-12-12 Part C).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

#include "doctest.h"

#include "ircam/clear_view.h"

namespace {

struct Noise {
    std::mt19937 rng{20261212};
    std::normal_distribution<double> n{0.0, 1.0};
    std::uint16_t operator()(double level, double sigma) {
        const double v = level + sigma * n(rng);
        return static_cast<std::uint16_t>(std::lround(std::clamp(v, 0.0, 16383.0)));
    }
};

double mean(const std::vector<std::uint16_t>& f, std::uint32_t w, std::uint32_t x0, std::uint32_t x1, std::uint32_t y0, std::uint32_t y1) {
    double s = 0;
    int n = 0;
    for (std::uint32_t y = y0; y < y1; y++)
        for (std::uint32_t x = x0; x < x1; x++, n++) s += f[std::size_t(y) * w + x];
    return s / n;
}

double stddev(const std::vector<std::uint16_t>& f, std::uint32_t w, std::uint32_t x0, std::uint32_t x1, std::uint32_t y0, std::uint32_t y1) {
    const double m = mean(f, w, x0, x1, y0, y1);
    double s = 0;
    int n = 0;
    for (std::uint32_t y = y0; y < y1; y++)
        for (std::uint32_t x = x0; x < x1; x++, n++) s += (f[std::size_t(y) * w + x] - m) * (f[std::size_t(y) * w + x] - m);
    return std::sqrt(s / n);
}

}  // namespace

TEST_CASE("clear view: a flat noisy field is cleaned and keeps its level") {
    const std::uint32_t W = 128, H = 96;
    ircam::ClearView cv;
    Noise noise;
    std::vector<std::uint16_t> f(std::size_t(W) * H);
    for (int frame = 0; frame < 12; frame++) {
        for (auto& v : f) v = noise(8000, 200);
        cv.apply(f, W, H);
    }
    const double sd = stddev(f, W, 8, W - 8, 8, H - 8);
    CHECK(sd <= 200.0 / 3.0);
    CHECK(std::abs(mean(f, W, 8, W - 8, 8, H - 8) - 8000.0) <= 164.0);
    CHECK(cv.noiseSigma() > 100.0);
    CHECK(cv.noiseSigma() < 300.0);
}

TEST_CASE("clear view: a temperature step keeps its edge") {
    const std::uint32_t W = 128, H = 96;
    ircam::ClearView cv;
    Noise noise;
    std::vector<std::uint16_t> f(std::size_t(W) * H);
    for (int frame = 0; frame < 12; frame++) {
        for (std::uint32_t y = 0; y < H; y++)
            for (std::uint32_t x = 0; x < W; x++) f[std::size_t(y) * W + x] = noise(x < 64 ? 6000 : 10000, 100);
        cv.apply(f, W, H);
    }
    CHECK(mean(f, W, 66, 70, 8, H - 8) - mean(f, W, 58, 62, 8, H - 8) >= 0.9 * 4000);
    // 10-90 % rise along the middle row (averaged over a few rows against the remaining noise).
    std::vector<double> row(W);
    for (std::uint32_t x = 0; x < W; x++) row[x] = mean(f, W, x, x + 1, H / 2 - 2, H / 2 + 3);
    const double lo = 6000 + 0.1 * 4000, hi = 6000 + 0.9 * 4000;
    int first = -1, last = -1;
    for (int x = 40; x < 90; x++) {
        if (first < 0 && row[std::size_t(x)] > lo) first = x;
        if (last < 0 && row[std::size_t(x)] > hi) last = x;
    }
    REQUIRE(first >= 0);
    REQUIRE(last >= 0);
    CHECK(last - first <= 3);
}

TEST_CASE("clear view: a moving disc leaves no trail") {
    const std::uint32_t W = 128, H = 96;
    ircam::ClearView cv;
    Noise noise;
    std::vector<std::uint16_t> f(std::size_t(W) * H);
    auto inDisc = [](int x, int y, int cx, int cy) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= 36; };
    for (int frame = 0; frame < 10; frame++) {
        const int cx = 20 + 5 * frame, cy = 48;
        for (std::uint32_t y = 0; y < H; y++)
            for (std::uint32_t x = 0; x < W; x++) f[std::size_t(y) * W + x] = noise(inDisc(int(x), int(y), cx, cy) ? 12000 : 6000, 100);
        cv.apply(f, W, H);
    }
    // Where the disc was two frames ago and is not now: background again.
    const int now = 20 + 5 * 9, before = 20 + 5 * 7;
    int checked = 0;
    for (int y = 0; y < int(H); y++)
        for (int x = 0; x < int(W); x++)
            if (inDisc(x, y, before, 48) && !inDisc(x, y, now, 48)) {
                // Not right at the current disc's edge (the spatial filter's reach there is the disc itself).
                bool nearNow = false;
                for (int dy = -2; dy <= 2 && !nearNow; dy++)
                    for (int dx = -2; dx <= 2 && !nearNow; dx++) nearNow = inDisc(x + dx, y + dy, now, 48);
                if (nearNow) continue;
                checked++;
                CHECK(std::abs(int(f[std::size_t(y) * W + x]) - 6000) <= 400);
            }
    CHECK(checked > 10);
}

TEST_CASE("clear view: extreme inputs are safe") {
    ircam::ClearView cv;
    std::vector<std::uint16_t> uniform(64 * 48, 5000);
    for (int i = 0; i < 3; i++) cv.apply(uniform, 64, 48);
    for (auto v : uniform) CHECK(v == 5000);
    std::mt19937 rng(7);
    std::uniform_int_distribution<int> any(0, 16383);
    std::vector<std::uint16_t> wild(64 * 48);
    for (int i = 0; i < 3; i++) {
        for (auto& v : wild) v = static_cast<std::uint16_t>(any(rng));
        cv.apply(wild, 64, 48);
        for (auto v : wild) CHECK(v <= 16383);
    }
    std::vector<std::uint16_t> one(1, 1234), three(9, 4321);
    cv.apply(one, 1, 1);
    cv.apply(three, 3, 3);
    CHECK(one[0] == 1234);
    // A size change starts over: the new frame alone decides.
    std::vector<std::uint16_t> fresh(32 * 24, 9000);
    cv.apply(fresh, 32, 24);
    for (auto v : fresh) CHECK(v == 9000);
}

TEST_CASE("clear view: raw values toggling by a quantisation step are averaged") {
    // The P2's raw values move in steps of 4; in a still, low-contrast scene many pixels toggle by one step.
    const std::uint32_t W = 128, H = 96;
    ircam::ClearView cv;
    std::mt19937 rng(9);
    std::bernoulli_distribution toggle(0.35);
    std::vector<std::uint16_t> base(std::size_t(W) * H), f(base.size());
    for (std::uint32_t y = 0; y < H; y++)
        for (std::uint32_t x = 0; x < W; x++) base[std::size_t(y) * W + x] = static_cast<std::uint16_t>(18500 + 4 * ((x / 16 + y / 16) % 4));
    std::vector<std::vector<std::uint16_t>> in, out;
    for (int frame = 0; frame < 20; frame++) {
        for (std::size_t i = 0; i < f.size(); i++) f[i] = static_cast<std::uint16_t>(base[i] + (toggle(rng) ? 4 : 0));
        in.push_back(f);
        cv.apply(f, W, H, 65535);
        out.push_back(f);
    }
    auto flicker = [&](const std::vector<std::vector<std::uint16_t>>& v) {
        double s = 0;
        int n = 0;
        for (std::size_t k = 12; k < v.size(); k++)
            for (std::size_t i = 0; i < v[k].size(); i++, n++) s += std::abs(double(v[k][i]) - double(v[k - 1][i]));
        return s / n;
    };
    CHECK(flicker(out) * 2.5 <= flicker(in));
}

TEST_CASE("clear view: a moving camera does not read as noise") {
    const std::uint32_t W = 128, H = 96;
    ircam::ClearView cv;
    std::vector<std::uint16_t> f(std::size_t(W) * H);
    auto scene = [&](int shift) {
        for (std::uint32_t y = 0; y < H; y++)
            for (std::uint32_t x = 0; x < W; x++)
                f[std::size_t(y) * W + x] = static_cast<std::uint16_t>(18500 + 40 * (((int(x) + shift) / 8 + int(y) / 8) % 5));
    };
    scene(0);
    cv.apply(f, W, H, 65535);
    const double still = cv.noiseSigma();
    for (int k = 1; k <= 10; k++) {  // the whole picture pans 3 px a frame
        scene(3 * k);
        const auto expected = f;
        cv.apply(f, W, H, 65535);
        double err = 0;
        for (std::size_t i = 0; i < f.size(); i++) err += std::abs(double(f[i]) - double(expected[i]));
        CHECK(err / double(f.size()) < 15.0);  // follows the pan: no smear
    }
    CHECK(cv.noiseSigma() <= std::max(3.0 * still, 10.0));
}

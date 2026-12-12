// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Balanced contrast: plateau histogram equalisation of the raw frame into the 14-bit display field.
#include <algorithm>
#include <cstdint>
#include <random>
#include <vector>

#include "doctest.h"

#include "ircam/plateau_equalization.h"

TEST_CASE("plateau: monotonic and full range") {
    std::mt19937 rng(3);
    std::uniform_int_distribution<int> any(17000, 21000);
    std::vector<std::uint16_t> raw(4096), out(4096);
    for (auto& v : raw) v = static_cast<std::uint16_t>(any(rng));
    const auto [lo, hi] = std::minmax_element(raw.begin(), raw.end());
    ircam::plateauEqualize(raw.data(), std::uint32_t(raw.size()), *lo, *hi, 4.0, out.data());
    std::vector<std::size_t> order(raw.size());
    for (std::size_t i = 0; i < order.size(); i++) order[i] = i;
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return raw[a] < raw[b]; });
    for (std::size_t i = 1; i < order.size(); i++) CHECK(out[order[i]] >= out[order[i - 1]]);
    CHECK(*std::min_element(out.begin(), out.end()) <= 100);
    CHECK(*std::max_element(out.begin(), out.end()) == 16383);
}

TEST_CASE("plateau: a bimodal scene spreads both modes") {
    std::mt19937 rng(4);
    std::normal_distribution<double> a(18000, 20), b(20500, 20);
    std::vector<std::uint16_t> raw(4000), out(4000);
    for (std::size_t i = 0; i < raw.size(); i++) raw[i] = static_cast<std::uint16_t>(i % 2 ? a(rng) : b(rng));
    const auto [lo, hi] = std::minmax_element(raw.begin(), raw.end());
    ircam::plateauEqualize(raw.data(), std::uint32_t(raw.size()), *lo, *hi, 4.0, out.data());
    std::uint16_t aMin = 16383, aMax = 0, bMin = 16383, bMax = 0;
    for (std::size_t i = 0; i < raw.size(); i++) {
        if (i % 2) aMin = std::min(aMin, out[i]), aMax = std::max(aMax, out[i]);
        else bMin = std::min(bMin, out[i]), bMax = std::max(bMax, out[i]);
    }
    CHECK(aMax - aMin >= 0.25 * 16383);  // a linear map gives each mode about 3 % of the range
    CHECK(bMax - bMin >= 0.25 * 16383);
}

TEST_CASE("plateau: a nearly uniform scene is safe") {
    std::vector<std::uint16_t> raw(1000, 19000), out(1000);
    raw[5] = 19001;
    ircam::plateauEqualize(raw.data(), std::uint32_t(raw.size()), 19000, 19001, 4.0, out.data());
    for (auto v : out) CHECK(v <= 16383);
    CHECK(out[5] >= out[0]);
    std::vector<std::uint16_t> flat(100, 19000), flatOut(100);
    ircam::plateauEqualize(flat.data(), 100, 19000, 19000, 4.0, flatOut.data());  // no range at all
    for (auto v : flatOut) CHECK(v <= 16383);
}

TEST_CASE("plateau: the levels always increase, even with all the mass in one bin") {
    std::vector<std::uint16_t> raw(500, 19000), out(500);
    std::array<std::uint16_t, ircam::kPlateauLevels> levels{};
    // The range says 18990..19010 (stale metadata) but every value sits in one bin.
    ircam::plateauEqualize(raw.data(), 500, 18990, 19010, 4.0, out.data(), &levels);
    for (std::size_t i = 1; i < levels.size(); i++) CHECK(levels[i] >= levels[i - 1]);
    for (auto v : out) CHECK(v <= 16383);
}

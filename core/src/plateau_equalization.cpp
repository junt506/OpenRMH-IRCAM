// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/plateau_equalization.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ircam {

void plateauEqualize(const std::uint16_t* raw, std::uint32_t count, std::uint16_t rawMin, std::uint16_t rawMax,
                     double plateauFraction, std::uint16_t* out14, std::array<std::uint16_t, kPlateauLevels>* rawAtLevels) {
    constexpr int kBins = 1024;
    constexpr double kTop = 16383.0;
    if (count == 0) return;
    if (rawMax <= rawMin) {  // no range at all: one level, mid-palette
        std::fill(out14, out14 + count, std::uint16_t(8192));
        if (rawAtLevels) rawAtLevels->fill(rawMin);
        return;
    }
    const std::int64_t range = std::int64_t(rawMax) - rawMin;
    auto binOf = [&](std::uint16_t v) {
        const std::int64_t d = std::clamp<std::int64_t>(std::int64_t(v) - rawMin, 0, range);
        return int(d * (kBins - 1) / range);
    };
    std::vector<double> hist(kBins, 0.0);
    for (std::uint32_t i = 0; i < count; i++) hist[std::size_t(binOf(raw[i]))] += 1.0;
    const double plateau = std::max(1.0, plateauFraction * double(count) / kBins);
    std::vector<double> cdf(kBins, 0.0);
    double sum = 0.0;
    int first = -1;
    for (int b = 0; b < kBins; b++) {
        const double c = std::min(hist[std::size_t(b)], plateau);
        if (first < 0 && c > 0.0) first = b;
        sum += c;
        cdf[std::size_t(b)] = sum;
    }
    const double c0 = cdf[std::size_t(first)], span = sum - c0;
    std::vector<std::uint16_t> map(kBins);
    for (int b = 0; b < kBins; b++) {
        const double v = span > 0.0 ? kTop * (cdf[std::size_t(b)] - c0) / span : kTop / 2.0;
        map[std::size_t(b)] = static_cast<std::uint16_t>(std::lround(std::clamp(v, 0.0, kTop)));
    }
    for (std::uint32_t i = 0; i < count; i++) out14[i] = map[std::size_t(binOf(raw[i]))];
    if (rawAtLevels && span <= 0.0) {  // every value in one bin: one level, at that bin
        rawAtLevels->fill(static_cast<std::uint16_t>(rawMin + std::int64_t(first) * range / (kBins - 1)));
    } else if (rawAtLevels) {
        for (int l = 0; l < kPlateauLevels; l++) {
            const double target = kTop * l / (kPlateauLevels - 1);
            int b = 0;
            while (b < kBins - 1 && map[std::size_t(b)] < target) b++;
            if (l == kPlateauLevels - 1) {  // the top level: the hottest occupied bin
                b = kBins - 1;
                while (b > 0 && hist[std::size_t(b)] == 0.0) b--;
            } else if (l == 0) {
                b = first;
            }
            (*rawAtLevels)[std::size_t(l)] = static_cast<std::uint16_t>(rawMin + std::int64_t(b) * range / (kBins - 1));
        }
    }
}

}  // namespace ircam

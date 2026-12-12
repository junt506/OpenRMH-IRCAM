// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Balanced contrast (design 2026-12-12 Part C): plateau histogram equalisation of a raw frame into the 14-bit display
// field, so the palette is spread by how common each temperature is (as phone apps show a flat scene). The histogram
// of [rawMin, rawMax] in 1024 bins is clipped at plateauFraction x count / bins, then its cumulative sum is scaled to
// 0..16383; the mapping is monotonic. Display only.
#pragma once

#include <array>
#include <cstdint>

namespace ircam {

constexpr int kPlateauLevels = 17;  // the raw values at the display levels 0, 1/16 .. 1 (for relabelling the tape)

void plateauEqualize(const std::uint16_t* raw, std::uint32_t count, std::uint16_t rawMin, std::uint16_t rawMax,
                     double plateauFraction, std::uint16_t* out14,
                     std::array<std::uint16_t, kPlateauLevels>* rawAtLevels = nullptr);

}  // namespace ircam

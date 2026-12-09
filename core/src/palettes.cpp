// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Compiles the author's palette header verbatim (ADR-005) and indexes it the way
// RMH_Application_ColorBarAndPalette.cpp does: _ColorPaletteIndex_<Name> -> RMH_CustomPalette_<Name>.
// tests/port/check_palette_mapping.py verifies that mapping against the legacy switch statement.

#include "ircam/palettes.h"

#include <string>
#include <vector>

#include <RMH_CustomColorPalette_Resources.h>

namespace ircam {
namespace {

#define IRCAM_PALETTES(X)                                                                                  \
    X(Parula) X(Turbo) X(Jet) X(HSV) X(Hot) X(Cool) X(Spring) X(Summer) X(Autumn) X(Winter) X(Gray) X(Bone)  \
    X(Copper) X(Pink) X(DarkHot) X(ColdSpot) X(ColdHotSpot) X(BlackRed) X(Inferno) X(Magma) X(Plasma)       \
    X(Lava) X(LavaHT) X(InfiRay) X(BowHC) X(RainHC) X(RainHT) X(Iron) X(Viridis) X(Tesla) X(Helix) X(Grey10) \
    X(GreyRed) X(Iron10) X(Medical1) X(Medical2) X(MidGrey) X(Prism) X(Rain) X(Rain10) X(DarkRed) X(Lambda)  \
    X(InfernoEX) X(IsoRainBow1) X(IsoRainBow2) X(IsoTropic) X(UAVFlying) X(SpectrumHot) X(Epsilon)           \
    X(EmissivityMap) X(AllWhite) X(AllBlack)

struct Entry {
    std::string_view name;
    int legacyIndex;
    const unsigned short (*table)[kPaletteEntries];
};

#define IRCAM_PALETTE_ENTRY(N) Entry{#N, _ColorPaletteIndex_##N, RMH_CustomPalette_##N},
const Entry kEntries[] = {IRCAM_PALETTES(IRCAM_PALETTE_ENTRY)};
#undef IRCAM_PALETTE_ENTRY

static_assert(sizeof(kEntries) / sizeof(kEntries[0]) == kPaletteCount, "palette count changed");
static_assert(sizeof(unsigned short) == sizeof(std::uint16_t));
static_assert(_ColorPaletteIndex_IsoRainBow2 == kDefaultLivePalette && _ColorPaletteIndex_Gray == kDefaultDualPalette);

}  // namespace

PaletteView palette(int index) noexcept {
    if (index < 0 || index >= kPaletteCount) return {};
    const Entry& e = kEntries[index];
    if (e.legacyIndex != index) return {};  // guarded by tests; never expected
    return {e.name, reinterpret_cast<const std::uint16_t*>(e.table[0]), reinterpret_cast<const std::uint16_t*>(e.table[1]),
            reinterpret_cast<const std::uint16_t*>(e.table[2])};
}

std::optional<int> paletteIndexByName(std::string_view name) noexcept {
    for (const Entry& e : kEntries)
        if (e.name == name) return e.legacyIndex;
    return std::nullopt;
}

}  // namespace ircam

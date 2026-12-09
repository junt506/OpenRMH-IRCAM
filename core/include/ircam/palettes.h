// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The 52 colour palettes of IRCAM Thermal Viewer (Rune Mark Hansen), served from his tables in
// src/RMH_CustomColorPalette_Resources.h, which stay the source of truth (handover §4 "Palettes").
// Each palette is 16384 entries (14-bit index) of 16-bit R, G and B.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace ircam {

inline constexpr int kPaletteCount = 52;
inline constexpr int kPaletteEntries = 16384;  // _ImageProcessing_ImageResolution_14Bit + 1

// Legacy defaults (src/GlobalObjectsAndVariables.cpp): live view, dual-palette box, colour-bar background.
inline constexpr int kDefaultLivePalette = 44;      // IsoRainBow2
inline constexpr int kDefaultDualPalette = 10;      // Gray
inline constexpr int kDefaultColorBarPalette = 10;  // Gray

struct PaletteView {
    std::string_view name;
    const std::uint16_t* r = nullptr;  // kPaletteEntries values
    const std::uint16_t* g = nullptr;
    const std::uint16_t* b = nullptr;
};

// index is the legacy _ColorPaletteIndex_* value (0..51). Out-of-range indices return an empty view.
PaletteView palette(int index) noexcept;

// Case-sensitive match on the legacy display name ("Parula", "Turbo", ...).
std::optional<int> paletteIndexByName(std::string_view name) noexcept;

}  // namespace ircam

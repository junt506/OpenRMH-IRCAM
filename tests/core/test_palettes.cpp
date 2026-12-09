// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// PAL-01 / PAL-02: all 52 palettes, in legacy order, bit-identical to the author's 14-bit tables.
// The golden digests come from tests/port/palette_digests.py, which parses the header text without a compiler.

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "doctest.h"
#include "ircam/palettes.h"
#include "ircam/sha256.h"

namespace {

std::string digest(const ircam::PaletteView& p) {
    std::vector<std::uint8_t> bytes;
    bytes.reserve(3 * ircam::kPaletteEntries * 2);
    for (const std::uint16_t* channel : {p.r, p.g, p.b})
        for (int i = 0; i < ircam::kPaletteEntries; ++i) {
            bytes.push_back(std::uint8_t(channel[i] & 0xFF));
            bytes.push_back(std::uint8_t(channel[i] >> 8));
        }
    return ircam::sha256Hex(bytes);
}

}  // namespace

TEST_CASE("PAL-01/02: 52 palettes in legacy order, bit-identical to the header tables") {
    std::ifstream in(IRCAM_TEST_DATA_DIR "/palette_sha256.txt");
    REQUIRE(in.good());
    int count = 0;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        int index = -1;
        std::string name, sha;
        row >> index >> name >> sha;
        CAPTURE(name);
        REQUIRE(index == count);
        const ircam::PaletteView p = ircam::palette(index);
        REQUIRE(p.r != nullptr);
        CHECK(p.name == name);
        CHECK(ircam::paletteIndexByName(name) == index);
        CHECK(digest(p) == sha);
        ++count;
    }
    CHECK(count == ircam::kPaletteCount);
}

TEST_CASE("palette lookups reject out-of-range indices and unknown names") {
    CHECK(ircam::palette(-1).r == nullptr);
    CHECK(ircam::palette(ircam::kPaletteCount).r == nullptr);
    CHECK_FALSE(ircam::paletteIndexByName("NoSuchPalette").has_value());
}

TEST_CASE("legacy default palettes") {
    CHECK(ircam::palette(ircam::kDefaultLivePalette).name == "IsoRainBow2");
    CHECK(ircam::palette(ircam::kDefaultDualPalette).name == "Gray");
    CHECK(ircam::palette(ircam::kDefaultColorBarPalette).name == "Gray");
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include <cstdint>
#include <vector>

#include "doctest.h"

#include "ircam/subpixel.h"

namespace {

std::vector<std::uint16_t> flat(std::uint32_t w, std::uint32_t h, std::uint16_t v = 1000) {
    return std::vector<std::uint16_t>(std::size_t(w) * h, v);
}

}  // namespace

TEST_CASE("subpixel: symmetric neighbours give the pixel centre") {
    auto img = flat(5, 5);
    img[2 * 5 + 2] = 2000;
    const auto p = ircam::subPixelExtreme(img, 5, 5, 2, 2);
    CHECK(p.x == 2.0);
    CHECK(p.y == 2.0);
}

TEST_CASE("subpixel: a peak between pixels") {
    auto img = flat(5, 5, 100);
    img[2 * 5 + 2] = 200;  // the peak pixel
    img[2 * 5 + 3] = 200;  // its right neighbour as high: the true peak is halfway between
    const auto p = ircam::subPixelExtreme(img, 5, 5, 2, 2);
    CHECK(p.x == doctest::Approx(2.5));
    CHECK(p.y == 2.0);
}

TEST_CASE("subpixel: an asymmetric peak shifts towards the higher neighbour") {
    auto img = flat(5, 5, 100);
    img[2 * 5 + 1] = 150;
    img[2 * 5 + 2] = 200;
    img[2 * 5 + 3] = 100;
    const auto p = ircam::subPixelExtreme(img, 5, 5, 2, 2);
    // d = (a - c) / (2 (a - 2b + c)) with a = 150, b = 200, c = 100: (50) / (2 * -150) = -1/6 -> towards the left.
    CHECK(p.x == doctest::Approx(2.0 - 1.0 / 6.0));
}

TEST_CASE("subpixel: borders never leave the image") {
    auto img = flat(4, 3, 100);
    for (auto [x, y] : {std::pair<std::uint32_t, std::uint32_t>{0, 0}, {3, 0}, {0, 2}, {3, 2}, {0, 1}, {3, 1}}) {
        img.assign(img.size(), 100);
        img[y * 4 + x] = 500;
        const auto p = ircam::subPixelExtreme(img, 4, 3, x, y);
        CHECK(p.x >= 0.0);
        CHECK(p.x <= 3.0);
        CHECK(p.y >= 0.0);
        CHECK(p.y <= 2.0);
        CHECK(p.x == double(x));  // a neighbour is outside: no offset on that axis
    }
}

TEST_CASE("subpixel: minima") {
    auto img = flat(5, 5, 300);
    img[2 * 5 + 2] = 100;
    img[2 * 5 + 3] = 100;
    const auto p = ircam::subPixelExtreme(img, 5, 5, 2, 2);
    CHECK(p.x == doctest::Approx(2.5));
}

TEST_CASE("subpixel: a pixel outside the image is returned as given") {
    const auto img = flat(3, 3);
    const auto p = ircam::subPixelExtreme(img, 3, 3, 7, 9);
    CHECK(p.x == 7.0);
    CHECK(p.y == 9.0);
}

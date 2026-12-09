// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Behaviour of the author's image routines (src/RMH_ImageProcessing_Library.cpp) as ported to core/legacy.
// Two kinds of test:
//   * properties with an independent expected value (a mean, a formula, an impulse response, a known median);
//   * golden SHA-256 digests of every routine's output on fixed pseudo-random frames
//     (tests/core/data/image_processing_sha256.txt), recorded from the verbatim port. They catch any refactor that
//     moves a single output value. Only IEEE-exact arithmetic (+ - * / on float/double, no libm) feeds a digest, so
//     the same digests hold for GCC, Clang and MSVC on x86-64.
// Regenerate the digests (only for an intended change, shown in the same diff): IRCAM_PRINT_GOLDEN=1 ircam_core_tests
// -tc="*golden*" and copy the printed lines.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "doctest.h"
#include <RMH_ImageProcessing_Core.h>
#include <RMH_MathConversions_Core.h>
#include <ircam/sha256.h>

namespace {

constexpr unsigned kW = 256, kH = 192;  // Thermal Master P2 thermal area
constexpr unsigned kN = kW * kH;
constexpr unsigned kPad = 16;  // the author's loops are unrolled by up to 9 elements (defect D17)

// Deterministic generator (64-bit LCG, high bits) so the frames are identical on every platform.
struct Lcg {
    std::uint64_t s;
    explicit Lcg(std::uint64_t seed) : s(seed) {}
    std::uint32_t next() {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<std::uint32_t>(s >> 33);
    }
};

std::vector<unsigned char> frame8(std::uint64_t seed, unsigned n = kN) {
    Lcg r(seed);
    std::vector<unsigned char> v(n + kPad, 0);
    for (unsigned i = 0; i < n; ++i) v[i] = static_cast<unsigned char>(r.next() & 0xFF);
    return v;
}

std::vector<unsigned short> frame14(std::uint64_t seed, unsigned n = kN) {
    Lcg r(seed);
    std::vector<unsigned short> v(n + kPad, 0);
    for (unsigned i = 0; i < n; ++i) v[i] = static_cast<unsigned short>(r.next() & 0x3FFF);
    return v;
}

template <class T>
std::string digest(const std::vector<T>& v, std::size_t count) {
    std::vector<std::uint8_t> bytes;
    bytes.reserve(count * sizeof(T));
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint64_t x = static_cast<std::uint64_t>(v[i]);
        for (std::size_t b = 0; b < sizeof(T); ++b) bytes.push_back(static_cast<std::uint8_t>(x >> (8 * b)));  // little-endian
    }
    return ircam::sha256Hex(bytes);
}

std::string digestDoubles(const std::vector<double>& v, std::size_t count) {
    std::vector<std::uint8_t> bytes(count * sizeof(double));
    std::memcpy(bytes.data(), v.data(), bytes.size());
    return ircam::sha256Hex(bytes);
}

// Synthetic, easily recognisable palette: R = i, G = 16383 - i, B = i / 2.
struct TestPalette {
    unsigned short t[3][16384];
    TestPalette() {
        for (unsigned i = 0; i < 16384; ++i) {
            t[0][i] = static_cast<unsigned short>(i);
            t[1][i] = static_cast<unsigned short>(16383 - i);
            t[2][i] = static_cast<unsigned short>(i / 2);
        }
    }
};

std::map<std::string, std::string> loadGolden() {
    std::map<std::string, std::string> m;
    std::ifstream in(IRCAM_TEST_DATA_DIR "/image_processing_sha256.txt");
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream row(line);
        std::string key, sha;
        row >> key >> sha;
        m[key] = sha;
    }
    return m;
}

}  // namespace

// ------------------------------------------------------------------------------------------------ properties

TEST_CASE("RMH_Math_Round rounds half away from zero, then converts to unsigned") {
    CHECK(RMH_Math_Round(2.49) == 2u);
    CHECK(RMH_Math_Round(2.5) == 3u);
    CHECK(RMH_Math_Round(0.0) == 0u);
    CHECK(RMH_Math_absDouble(-3.25) == 3.25);
    CHECK(RMH_Math_absDouble(3.25) == 3.25);
}

TEST_CASE("CalMeanOfImage16Bit is the exact mean") {
    std::vector<unsigned short> img = {1, 2, 3, 4, 5, 6};
    CHECK(RMH_ImageCalculations_CalMeanOfImage16Bit(img.data(), 3, 2) == 3.5);
}

TEST_CASE("NUC: baseline bytes become little-endian 16-bit values; the map is value minus mean") {
    std::vector<unsigned char> raw = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0xFF, 0x3F, 0x00, 0x00, 0x10, 0x00};
    std::vector<unsigned short> out(6 + kPad, 0);
    RMH_ImageNonUniformityCorrection_ConvertBaselineImageTo16Bit(raw.data(), out.data(), 6, 1);
    CHECK(out[0] == 0x0201);
    CHECK(out[1] == 0x0403);
    CHECK(out[2] == 0x0605);
    CHECK(out[3] == 0x3FFF);
    CHECK(out[4] == 0);
    CHECK(out[5] == 0x0010);

    // 6 x 3 frame, 1 metadata row: the map covers the first 2 rows and is relative to their mean.
    std::vector<unsigned short> base = {10, 20, 30, 40, 50, 60, 999, 999, 999, 999, 999, 999, 7, 7, 7, 7, 7, 7};
    std::vector<double> map(18 + kPad, -1.0);
    const double mean = RMH_ImageNonUniformityCorrection_CalNonUniformityMap(base.data(), 6, 3, 1, map.data());
    CHECK(mean == doctest::Approx((10 + 20 + 30 + 40 + 50 + 60 + 6 * 999) / 12.0));
    CHECK(map[0] == doctest::Approx(10 - mean));
    CHECK(map[11] == doctest::Approx(999 - mean));
    CHECK(map[12] == -1.0);  // metadata row untouched

    RMH_ImageNonUniformityCorrection_ZeroNonUniformityMapArrayData(map.data(), 8, 2);
    CHECK(std::all_of(map.begin(), map.begin() + 16, [](double d) { return d == 0.0; }));
}

TEST_CASE("YUY2 conversions keep the author's channel choice") {
    // ArrangeYUY2ToRGB24: (Y0 U0 Y1 V0) -> B=Y0, G=R=U0 ; B=Y1, G=R=V0
    std::vector<unsigned char> yuy2 = {10, 20, 30, 40};
    std::vector<unsigned char> rgb(6 + kPad, 0);
    RMH_ImageConversion_ArrangeYUY2ToRGB24(yuy2.data(), rgb.data(), 2, 1);
    CHECK(std::vector<unsigned char>(rgb.begin(), rgb.begin() + 6) == std::vector<unsigned char>{20, 20, 10, 40, 40, 30});

    // Grayscale: round(0.2989*b0) + round(0.5870*b1) + round(0.1140*b1) - the second byte is used twice (as written).
    std::vector<unsigned char> two = {100, 200};
    std::vector<unsigned char> g8(1 + kPad, 0), g24(3 + kPad, 0);
    RMH_ImageConversion_ConvertYUY2ToGrayscaleRGB8(two.data(), g8.data(), 1, 1);
    RMH_ImageConversion_ConvertYUY2ToGrayscaleRGB24(two.data(), g24.data(), 1, 1);
    const unsigned expect = 30u + 117u + 23u;  // round(29.89) + round(117.4) + round(22.8)
    CHECK(g8[0] == expect);
    CHECK(g24[0] == expect);
    CHECK(g24[1] == expect);
    CHECK(g24[2] == expect);

    // RGB24 (stored B,G,R) -> gray
    std::vector<unsigned char> bgr = {50, 100, 200};
    std::vector<unsigned char> gg(3 + kPad, 0);
    RMH_ImageConversion_ConvertRGB24ToGrayscaleRGB24(bgr.data(), gg.data(), 1, 1);
    CHECK(gg[0] == 60u + 59u + 6u);  // round(59.78) + round(58.7) + round(5.7)
}

TEST_CASE("palette mapping: normal, inverted, overlay window and ranged palette") {
    static TestPalette pal;
    static TestPalette back;
    for (unsigned i = 0; i < 16384; ++i) back.t[0][i] = back.t[1][i] = back.t[2][i] = 7;

    std::vector<unsigned short> data = {0, 1, 16383, 100, 200, 300};
    std::vector<unsigned short> out(18 + kPad, 0);
    RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData(data.data(), 6, 1, pal.t, false, out.data());
    CHECK(out[0] == 0);
    CHECK(out[1] == 16383);
    CHECK(out[2] == 0);
    CHECK(out[6] == 16383);
    CHECK(out[8] == 8191);
    RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData(data.data(), 6, 1, pal.t, true, out.data());
    CHECK(out[0] == 16383);  // R[16383 - 0]
    CHECK(out[3] == 16382);

    // 4 x 3 frame, overlay window 2 x 2 at (1, 1): those 4 pixels use the overlay palette, the rest the background.
    std::vector<unsigned short> d(12, 5);
    std::vector<unsigned short> o(36 + kPad, 0);
    RMH_ImageProcessing_ApplyOverlayedPaletteToGrayScaleImageData(d.data(), o.data(), 4, 3, back.t, pal.t, false, false, 1, 1, 2, 2);
    for (unsigned p = 0; p < 12; ++p) {
        const unsigned x = p % 4, y = p / 4;
        const bool inside = x >= 1 && x <= 2 && y >= 1 && y <= 2;
        CAPTURE(p);
        CHECK(o[p * 3] == (inside ? 5 : 7));
    }

    // Ranged palette: inside [1000, 2000] the main palette stretched over the range, outside the background.
    static unsigned short ranged[3][16384];
    RMH_ImageProcessing_FormatColorPaletteRangeInsideBackgroundPalette(pal.t, false, true, back.t, false, 2000, 1000, ranged);
    CHECK(ranged[0][999] == 7);
    CHECK(ranged[0][1000] == 0);
    CHECK(ranged[0][2000] == 16383);
    CHECK(ranged[0][1500] == static_cast<unsigned short>(16383.0 / 1000 * 500));
    CHECK(ranged[0][2001] == 7);
    RMH_ImageProcessing_FormatColorPaletteRangeInsideBackgroundPalette(pal.t, false, false, pal.t, true, 2000, 1000, ranged);
    CHECK(ranged[0][1500] == 1500);          // not stretched
    CHECK(ranged[0][0] == 16383);            // background inverted
}

TEST_CASE("LinearAutomaticGainControlRaw maps [MinIn, MaxIn] linearly onto [MinOut, MaxOut], truncating") {
    std::vector<unsigned short> in = {1000, 2000, 1500, 1250, 1000, 1000, 1000, 1000};
    std::vector<unsigned short> out(8 + kPad, 0);
    RMH_ImageProcessing_LinearAutomaticGainControlRaw(in.data(), out.data(), 8, 1, 255.0, 0.0, 2000.0, 1000.0);
    CHECK(out[0] == 0);
    CHECK(out[1] == 255);
    CHECK(out[2] == 127);  // 127.5 truncated
    CHECK(out[3] == 63);   // 63.75 truncated
}

TEST_CASE("kernel pixel lookup clamps to the frame edge") {
    std::vector<unsigned char> img = {1, 2, 3, 4, 5, 6};  // 3 x 2
    CHECK(RMH_ImageProcessing_GetKernelPixelOverlayPixelValue(img.data(), 3, 2, -1.0f, -1.0f) == 1);
    CHECK(RMH_ImageProcessing_GetKernelPixelOverlayPixelValue(img.data(), 3, 2, 5.0f, 0.0f) == 3);
    CHECK(RMH_ImageProcessing_GetKernelPixelOverlayPixelValue(img.data(), 3, 2, 1.0f, 9.0f) == 5);
    CHECK(RMH_ImageProcessing_GetKernelPixelOverlayPixelValue(img.data(), 3, 2, 2.0f, 1.0f) == 6);
}

TEST_CASE("3x3 Gaussian blur: 1-2-1 impulse response over 16, constant frames unchanged") {
    std::vector<unsigned char> img(8 * 8, 0), out(8 * 8, 0);
    img[3 * 8 + 3] = 160;
    RMH_ImageProcessing_2DGaussian3x3KernelBlur(img.data(), 8, 8, out.data());
    CHECK(out[3 * 8 + 3] == 40);
    CHECK(out[3 * 8 + 4] == 20);
    CHECK(out[2 * 8 + 2] == 10);
    CHECK(out[0] == 0);
    std::fill(img.begin(), img.end(), 77);
    RMH_ImageProcessing_2DGaussian3x3KernelBlur(img.data(), 8, 8, out.data());
    CHECK(std::all_of(out.begin(), out.end(), [](unsigned char c) { return c == 77; }));
}

TEST_CASE("unsharp kernel mask: Gaussian scaled so the corner weight is 1") {
    float k3[9], k5[25];
    CHECK(RMH_ImageProcessing_GenerateUnsharpKernelMask(_ImageKernelMaskFilter_Size3x3, 1.0f, k3));
    CHECK(RMH_ImageProcessing_GenerateUnsharpKernelMask(_ImageKernelMaskFilter_Size5x5, 1.0f, k5));
    float unused[4];
    CHECK_FALSE(RMH_ImageProcessing_GenerateUnsharpKernelMask(4, 1.0f, unused));
    CHECK(k3[0] == doctest::Approx(1.0));
    CHECK(k3[4] == doctest::Approx(std::exp(1.0)).epsilon(1e-5));      // centre / corner = e^{(1+1)/2}
    CHECK(k3[1] == doctest::Approx(std::exp(0.5)).epsilon(1e-5));
    CHECK(k5[0] == doctest::Approx(1.0));
    CHECK(k5[12] == doctest::Approx(std::exp(4.0)).epsilon(1e-5));     // e^{(4+4)/2}
}

TEST_CASE("unsharp sharpening and Laplacian leave a constant frame unchanged; the mask output is zero") {
    float k[25];
    REQUIRE(RMH_ImageProcessing_GenerateUnsharpKernelMask(_ImageKernelMaskFilter_Size5x5, 1.0f, k));
    std::vector<unsigned short> flat(16 * 8, 4000), sharp(16 * 8 + kPad, 0);
    RMH_ImageProcessing_2DUnsharpMaskKernelImageSharpening(flat.data(), _ImageProcessing_ImageResolution_14Bit, 16, 8,
                                                          _ImageKernelMaskFilter_Size5x5, k, 2.0f, false, sharp.data());
    for (unsigned i = 0; i < 16 * 8; ++i) CHECK(std::abs(int(sharp[i]) - 4000) <= 1);
    RMH_ImageProcessing_2DUnsharpMaskKernelImageSharpening(flat.data(), _ImageProcessing_ImageResolution_14Bit, 16, 8,
                                                          _ImageKernelMaskFilter_Size5x5, k, 2.0f, true, sharp.data());
    for (unsigned i = 0; i < 16 * 8; ++i) CHECK(sharp[i] <= 1);

    std::vector<unsigned char> flat8(8 * 8, 90), out(8 * 8, 0);
    for (unsigned char mask = 1; mask <= 3; ++mask) {
        RMH_ImageProcessing_LaplacianImageSharpening(flat8.data(), 8, 8, mask, 1.0f, false, out.data());
        CHECK(std::all_of(out.begin(), out.end(), [](unsigned char c) { return c == 90; }));
    }
}

TEST_CASE("D16 fixed: median filter returns the true 3x3 median") {
    // Salt-and-pepper: a single hot pixel disappears, an edge stays.
    std::vector<unsigned char> img(6 * 6, 50), out(6 * 6, 0);
    img[2 * 6 + 2] = 255;
    RMH_ImageProcessing_ImageMedianFiltering(img.data(), 6, 6, out.data());
    CHECK(std::all_of(out.begin(), out.end(), [](unsigned char c) { return c == 50; }));

    // Every window of a random frame equals std::nth_element's median (clamped edges, as the author's lookup).
    std::vector<unsigned char> r = frame8(7, 24 * 16);
    std::vector<unsigned char> m(24 * 16, 0);
    RMH_ImageProcessing_ImageMedianFiltering(r.data(), 24, 16, m.data());
    for (unsigned y = 0; y < 16; ++y)
        for (unsigned x = 0; x < 24; ++x) {
            unsigned char w[9];
            int k = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int xx = std::clamp(int(x) + dx, 0, 23), yy = std::clamp(int(y) + dy, 0, 15);
                    w[k++] = r[yy * 24 + xx];
                }
            std::nth_element(w, w + 4, w + 9);
            CAPTURE(x);
            CAPTURE(y);
            CHECK(m[y * 24 + x] == w[4]);
        }
}

TEST_CASE("D16: the legacy sort equals the true median whenever the stray 10th byte is not above it") {
    // The legacy loop, reproduced with an explicit 10th element g standing in for the byte past the array.
    auto legacy = [](const unsigned char* in9, unsigned char g) {
        unsigned char a[10];
        std::memcpy(a, in9, 9);
        a[9] = g;
        for (unsigned i = 0; i < 9 - 1; i++)
            for (unsigned j = 0; j < 9 - i; j++)
                if (a[j] <= a[j + 1]) std::swap(a[j], a[j + 1]);
        return a[4];
    };
    Lcg rng(99);
    int differs = 0;
    for (int t = 0; t < 2000; ++t) {
        unsigned char w[9];
        for (unsigned char& c : w) c = static_cast<unsigned char>(rng.next() & 0xFF);
        unsigned char s[9];
        std::memcpy(s, w, 9);
        std::nth_element(s, s + 4, s + 9);
        const unsigned char median = s[4];
        for (int g = 0; g < 256; ++g) {
            const unsigned char l = legacy(w, static_cast<unsigned char>(g));
            if (g <= median) {
                REQUIRE(l == median);
            } else if (l != median) {
                ++differs;
            }
        }
    }
    CHECK(differs > 0);  // a stray byte above the median did change the legacy result
}

TEST_CASE("bilinear interpolation: corners exact, linear ramps reproduced (truncated)") {
    std::vector<unsigned short> src = {0, 300, 600, 900};  // 2 x 2
    std::vector<unsigned short> dst(4 * 4, 0);
    RMH_ImageProcessing_2DBilinearInterpolation(src.data(), 2, 2, 4, 4, dst.data());
    CHECK(dst[0] == 0);
    CHECK(dst[3] == 300);
    CHECK(dst[12] == 600);
    CHECK(dst[15] == 900);
    CHECK(dst[1] == 100);
    CHECK(dst[4] == 200);
    CHECK(dst[5] == 300);
}

TEST_CASE("D17: unrolled loops assume pixel counts divisible by 3, 4 or 8 - every geometry but 640x512 meets it") {
    struct G { unsigned w, h; };
    for (G g : {G{256, 192}, G{384, 288}, G{240, 180}, G{640, 512}}) {
        const unsigned n = g.w * g.h;
        CAPTURE(g.w);
        CHECK(n % 4 == 0);       // LinearAutomaticGainControlRaw
        CHECK(n % 8 == 0);       // ZeroNonUniformityMapArrayData
        CHECK(g.w % 8 == 0);     // 2DUnsharpMaskKernelImageSharpening works 8 columns at a time
        if (g.w == 640) {
            CHECK(n % 3 != 0);   // palette mapping writes 3 values past the end; baseline conversion and NUC map 1
        } else {
            CHECK(n % 3 == 0);
        }
    }
    // The overrun is bounded: buffers padded by kPad elements absorb it (the legacy global buffers are far larger).
    const unsigned w = 640, h = 512, n = w * h;
    static TestPalette pal;
    std::vector<unsigned short> data(n + kPad, 0), out(3 * n + 3 * kPad, 0xBEEF);
    RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData(data.data(), w, h, pal.t, false, out.data());
    unsigned past = 0;
    for (unsigned i = 3 * n; i < out.size(); ++i) past += out[i] != 0xBEEF;
    CHECK(past == 3);  // last iteration starts at 3n - 6 and writes 9 values
}

// ------------------------------------------------------------------------------------------------ golden digests

TEST_CASE("golden digests of every image routine on fixed frames") {
    const bool print = std::getenv("IRCAM_PRINT_GOLDEN") != nullptr;
    const auto golden = loadGolden();
    if (!print) REQUIRE(golden.size() >= 14);
    std::map<std::string, std::string> got;

    const auto f8 = frame8(1);
    const auto f14 = frame14(2);
    static TestPalette pal, pal2;
    for (unsigned i = 0; i < 16384; ++i) pal2.t[0][i] = pal2.t[1][i] = pal2.t[2][i] = static_cast<unsigned short>((i * 7) & 0x3FFF);

    {
        std::vector<unsigned short> o(3 * kN + 3 * kPad, 0);
        RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData(const_cast<unsigned short*>(f14.data()), kW, kH, pal.t, false, o.data());
        got["palette"] = digest(o, 3 * kN);
        RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData(const_cast<unsigned short*>(f14.data()), kW, kH, pal.t, true, o.data());
        got["palette_inverted"] = digest(o, 3 * kN);
        RMH_ImageProcessing_ApplyOverlayedPaletteToGrayScaleImageData(const_cast<unsigned short*>(f14.data()), o.data(), kW, kH, pal2.t, pal.t,
                                                                     true, false, 40, 30, 100, 80);
        got["overlay"] = digest(o, 3 * kN);
    }
    {
        static unsigned short ranged[3][16384];
        RMH_ImageProcessing_FormatColorPaletteRangeInsideBackgroundPalette(pal.t, true, true, pal2.t, false, 9000, 3000, ranged);
        std::vector<unsigned short> flat;
        for (const auto& channel : ranged) flat.insert(flat.end(), std::begin(channel), std::end(channel));
        got["palette_range"] = digest(flat, flat.size());
    }
    {
        std::vector<unsigned short> o(kN + kPad, 0);
        RMH_ImageProcessing_LinearAutomaticGainControlRaw(const_cast<unsigned short*>(f14.data()), o.data(), kW, kH, 255.0, 0.0, 16383.0, 0.0);
        got["agc_raw"] = digest(o, kN);
    }
    {
        std::vector<unsigned char> o(kN, 0);
        auto in = f8;
        RMH_ImageProcessing_2DGaussian3x3KernelBlur(in.data(), kW, kH, o.data());
        got["gaussian3x3"] = digest(o, kN);
        RMH_ImageProcessing_ImageMedianFiltering(in.data(), kW, kH, o.data());
        got["median"] = digest(o, kN);
        for (unsigned char mask = 1; mask <= 3; ++mask) {
            RMH_ImageProcessing_LaplacianImageSharpening(in.data(), kW, kH, mask, 0.75f, false, o.data());
            got["laplacian" + std::to_string(mask)] = digest(o, kN);
        }
        RMH_ImageProcessing_LaplacianImageSharpening(in.data(), kW, kH, 2, 0.75f, true, o.data());
        got["laplacian2_mask"] = digest(o, kN);
    }
    {
        // The author's fixed 5x5 Gaussian table (no exp()), so the digest is libm-independent.
        std::vector<unsigned short> o(kN + kPad, 0);
        auto in = f14;
        RMH_ImageProcessing_2DUnsharpMaskKernelImageSharpening(in.data(), _ImageProcessing_ImageResolution_14Bit, kW, kH,
                                                              _ImageKernelMaskFilter_Size5x5, Gaussian5x5KernelMask, 1.5f, false, o.data());
        got["unsharp5x5"] = digest(o, kN);
        RMH_ImageProcessing_2DUnsharpMaskKernelImageSharpening(in.data(), _ImageProcessing_ImageResolution_14Bit, kW, kH,
                                                              _ImageKernelMaskFilter_Size3x3, Gaussian3x3KernelMask, 1.5f, true, o.data());
        got["unsharp3x3_mask"] = digest(o, kN);
    }
    {
        auto in = f14;
        std::vector<unsigned short> o(512 * 384, 0);
        RMH_ImageProcessing_2DBilinearInterpolation(in.data(), kW, kH, 512, 384, o.data());
        got["bilinear_2x"] = digest(o, o.size());
        std::vector<unsigned short> o3(640 * 480, 0);
        RMH_ImageProcessing_2DBilinearInterpolation(in.data(), kW, kH, 640, 480, o3.data());
        got["bilinear_2_5x"] = digest(o3, o3.size());
    }
    {
        std::vector<unsigned char> bytes(2 * kN, 0);
        Lcg r(3);
        for (auto& b : bytes) b = static_cast<unsigned char>(r.next() & 0xFF);
        std::vector<unsigned short> base(kN + kPad, 0);
        RMH_ImageNonUniformityCorrection_ConvertBaselineImageTo16Bit(bytes.data(), base.data(), kW, kH);
        got["nuc_baseline16"] = digest(base, kN);
        std::vector<double> map(kN + kPad, 0.0);
        RMH_ImageNonUniformityCorrection_CalNonUniformityMap(base.data(), kW, kH, 0, map.data());
        got["nuc_map"] = digestDoubles(map, kN);
        std::vector<unsigned char> rgb(3 * kN + kPad, 0), gray(3 * kN + kPad, 0);
        RMH_ImageConversion_ArrangeYUY2ToRGB24(bytes.data(), rgb.data(), kW, kH);
        got["yuy2_rgb24"] = digest(rgb, 3 * kN);
        RMH_ImageConversion_ConvertYUY2ToGrayscaleRGB24(bytes.data(), gray.data(), kW, kH);
        got["yuy2_gray24"] = digest(gray, 3 * kN);
        RMH_ImageConversion_ConvertRGB24ToGrayscaleRGB24(rgb.data(), gray.data(), kW, kH);
        got["rgb24_gray24"] = digest(gray, 3 * kN);
    }

    for (const auto& [key, sha] : got) {
        if (print) {
            MESSAGE(key << " " << sha);
            continue;
        }
        CAPTURE(key);
        REQUIRE(golden.count(key) == 1);
        CHECK(golden.at(key) == sha);
    }
    if (!print) CHECK(golden.size() == got.size());
}

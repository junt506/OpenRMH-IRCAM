// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// AN-03: RAW snapshot PNG round trip and metadata row compatibility.

#include <cstring>
#include <random>

#include "doctest.h"
#include "ircam/snapshot.h"

namespace {
ircam::RgbImage randomImage(std::uint32_t w, std::uint32_t h, unsigned seed) {
    ircam::RgbImage img{w, h, std::vector<std::uint8_t>(std::size_t(w) * h * 3)};
    std::mt19937 rng(seed);
    for (auto& b : img.rgb) b = static_cast<std::uint8_t>(rng());
    return img;
}
}  // namespace

TEST_CASE("RGB PNG round trip is byte-identical") {
    for (auto [w, h] : {std::pair{256u, 386u}, std::pair{256u, 384u}, std::pair{4u, 1u}, std::pair{640u, 516u}}) {
        auto img = randomImage(w, h, w + h);
        auto png = ircam::encodeRgbPng(img);
        REQUIRE_FALSE(png.empty());
        std::string error;
        auto back = ircam::decodeRgbPng(png, &error);
        REQUIRE_MESSAGE(back.has_value(), error);
        CHECK(back->width == w);
        CHECK(back->height == h);
        CHECK(back->rgb == img.rgb);
    }
}

TEST_CASE("decodeRgbPng refuses what the legacy loader refuses") {
    std::string error;
    const std::uint8_t junk[] = {1, 2, 3};
    CHECK_FALSE(ircam::decodeRgbPng(junk, &error).has_value());
    // Grey PNG (colour type 0) is not 24-bit RGB.
    auto png = ircam::encodeRgbPng(randomImage(8, 8, 1));
    png[16 + 9] = 0;
    CHECK_FALSE(ircam::decodeRgbPng(png, &error).has_value());
    CHECK(error.find("not 24-bit RGB") != std::string::npos);
}

TEST_CASE("metadata row written by the port reads back with the legacy reader") {
    auto cam = std::make_unique<ThermalCameraDevice::IRCameraDeviceFormat>();
    cam->FrameWidth = 256;
    cam->FrameHeight = 386;
    cam->FrameMetadataSize = 194;
    cam->FrameHeightPixelOffset = 194;
    cam->ThermalCameraSupportPool = 4;
    cam->TemperatureCorrectionSetting = 0.5f;
    cam->AmbientTemperatureSetting = 22.0f;
    cam->ReflectedTemperatureSetting = 23.0f;
    cam->HumiditySetting = 0.4f;
    cam->EmissivitySetting = 0.95f;
    cam->DistanceSetting = 2.7f;  // stored as 2 (defect D2/D9)
    std::vector<std::uint8_t> frame(256 * 386 * 3, 0x11);
    auto img = ircam::makeRawSnapshot(*cam, frame);
    const std::uint8_t* row = img.rgb.data() + std::size_t(385) * 256 * 3;
    CHECK(std::memcmp(row, "IRCAM.RA", 8) == 0);
    CHECK(row[9] == 4);
    CHECK(row[38] == '!');
    RAWFileIDFormat md = RMH_AnalysisMode_ReadRAWMetaData(256, 386, img.rgb.data());
    CHECK(md.CameraPoolID == 4);
    CHECK(md.FileMetaDataSizeID == 194);
    CHECK(md.FileFrameHeightPixelOffsetID == 194);
    CHECK(md.RecordingEmissivitySetting == 0.95f);
    CHECK(md.RecordingTempCorrectionSetting == 0.5f);
    CHECK(md.RecordingDistanceSetting == 2);
    CHECK(RMH_AnalysisMode_IsRAWMetaDataValid(&md, 256, 386));
}

TEST_CASE("legacy snapshot file name and extension rules") {
    std::tm t{};
    t.tm_hour = 9;
    t.tm_min = 5;
    t.tm_sec = 7;
    t.tm_mday = 3;
    t.tm_mon = 11;
    t.tm_year = 126;
    CHECK(ircam::rawSnapshotFileName(t, 42) == "SnapShotRAW_090507042031220" "26.png");
    CHECK(ircam::hasLegacySnapshotExtension("/x/SnapShotRAW_1.png"));
    CHECK_FALSE(ircam::hasLegacySnapshotExtension("/x/SnapShotRAW_1.PNG"));
}

TEST_CASE("openSnapshotAnalysis rejects a PNG without the IRCAM.RA row") {
    std::string error;
    CHECK_FALSE(ircam::openSnapshotAnalysis(randomImage(256, 386, 7), &error).has_value());
    CHECK(error.find("IRCAM.RAM") != std::string::npos);
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// AN-03: RAW snapshot PNG round trip and metadata row compatibility.

#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>

#include "doctest.h"
#include "ircam/snapshot.h"

#include <RMH_MathConversions_Core.h>

namespace {
ircam::RgbImage randomImage(std::uint32_t w, std::uint32_t h, unsigned seed) {
    ircam::RgbImage img{w, h, std::vector<std::uint8_t>(std::size_t(w) * h * 3)};
    std::mt19937 rng(seed);
    for (auto& b : img.rgb) b = static_cast<std::uint8_t>(rng());
    return img;
}

struct TempPath {
    std::filesystem::path path;
    explicit TempPath(const std::string& name)
        : path(std::filesystem::temp_directory_path() / ("ircam_test_" + std::to_string(std::random_device{}()) + "_" + name)) {}
    ~TempPath() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
    std::string str() const { return path.string(); }
    void write(const std::vector<std::uint8_t>& bytes) const {
        std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    }
};

ircam::RgbImage p2Snapshot(unsigned char pool = 4) {
    auto cam = std::make_unique<ThermalCameraDevice::IRCameraDeviceFormat>();
    cam->FrameWidth = 256;
    cam->FrameHeight = 386;
    cam->FrameMetadataSize = 194;
    cam->FrameHeightPixelOffset = 194;
    cam->ThermalCameraSupportPool = pool;
    cam->EmissivitySetting = 0.95f;
    cam->DistanceSetting = 1.0f;
    std::vector<std::uint8_t> frame(256 * 386 * 3, 0);
    for (std::size_t i = 0; i < std::size_t(256) * 192; i++) {  // 25 degC everywhere
        frame[(194 * 256 + i) * 2 + 0] = static_cast<std::uint8_t>(19077 & 0xFF);
        frame[(194 * 256 + i) * 2 + 1] = static_cast<std::uint8_t>(19077 >> 8);
    }
    return ircam::makeRawSnapshot(*cam, frame);
}

using ircam::StatusType;
using Line = ircam::StatusLog::Line;
const Line kSnapCouldNotOpen{
    "Selected SnapShot File Could Not Be Opened, Please Check The Selected File Or Choose Another File.", StatusType::Error};
const Line kNotRawPng{"The Selected File Is Not A RAW.png File. Please Select A Correct RAW.png File!", StatusType::Error};
const Line kCouldNotRead{"Could Not Read The Selected SnapShot File, Please Check If The Correct File Was Selected!",
                         StatusType::Error};
const std::vector<Line> kSnapHeader{{"File Extension Is: .png.", StatusType::Normal},
                                    {"File Frame Width: 256 Pixels", StatusType::Normal},
                                    {"File Frame Height: 386 Pixels", StatusType::Normal}};
}  // namespace

TEST_CASE("Snapshot Analysis open: the legacy status messages on success") {
    TempPath file("SnapShotRAW_status.png");
    file.write(ircam::encodeRgbPng(p2Snapshot()));
    ircam::StatusLog log;
    std::string error;
    REQUIRE(ircam::openSnapshotFile(file.str(), &log, &error).has_value());
    CHECK(error.empty());
    auto expected = kSnapHeader;
    expected.push_back({"SnapShot Analysis Is Now Ready - Open The Live View Stream To Analyse Your Snapshot.", StatusType::Success});
    CHECK(log.lines == expected);
}

TEST_CASE("Snapshot Analysis open: the legacy status messages on each refusal") {
    ircam::StatusLog log;
    std::string error;
    SUBCASE("missing file") {
        CHECK_FALSE(ircam::openSnapshotFile("/nonexistent/SnapShotRAW_x.png", &log, &error).has_value());
        CHECK(log.lines == std::vector<Line>{kCouldNotRead, kSnapCouldNotOpen});
        CHECK(error == kCouldNotRead.text);
    }
    SUBCASE("wrong extension") {
        TempPath file("SnapShotRAW_status.PNG");
        file.write(ircam::encodeRgbPng(p2Snapshot()));
        CHECK_FALSE(ircam::openSnapshotFile(file.str(), &log, &error).has_value());
        CHECK(log.lines == std::vector<Line>{kCouldNotRead, kSnapCouldNotOpen});
    }
    SUBCASE("not a PNG") {
        TempPath file("SnapShotRAW_status.png");
        file.write({'n', 'o', 't', ' ', 'p', 'n', 'g'});
        CHECK_FALSE(ircam::openSnapshotFile(file.str(), &log, &error).has_value());
        CHECK(log.lines == std::vector<Line>{kCouldNotRead, kSnapCouldNotOpen});
    }
    SUBCASE("a PNG without the ID row") {
        TempPath file("SnapShotRAW_status.png");
        file.write(ircam::encodeRgbPng(randomImage(256, 386, 7)));
        CHECK_FALSE(ircam::openSnapshotFile(file.str(), &log, &error).has_value());
        auto expected = kSnapHeader;
        expected.push_back(kNotRawPng);
        expected.push_back(kSnapCouldNotOpen);
        CHECK(log.lines == expected);
        CHECK(error == kNotRawPng.text);
    }
    SUBCASE("ID row present, metadata invalid") {
        TempPath file("SnapShotRAW_status.png");
        file.write(ircam::encodeRgbPng(p2Snapshot(0)));
        CHECK_FALSE(ircam::openSnapshotFile(file.str(), &log, &error).has_value());
        auto expected = kSnapHeader;
        expected.push_back({"Error: The Snapshot File Metadata Is Invalid Or Corrupt.", StatusType::Error});
        expected.push_back(kNotRawPng);
        expected.push_back(kSnapCouldNotOpen);
        CHECK(log.lines == expected);
    }
}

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

TEST_CASE("PIN D24: pool 1 with a width the legacy table does not list reads its calibration from the buffer start") {
    // MetaData2Index is never set for this width, so InitIRCameraConstants leaves it at 0 - 1 = UINT_MAX; the legacy
    // readers add their offsets in unsigned int arithmetic and read thermal[1], thermal[2], ... (fuzzer finding:
    // the port used to size the thermal buffer from UINT_MAX + 160 and allocate 8 GiB).
    auto cam = std::make_unique<ThermalCameraDevice::IRCameraDeviceFormat>();
    cam->FrameWidth = 16;
    cam->FrameHeight = 13;
    cam->FrameMetadataSize = 2;
    cam->ThermalCameraSupportPool = 1;
    cam->EmissivitySetting = 0.95f;
    cam->DistanceSetting = 1.0f;
    std::vector<std::uint8_t> frame = randomImage(16, 13, 24).rgb;
    std::string error;
    auto s = ircam::openSnapshotAnalysis(ircam::makeRawSnapshot(*cam, frame), &error);
    REQUIRE_MESSAGE(s.has_value(), error);
    const auto& c = *s->camera;
    REQUIRE(c.MetaData2Index == 0xFFFFFFFFu);
    CHECK(s->thermal.size() >= 160);
    CHECK(c.temp_shutter_Raw == s->thermal[1]);
    CHECK(c.temp_core_Raw == s->thermal[2]);
    CHECK(c.CalValue1 == RMH_Conversion_uint16x2ToSinglePrecisionFloat(s->thermal[4], s->thermal[5]));
    CHECK((s->thermal[1] | s->thermal[2] | s->thermal[4]) != 0);  // the pin is not vacuous
}

TEST_CASE("PIN D25: a metadata row shorter than the metadata reads zeros past the row") {
    // Width 6: the row is 18 bytes, the temperature correction float starts at byte 16. The legacy reader reads bytes
    // 18 and 19 past the row (zero in the legacy buffer); fields starting past the row keep their defaults.
    std::vector<std::uint8_t> frame(6 * 16 * 3, 0x55);
    std::uint8_t* row = frame.data() + 15 * 18;
    std::memcpy(row, "IRCAM.RA", 8);
    row[8] = 0;
    row[9] = 4;           // pool
    row[16] = 0x3F;       // temperature correction MSB
    row[17] = 0x80;
    const RAWFileIDFormat md = ircam::readRawMetadata(frame, 6, 16);
    CHECK(std::memcmp(md.RAWIDCharData, "IRCAM.RA", 8) == 0);
    CHECK(md.CameraPoolID == 4);
    CHECK(md.RecordingTempCorrectionSetting == RMH_Conversion_UnsignedCharToSinglePrecisionFloat2(0x3F, 0x80, 0, 0));
    CHECK(md.RecordingAmbientTempSetting == 0.0f);
    CHECK(md.RecordingDistanceSetting == 0u);
    // A full-width row reads exactly what the legacy reader reads from the frame itself.
    auto wide = randomImage(256, 4, 3).rgb;
    std::memcpy(wide.data() + 3 * 768, "IRCAM.RA", 8);
    const RAWFileIDFormat a = ircam::readRawMetadata(wide, 256, 4);
    const RAWFileIDFormat b = RMH_AnalysisMode_ReadRAWMetaData(256, 4, wide.data());
    CHECK(std::memcmp(a.RAWIDCharData, b.RAWIDCharData, sizeof a.RAWIDCharData) == 0);
    CHECK(a.CameraPoolID == b.CameraPoolID);
    CHECK(a.FileMetaDataSizeID == b.FileMetaDataSizeID);
    CHECK(a.FileFrameWidthPixelOffsetID == b.FileFrameWidthPixelOffsetID);
    CHECK(a.FileFrameHeightPixelOffsetID == b.FileFrameHeightPixelOffsetID);
    CHECK(std::memcmp(&a.RecordingTempCorrectionSetting, &b.RecordingTempCorrectionSetting, 5 * sizeof(float)) == 0);
    CHECK(a.RecordingDistanceSetting == b.RecordingDistanceSetting);
}

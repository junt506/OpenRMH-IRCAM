// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// RAW recordings (docs/DEFECTS.md D9, D22, D23). Compatibility with files written by OpenCV 4.9.0 (the legacy app's
// writer) is checked by tests/tools/opencv_avi_crosscheck.py and the legacy-opencv-avi CI job; the fixture below is
// one such file, made by tests/tools/make_opencv_avi_fixture.py.

#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include <RMH_AnalysisMode_Core.h>
#include <RMH_ThermalCameraSupport_Core.h>

#include "../tools/avi_pattern.h"
#include "ircam/avi.h"
#include "ircam/raw_recording.h"

namespace fs = std::filesystem;
using ThermalCameraDevice::IRCameraDeviceFormat;

namespace {

struct TempFile {
    fs::path path;
    explicit TempFile(const std::string& name) {
        path = fs::temp_directory_path() / ("ircam_test_" + std::to_string(std::random_device{}()) + "_" + name);
    }
    ~TempFile() {
        std::error_code ec;
        fs::remove(path, ec);
    }
    std::string str() const { return path.string(); }
};

std::vector<std::uint8_t> readAll(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

void writeAll(const fs::path& p, const std::vector<std::uint8_t>& bytes) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
}

bool contains(const std::vector<std::uint8_t>& hay, const char* needle) {
    const std::size_t n = std::strlen(needle);
    return std::search(hay.begin(), hay.end(), needle, needle + n) != hay.end();
}

// The camera frame buffer the legacy writer hands to OpenCV: frameWidth x (frameHeight + 1) pixels of 3 bytes.
std::vector<std::uint8_t> patternBuffer(std::uint32_t w, std::uint32_t h, std::uint64_t frame) {
    std::vector<std::uint8_t> b(std::size_t(w) * (h + 1) * 3);
    for (std::size_t k = 0; k < b.size(); k++) b[k] = ircam_avi_pattern_byte(k, frame);
    return b;
}

// What the legacy reader gets back for that buffer: the stored top-left region, 3 bytes per pixel.
std::vector<std::uint8_t> expectedFrame(std::uint32_t w, std::uint32_t h, std::uint64_t frame) {
    const auto g = ircam::rawRecordingGeometry(w, h);
    const auto src = patternBuffer(w, h, frame);
    std::vector<std::uint8_t> out;
    for (std::uint32_t y = 0; y < g.storedHeight; y++)
        out.insert(out.end(), src.begin() + std::ptrdiff_t(y) * w * 3, src.begin() + std::ptrdiff_t(y) * w * 3 + g.storedWidth * 3);
    return out;
}

void writePatternRecording(const fs::path& p, std::uint32_t w, std::uint32_t h, std::uint32_t fps, std::uint32_t frames,
                           std::uint64_t riffLimit = 0) {
    ircam::RawRecordingWriter writer;
    if (riffLimit) writer.setRiffLimitForTesting(riffLimit);
    REQUIRE(writer.open(p, w, h, fps));
    for (std::uint32_t f = 0; f < frames; f++) REQUIRE(writer.write(patternBuffer(w, h, f)));
    REQUIRE(writer.close());
}

}  // namespace

TEST_CASE("RAW recording geometry follows OpenCV's FFmpeg writer (even sizes)") {
    // P2: 256 x 386 camera frame -> 256 x 387 image -> 256 x 386 stored; the metadata row (385) survives.
    CHECK(ircam::rawRecordingGeometry(256, 386).storedWidth == 256);
    CHECK(ircam::rawRecordingGeometry(256, 386).storedHeight == 386);
    CHECK(ircam::rawRecordingGeometry(256, 192).storedHeight == 192);
    CHECK(ircam::rawRecordingGeometry(256, 193).storedHeight == 194);  // odd FrameHeight keeps the extra row (D22)
    CHECK(ircam::rawRecordingGeometry(257, 4).storedWidth == 256);
}

TEST_CASE("RAW recording file name and extension rules") {
    CHECK(ircam::rawRecordingFileName({2026, 12, 8, 9, 5, 7, 123}) == "RAWRecording_09050708122026.avi");
    CHECK(ircam::hasLegacyRecordingExtension("/x/RAWRecording_1.avi"));
    CHECK_FALSE(ircam::hasLegacyRecordingExtension("/x/RAWRecording_1.AVI"));
    CHECK_FALSE(ircam::hasLegacyRecordingExtension("/x/a.avi.png"));
    CHECK(ircam::hasLegacyRecordingExtension("avi"));  // LastIndexOf(".") == -1 compares the whole path
    CHECK_FALSE(ircam::hasLegacyRecordingExtension("/x/avi/file"));
}

TEST_CASE("RAW recording round trip: info and frames as the legacy reader returns them") {
    TempFile file("roundtrip.avi");
    writePatternRecording(file.path, 8, 4, 25, 3);

    ircam::RawRecordingReader reader;
    const RAWVideoFileInfo info = reader.open(file.str());
    CHECK(info.IsFileOpenFlag);
    CHECK(info.IsAVIFileFlag);
    CHECK(info.FrameWidth == 8);
    CHECK(info.FrameHeight == 4);
    CHECK(info.FrameRate == 25.0);
    CHECK(info.NumberOfFrames == 3);
    CHECK(info.DurationTime == doctest::Approx(0.12));

    std::vector<std::uint8_t> out(8 * 4 * 3);
    for (std::uint64_t f = 0; f < 3; f++) {
        CHECK(reader.readFrame(f, out) == _ReadAVIFile_StatusCode_FrameReadOK);
        CHECK(out == expectedFrame(8, 4, f));
    }
    CHECK(reader.readFrame(3, out) == _ReadAVIFile_StatusCode_FrameNumberOutOfRange);
    std::vector<std::uint8_t> small(8 * 4 * 3 - 1);
    CHECK(reader.readFrame(0, small) == _ReadAVIFile_StatusCode_FrameTooLarge);
    reader.close();
    CHECK(reader.readFrame(0, out) == _ReadAVIFile_StatusCode_FileIsNotOpen);
}

TEST_CASE("RAW recording reader: legacy open results for non-files") {
    ircam::RawRecordingReader reader;
    RAWVideoFileInfo info = reader.open("None");
    CHECK_FALSE(info.IsFileOpenFlag);
    CHECK_FALSE(info.IsAVIFileFlag);
    info = reader.open("/nonexistent/x.png");
    CHECK_FALSE(info.IsAVIFileFlag);
    info = reader.open("/nonexistent/x.avi");
    CHECK_FALSE(info.IsFileOpenFlag);
    CHECK(info.FrameWidth == 0);
}

TEST_CASE("RAW recording: the stored bytes are the frame buffer bytes plus alpha 255, top-down") {
    TempFile file("layout.avi");
    writePatternRecording(file.path, 8, 4, 10, 1);
    const auto bytes = readAll(file.path);
    const auto src = patternBuffer(8, 4, 0);
    // The one frame chunk follows "00dc" + size inside movi.
    const char* tag = "movi";
    auto movi = std::search(bytes.begin(), bytes.end(), tag, tag + 4);
    REQUIRE(movi != bytes.end());
    const char* dc = "00dc";
    auto chunk = std::search(movi, bytes.end(), dc, dc + 4);
    REQUIRE(chunk != bytes.end());
    const std::uint8_t* px = &*chunk + 8;
    for (std::size_t i = 0; i < 8 * 4; i++) {
        CHECK(px[i * 4 + 0] == src[i * 3 + 0]);
        CHECK(px[i * 4 + 1] == src[i * 3 + 1]);
        CHECK(px[i * 4 + 2] == src[i * 3 + 2]);
        CHECK(px[i * 4 + 3] == 0xFF);
    }
    CHECK(contains(bytes, "vidsRGBA"));
    CHECK(contains(bytes, "idx1"));
    CHECK_FALSE(contains(bytes, "AVIX"));  // one RIFF: plain AVI 1.0, like FFmpeg below 1 GiB
}

TEST_CASE("RAW recording past the RIFF limit becomes OpenDML and reads back whole") {
    TempFile file("opendml.avi");
    // 64 x 48 frames are 64*48*4 = 12 KiB; a 40 KiB limit gives several RIFF AVIX extensions.
    writePatternRecording(file.path, 64, 47, 5, 20, 40 * 1024);
    const auto bytes = readAll(file.path);
    CHECK(contains(bytes, "AVIX"));
    CHECK(contains(bytes, "indx"));
    CHECK(contains(bytes, "ix00"));
    CHECK(contains(bytes, "dmlh"));

    ircam::RawRecordingReader reader;
    const RAWVideoFileInfo info = reader.open(file.str());
    REQUIRE(info.IsFileOpenFlag);
    CHECK(info.NumberOfFrames == 20);
    std::vector<std::uint8_t> out(64 * 48 * 3);
    for (std::uint64_t f : {0u, 1u, 7u, 19u, 3u}) {
        CHECK(reader.readFrame(f, out) == _ReadAVIFile_StatusCode_FrameReadOK);
        CHECK(out == expectedFrame(64, 47, f));
    }
}

TEST_CASE("RAW recording reader keeps the complete frames of a truncated file") {
    TempFile file("truncated.avi");
    writePatternRecording(file.path, 16, 8, 25, 5);
    auto bytes = readAll(file.path);
    // Cut inside frame 3 (index 3): the last two frames and the index are lost, as after a crash.
    const std::size_t frameBytes = 16 * 8 * 4;
    const char* tag = "movi";
    const auto movi = std::size_t(std::search(bytes.begin(), bytes.end(), tag, tag + 4) - bytes.begin());
    bytes.resize(movi + 4 + 3 * (8 + frameBytes) + 8 + frameBytes / 2);
    writeAll(file.path, bytes);

    ircam::RawRecordingReader reader;
    const RAWVideoFileInfo info = reader.open(file.str());
    REQUIRE(info.IsFileOpenFlag);
    CHECK(info.NumberOfFrames == 3);
    std::vector<std::uint8_t> out(16 * 8 * 3);
    CHECK(reader.readFrame(2, out) == _ReadAVIFile_StatusCode_FrameReadOK);
    CHECK(out == expectedFrame(16, 8, 2));
}

TEST_CASE("AVI reader survives corrupted files (deterministic mutation fuzz)") {
    TempFile valid("fuzz_src.avi");
    writePatternRecording(valid.path, 16, 6, 25, 4, 1024);  // small RIFF limit: OpenDML structures too
    const auto original = readAll(valid.path);
    TempFile file("fuzz.avi");

    std::mt19937 rng(20261208);
    std::vector<std::uint8_t> out(16 * 6 * 3);
    int opened = 0;
    for (int iteration = 0; iteration < 400; iteration++) {
        auto bytes = original;
        const int edits = 1 + int(rng() % 8);
        for (int e = 0; e < edits; e++) {
            const std::size_t at = rng() % bytes.size();
            switch (rng() % 3) {
                case 0: bytes[at] = std::uint8_t(rng()); break;
                case 1: bytes[at] = 0xFF; break;
                default: bytes.resize(at); break;
            }
            if (bytes.empty()) break;
        }
        writeAll(file.path, bytes);
        ircam::RawRecordingReader reader;
        const RAWVideoFileInfo info = reader.open(file.str());
        if (!info.IsFileOpenFlag) continue;
        opened++;
        for (std::uint64_t f = 0; f < std::min<std::uint64_t>(info.NumberOfFrames, 8); f++) (void)reader.readFrame(f, out);
        std::string error;
        (void)ircam::openRecordingAnalysis(reader, info, &error);
    }
    CHECK(opened > 0);

    for (const std::vector<std::uint8_t>& junk : {std::vector<std::uint8_t>{}, std::vector<std::uint8_t>{'R', 'I', 'F', 'F'},
                                                   std::vector<std::uint8_t>{'R', 'I', 'F', 'F', 0xFF, 0xFF, 0xFF, 0xFF, 'A', 'V', 'I', ' '}}) {
        writeAll(file.path, junk);
        ircam::RawRecordingReader reader;
        CHECK_FALSE(reader.open(file.str()).IsFileOpenFlag);
    }
}

// --------------------------------------------------------------------------------------- Recording Analysis setup

namespace {

constexpr unsigned kW = 256, kH = 386;  // Thermal Master P2 (pool 4)

std::unique_ptr<IRCameraDeviceFormat> recordingP2() {
    auto cam = std::make_unique<IRCameraDeviceFormat>();
    cam->ThermalCameraSupportPool = 4;
    cam->FrameWidth = kW;
    cam->FrameHeight = kH;
    cam->FrameMetadataSize = 194;
    cam->FrameWidthPixelOffset = 0;
    cam->FrameHeightPixelOffset = 194;
    cam->TemperatureCorrectionSetting = 0.25f;
    cam->AmbientTemperatureSetting = 21.0f;
    cam->ReflectedTemperatureSetting = 22.5f;
    cam->HumiditySetting = 0.45f;
    cam->EmissivitySetting = 0.93f;
    cam->DistanceSetting = 1.0f;
    return cam;
}

// The legacy IRCameraFrameData during a P2 recording: the YUYV frame (rows 194..385 raw values; one gradient per
// frame number), then zeros, with the metadata row stamped at row FrameHeight - 1 when recording started.
std::vector<std::uint8_t> recordingBuffer(const IRCameraDeviceFormat& cam, unsigned frame) {
    std::vector<std::uint8_t> buf(std::size_t(kW) * (kH + 1) * 3, 0);
    for (std::size_t i = 0; i < std::size_t(kW) * 192; i++) {
        const auto raw = static_cast<std::uint16_t>(std::lround((20.0 + double(i % 997) / 50.0 + frame + 273.15) * 64.0));
        buf[(194 * kW + i) * 2 + 0] = static_cast<std::uint8_t>(raw & 0xFF);
        buf[(194 * kW + i) * 2 + 1] = static_cast<std::uint8_t>(raw >> 8);
    }
    RMH_AnalysisMode_AddIDAndMetaDataToFrameArray(cam.FrameWidth, cam.FrameHeight, buf.data(), cam.ThermalCameraSupportPool,
                                                  cam.FrameMetadataSize, cam.FrameWidthPixelOffset, cam.FrameHeightPixelOffset,
                                                  cam.TemperatureCorrectionSetting, cam.AmbientTemperatureSetting,
                                                  cam.ReflectedTemperatureSetting, cam.HumiditySetting, cam.EmissivitySetting,
                                                  static_cast<unsigned int>(cam.DistanceSetting));
    return buf;
}

void writeP2Recording(const fs::path& p, unsigned frames) {
    auto cam = recordingP2();
    ircam::RawRecordingWriter writer;
    REQUIRE(writer.open(p, kW, kH, 25));
    for (unsigned f = 0; f < frames; f++) REQUIRE(writer.write(recordingBuffer(*cam, f)));
    REQUIRE(writer.close());
}

}  // namespace

TEST_CASE("Recording Analysis: frame 1 sets the camera up exactly like the same frame as a RAW snapshot") {
    TempFile file("p2.avi");
    writeP2Recording(file.path, 3);
    ircam::RawRecordingReader reader;
    const RAWVideoFileInfo info = reader.open(file.str());
    REQUIRE(info.FrameHeight == kH);
    std::string error;
    auto rec = ircam::openRecordingAnalysis(reader, info, &error);
    REQUIRE_MESSAGE(rec.has_value(), error);
    CHECK(rec->setupFrame == 1);

    auto cam = recordingP2();
    const auto frame1 = recordingBuffer(*cam, 1);
    ircam::RgbImage image{kW, kH, std::vector<std::uint8_t>(frame1.begin(), frame1.begin() + std::ptrdiff_t(kW) * kH * 3)};
    auto snap = ircam::openSnapshotAnalysis(image, &error);
    REQUIRE_MESSAGE(snap.has_value(), error);

    const IRCameraDeviceFormat& a = *rec->analysis.camera;
    const IRCameraDeviceFormat& b = *snap->camera;
    CHECK(a.FrameHeight == kH);
    CHECK(a.FrameRate == 25.0);
    CHECK(b.FrameRate == 1.0);
    CHECK(a.ThermalCameraSupportPool == 4);
    CHECK(a.FrameMetadataSize == 194);
    CHECK(a.EmissivitySetting == 0.93f);
    CHECK(a.DistanceSetting == 1.0f);
    CHECK(rec->analysis.thermal == snap->thermal);
    CHECK(rec->analysis.averageRaw == snap->averageRaw);
    CHECK(std::memcmp(a.TemperatureLookUpTabel, b.TemperatureLookUpTabel, sizeof a.TemperatureLookUpTabel) == 0);
}

TEST_CASE("D23 fixed: a one-frame recording is set up from frame 0") {
    TempFile file("p2_one.avi");
    writeP2Recording(file.path, 1);
    ircam::RawRecordingReader reader;
    const RAWVideoFileInfo info = reader.open(file.str());
    std::string error;
    auto rec = ircam::openRecordingAnalysis(reader, info, &error);
    REQUIRE_MESSAGE(rec.has_value(), error);
    CHECK(rec->setupFrame == 0);
}

TEST_CASE("D22 fixed: a recording stored with FrameHeight + 1 rows still opens") {
    // A writer that keeps odd sizes stores all 387 rows; the legacy reader looks for the metadata in row 386.
    TempFile file("p2_odd.avi");
    auto cam = recordingP2();
    ircam::avi::VideoFormat f;
    f.width = kW;
    f.height = kH + 1;
    f.bitmapHeight = kH + 1;
    f.rate = 25;
    f.handler = f.compression = ircam::avi::fourcc('R', 'G', 'B', 'A');
    f.bitCount = 32;
    f.frameBytes = kW * (kH + 1) * 4;
    {
        ircam::avi::Writer w;
        REQUIRE(w.open(file.path, f));
        for (unsigned n = 0; n < 2; n++) {
            const auto buf = recordingBuffer(*cam, n);
            std::vector<std::uint8_t> rgba;
            for (std::size_t i = 0; i < std::size_t(kW) * (kH + 1); i++) {
                rgba.insert(rgba.end(), {buf[i * 3], buf[i * 3 + 1], buf[i * 3 + 2], 0xFF});
            }
            REQUIRE(w.writeFrame(rgba));
        }
        REQUIRE(w.close());
    }
    ircam::RawRecordingReader reader;
    const RAWVideoFileInfo info = reader.open(file.str());
    CHECK(info.FrameHeight == kH + 1);
    std::vector<std::uint8_t> frame(std::size_t(kW) * (kH + 1) * 3);
    REQUIRE(reader.readFrame(1, frame) == _ReadAVIFile_StatusCode_FrameReadOK);
    // The legacy reader's check fails on this file...
    RAWFileIDFormat legacy = RMH_AnalysisMode_ReadRAWMetaData(kW, kH + 1, frame.data());
    CHECK(std::memcmp(legacy.RAWIDCharData, "IRCAM.RA", 8) != 0);
    // ...the core finds the row above and sets up the true camera height.
    std::string error;
    auto rec = ircam::openRecordingAnalysis(reader, info, &error);
    REQUIRE_MESSAGE(rec.has_value(), error);
    CHECK(rec->analysis.camera->FrameHeight == kH);
}

TEST_CASE("Recording Analysis refuses an AVI without the IRCAM.RA row") {
    TempFile file("pattern.avi");
    writePatternRecording(file.path, 256, 386, 25, 2);
    ircam::RawRecordingReader reader;
    const RAWVideoFileInfo info = reader.open(file.str());
    std::string error;
    CHECK_FALSE(ircam::openRecordingAnalysis(reader, info, &error).has_value());
    CHECK(error == "The Selected File Is Not A RAW.avi File. Please Select A Correct RAW.avi File!");
}

namespace {
using ircam::StatusType;
using Line = ircam::StatusLog::Line;
const Line kCouldNotOpen{"Selected Video File Could Not Be Opened, Please Check The Selected File.", StatusType::Error};
const Line kNotRawAvi{"The Selected File Is Not A RAW.avi File. Please Select A Correct RAW.avi File!", StatusType::Error};
}  // namespace

TEST_CASE("Recording Analysis open: the legacy status messages on success") {
    TempFile file("p2_status.avi");
    writeP2Recording(file.path, 3);
    ircam::RawRecordingReader reader;
    ircam::StatusLog log;
    std::string error;
    REQUIRE(ircam::openRecordingFile(reader, file.str(), &log, &error).has_value());
    CHECK(error.empty());
    const std::vector<Line> expected{
        {"Selected Video File Is Open.", StatusType::Normal},
        {"File Extension Is: .avi.", StatusType::Normal},
        {"File Frame Width: 256 Pixels", StatusType::Normal},
        {"File Frame Height: 386 Pixels", StatusType::Normal},
        {"File Number Of Frames: 3 Frames", StatusType::Normal},
        {"File Frame Rate: 25 FPS", StatusType::Normal},
        {"File Duration: 0.12000 Sec", StatusType::Normal},
        {"Recording Analysis Is Now Ready.", StatusType::Success},
    };
    CHECK(log.lines == expected);
}

TEST_CASE("Recording Analysis open: the legacy status messages on each refusal") {
    ircam::RawRecordingReader reader;
    SUBCASE("missing file") {
        ircam::StatusLog log;
        std::string error;
        CHECK_FALSE(ircam::openRecordingFile(reader, "/nonexistent/RAWRecording_x.avi", &log, &error).has_value());
        CHECK(log.lines == std::vector<Line>{{"Selected Video File Could Not Be Opened!", StatusType::Error}, kCouldNotOpen});
        CHECK(error == "Selected Video File Could Not Be Opened!");
    }
    SUBCASE("not .avi") {
        TempFile file("p2_status.AVI");
        writeP2Recording(file.path, 2);
        ircam::StatusLog log;
        CHECK_FALSE(ircam::openRecordingFile(reader, file.str(), &log).has_value());
        // The legacy reader returns all-zero info for a wrong extension (IsFileOpenFlag false too), so the "Not An
        // .avi File" message is never reached: the open check refuses first.
        CHECK(log.lines == std::vector<Line>{{"Selected Video File Could Not Be Opened!", StatusType::Error}, kCouldNotOpen});
    }
    SUBCASE("an AVI without the ID row") {
        TempFile file("pattern_status.avi");
        writePatternRecording(file.path, 256, 386, 25, 2);
        ircam::StatusLog log;
        CHECK_FALSE(ircam::openRecordingFile(reader, file.str(), &log).has_value());
        REQUIRE(log.lines.size() == 9);
        CHECK(log.lines[6] == Line{"File Duration: 0.08000 Sec", StatusType::Normal});
        CHECK(log.lines[7] == kNotRawAvi);
        CHECK(log.lines[8] == kCouldNotOpen);
    }
    SUBCASE("ID row present, metadata invalid") {
        TempFile file("p2_badmeta.avi");
        auto cam = recordingP2();
        cam->ThermalCameraSupportPool = 0;  // stamped as pool 0: IsRAWMetaDataValid refuses it
        ircam::RawRecordingWriter writer;
        REQUIRE(writer.open(file.path, kW, kH, 25));
        for (unsigned f = 0; f < 2; f++) REQUIRE(writer.write(recordingBuffer(*cam, f)));
        REQUIRE(writer.close());
        ircam::StatusLog log;
        std::string error;
        CHECK_FALSE(ircam::openRecordingFile(reader, file.str(), &log, &error).has_value());
        REQUIRE(log.lines.size() == 10);
        CHECK(log.lines[7] == Line{"Error: The Video File Frame Or Metadata Is Invalid Or Corrupt.", StatusType::Error});
        CHECK(log.lines[8] == kNotRawAvi);
        CHECK(log.lines[9] == kCouldNotOpen);
        CHECK(error == "Error: The Video File Frame Or Metadata Is Invalid Or Corrupt.");
    }
}

#ifdef IRCAM_TEST_DATA_DIR
TEST_CASE("reads a RAW recording written by OpenCV 4.9.0 with the legacy parameters") {
    // tests/tools/make_opencv_avi_fixture.py: camera frame 8 x 4, 3 frames, 25 fps, FFmpeg back end.
    ircam::RawRecordingReader reader;
    const RAWVideoFileInfo info = reader.open(std::string(IRCAM_TEST_DATA_DIR) + "/opencv490_raw_8x4.avi");
    REQUIRE(info.IsFileOpenFlag);
    CHECK(info.FrameWidth == 8);
    CHECK(info.FrameHeight == 4);
    CHECK(info.FrameRate == 25.0);
    CHECK(info.NumberOfFrames == 3);
    std::vector<std::uint8_t> out(8 * 4 * 3);
    for (std::uint64_t f = 0; f < 3; f++) {
        CHECK(reader.readFrame(f, out) == _ReadAVIFile_StatusCode_FrameReadOK);
        CHECK(out == expectedFrame(8, 4, f));
    }
}
#endif

// Compressed (MJPG) video, for the viewfinder's recording (captures design 2026-12-12).
TEST_CASE("avi: compressed frames of any size round-trip") {
    TempFile f("mjpg.avi");
    ircam::avi::VideoFormat fmt;
    fmt.width = 256;
    fmt.height = 192;
    fmt.rate = 25;
    fmt.handler = fmt.compression = ircam::avi::fourcc('M', 'J', 'P', 'G');
    fmt.bitCount = 24;
    fmt.frameBytes = 256 * 192 * 3;  // the largest expected
    const std::vector<std::vector<std::uint8_t>> frames = {
        {1, 2, 3, 4, 5}, {9, 8, 7, 6, 5, 4, 3, 2}, std::vector<std::uint8_t>(3001, 0x5a)};
    {
        ircam::avi::Writer w;
        REQUIRE(w.open(f.path, fmt));
        for (const auto& fr : frames) CHECK(w.writeFrame(fr));
        CHECK_FALSE(w.writeFrame({}));  // an empty frame is refused
        CHECK(w.close());
    }
    ircam::avi::Reader r;
    REQUIRE(r.open(f.path));
    CHECK(r.format().compression == ircam::avi::fourcc('M', 'J', 'P', 'G'));
    REQUIRE(r.frameCount() == 3);
    std::vector<std::uint8_t> out;
    for (std::size_t i = 0; i < frames.size(); i++) {
        REQUIRE(r.readFrame(i, out));
        CHECK(out == frames[i]);
    }
}

TEST_CASE("avi: an uncompressed writer still takes only whole frames") {
    TempFile f("raw.avi");
    ircam::avi::VideoFormat fmt;
    fmt.width = 4;
    fmt.height = 2;
    fmt.rate = 25;
    fmt.bitCount = 32;
    fmt.frameBytes = 4 * 2 * 4;
    ircam::avi::Writer w;
    REQUIRE(w.open(f.path, fmt));
    CHECK_FALSE(w.writeFrame(std::vector<std::uint8_t>(5, 0)));
    CHECK(w.writeFrame(std::vector<std::uint8_t>(32, 0)));
    CHECK(w.close());
}

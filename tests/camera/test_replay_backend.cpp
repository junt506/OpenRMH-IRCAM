// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <random>
#include <thread>
#include <vector>

#include "doctest.h"
#include "ircam/camera/replay_backend.h"
#include "ircam/camera/synthetic_backend.h"
#include "ircam/raw_recording.h"
#include "ircam/snapshot.h"

namespace fs = std::filesystem;
using ircam::cam::Frame;
using ircam::cam::ReplayBackend;
using ircam::cam::SyntheticP2Backend;

namespace {

struct TempPath {
    fs::path path;
    explicit TempPath(const std::string& name)
        : path(fs::temp_directory_path() / ("ircam_test_" + std::to_string(std::random_device{}()) + "_" + name)) {}
    ~TempPath() {
        std::error_code ec;
        fs::remove(path, ec);
    }
    std::string str() const { return path.string(); }
};

std::unique_ptr<ThermalCameraDevice::IRCameraDeviceFormat> p2Camera() {
    auto cam = std::make_unique<ThermalCameraDevice::IRCameraDeviceFormat>();
    cam->ThermalCameraSupportPool = 4;
    cam->FrameWidth = 256;
    cam->FrameHeight = 386;
    cam->FrameMetadataSize = 194;
    cam->FrameHeightPixelOffset = 194;
    cam->EmissivitySetting = 0.95f;
    cam->DistanceSetting = 1.0f;
    return cam;
}

// The legacy frame buffer during a P2 recording: the YUYV frame, zeros, the metadata row at row FrameHeight - 1.
std::vector<std::uint8_t> p2Buffer(std::uint64_t sequence) {
    auto buf = SyntheticP2Backend::makeFrame(sequence);
    buf.resize(256u * 387 * 3, 0);
    auto cam = p2Camera();
    RMH_AnalysisMode_AddIDAndMetaDataToFrameArray(cam->FrameWidth, cam->FrameHeight, buf.data(), cam->ThermalCameraSupportPool,
                                                  cam->FrameMetadataSize, cam->FrameWidthPixelOffset, cam->FrameHeightPixelOffset,
                                                  cam->TemperatureCorrectionSetting, cam->AmbientTemperatureSetting,
                                                  cam->ReflectedTemperatureSetting, cam->HumiditySetting, cam->EmissivitySetting,
                                                  static_cast<unsigned int>(cam->DistanceSetting));
    return buf;
}

std::vector<Frame> playAll(ReplayBackend& backend, std::size_t limit) {
    std::mutex m;
    std::vector<Frame> frames;
    REQUIRE(backend.start([&](const Frame& f) {
        std::lock_guard lock(m);
        if (frames.size() < limit) frames.push_back(f);
    }));
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!backend.finished() && std::chrono::steady_clock::now() < until) {
        {
            std::lock_guard lock(m);
            if (frames.size() >= limit) break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    backend.stop();
    return frames;
}

}  // namespace

TEST_CASE("replay backend plays a RAW recording frame by frame, with its metadata") {
    TempPath file("replay.avi");
    {
        ircam::RawRecordingWriter writer;
        REQUIRE(writer.open(file.path, 256, 386, 25));
        for (std::uint64_t s = 0; s < 3; s++) REQUIRE(writer.write(p2Buffer(s)));
        REQUIRE(writer.close());
    }
    ReplayBackend backend({file.str(), "/nonexistent.avi"}, {false, false, 25.0});
    const auto devices = backend.enumerate();
    REQUIRE(devices.size() == 1);
    std::string error;
    REQUIRE_MESSAGE(backend.open(devices[0], &error), error);
    CHECK(backend.format().width == 256);
    CHECK(backend.format().height == 386);
    CHECK(backend.format().fps == 25.0);
    CHECK(backend.frameCount() == 3);
    CHECK(backend.metadata().CameraPoolID == 4);
    CHECK(backend.metadata().FileFrameHeightPixelOffsetID == 194);

    const auto frames = playAll(backend, 10);
    CHECK(backend.finished());
    REQUIRE(frames.size() == 3);
    for (std::uint64_t s = 0; s < 3; s++) {
        CHECK(frames[s].sequence == s);
        const auto expected = p2Buffer(s);
        CHECK(std::equal(frames[s].data.begin(), frames[s].data.end(), expected.begin()));
    }
}

TEST_CASE("replay backend loops a RAW snapshot") {
    TempPath file("SnapShotRAW_replay.png");
    auto frame = SyntheticP2Backend::makeFrame(5);
    frame.resize(256u * 386 * 3, 0);
    const auto png = ircam::encodeRgbPng(ircam::makeRawSnapshot(*p2Camera(), frame));
    std::ofstream(file.path, std::ios::binary).write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));

    ReplayBackend backend({file.str()}, {true, false, 25.0});
    REQUIRE(backend.open(backend.enumerate().at(0)));
    CHECK(backend.frameCount() == 1);
    CHECK(backend.metadata().CameraPoolID == 4);
    const auto frames = playAll(backend, 4);
    REQUIRE(frames.size() == 4);
    for (std::size_t i = 0; i < 4; i++) {
        CHECK(frames[i].sequence == i);
        CHECK(frames[i].data == frames[0].data);
    }
}

TEST_CASE("replay backend refuses what is not a RAW file") {
    ReplayBackend backend;
    std::string error;
    ircam::cam::DeviceInfo d;
    d.backend = "replay";
    d.node = "/tmp/notes.txt";
    CHECK_FALSE(backend.open(d, &error));
    CHECK(error.find("not a RAW") != std::string::npos);
    d.node = "/nonexistent/RAWRecording_x.avi";
    CHECK_FALSE(backend.open(d, &error));
    CHECK_FALSE(backend.isOpen());
}

// Playback controls (playback design 2026-12-13): the original's Video Playback Controls drive which frame is read.
namespace {

void writeRecording(const std::filesystem::path& path, std::uint64_t frames) {
    ircam::RawRecordingWriter writer;
    REQUIRE(writer.open(path, 256, 386, 25));
    for (std::uint64_t s = 0; s < frames; s++) REQUIRE(writer.write(p2Buffer(s)));
    REQUIRE(writer.close());
}

// Collects frames until `limit`, then returns them (the backend keeps running).
struct Collector {
    std::mutex m;
    std::vector<std::vector<std::uint8_t>> frames;
    void add(const Frame& f) {
        std::lock_guard lock(m);
        frames.push_back(f.data);
    }
    std::size_t size() {
        std::lock_guard lock(m);
        return frames.size();
    }
    bool waitFor(std::size_t n) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (size() < n && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        return size() >= n;
    }
    std::vector<std::uint8_t> at(std::size_t i) {
        std::lock_guard lock(m);
        return frames.at(i);
    }
};

bool sameAs(const std::vector<std::uint8_t>& got, std::uint64_t s) {
    const auto expected = p2Buffer(s);
    return std::equal(got.begin(), got.end(), expected.begin());
}

}  // namespace

TEST_CASE("replay: startPaused repeats frame 0") {
    TempPath file("paused.avi");
    writeRecording(file.path, 5);
    ReplayBackend::Options o;
    o.realtime = true;
    o.startPaused = true;
    ReplayBackend backend({file.str()}, o);
    REQUIRE(backend.open(backend.enumerate().at(0)));
    CHECK(backend.paused());
    Collector c;
    REQUIRE(backend.start([&](const Frame& f) { c.add(f); }));
    REQUIRE(c.waitFor(4));
    backend.stop();
    for (std::size_t i = 0; i < 4; i++) CHECK(sameAs(c.at(i), 0));
    CHECK(backend.position() == 0);
}

TEST_CASE("replay: seek while paused delivers that frame, resume continues from it") {
    TempPath file("seek.avi");
    writeRecording(file.path, 5);
    ReplayBackend::Options o;
    o.realtime = true;
    o.startPaused = true;
    ReplayBackend backend({file.str()}, o);
    REQUIRE(backend.open(backend.enumerate().at(0)));
    Collector c;
    REQUIRE(backend.start([&](const Frame& f) { c.add(f); }));
    REQUIRE(c.waitFor(1));
    backend.seek(3);
    const std::size_t from = c.size() + 1;  // the frame after the seek is frame 3 (one may be in flight)
    REQUIRE(c.waitFor(from + 2));
    CHECK(sameAs(c.at(from + 1), 3));
    CHECK(backend.position() == 3);
    backend.seek(99);  // clamped to the last frame
    const std::size_t last = c.size() + 1;
    REQUIRE(c.waitFor(last + 2));
    CHECK(sameAs(c.at(last + 1), 4));
    backend.seek(3);
    backend.setPaused(false);
    const std::size_t played = c.size() + 1;
    REQUIRE(c.waitFor(played + 4));
    backend.stop();
    // 3, 4, then it loops: 0, 1 (one frame may still have been read before the resume)
    bool found = false;
    for (std::size_t i = played - 1; i + 3 < c.size() && !found; i++)
        found = sameAs(c.at(i), 3) && sameAs(c.at(i + 1), 4) && sameAs(c.at(i + 2), 0) && sameAs(c.at(i + 3), 1);
    CHECK(found);
}

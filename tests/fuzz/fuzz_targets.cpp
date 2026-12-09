// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "fuzz_targets.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string_view>

#include <RMH_AnalysisMode_Core.h>
#include <RMH_FrameBufferLimits.h>
#include <RMH_ThermalCameraSupport_Core.h>

#include "ircam/raw_recording.h"
#include "ircam/session.h"
#include "ircam/snapshot.h"

namespace ircam_fuzz {
namespace fs = std::filesystem;
using ThermalCameraDevice::IRCameraDeviceFormat;

namespace {

bool g_accepted = false;

// One scratch file per process for the AVI target (the reader works on files, as the app does).
const fs::path& scratchFile() {
    static const fs::path p = fs::temp_directory_path() / ("ircam_fuzz_" + std::to_string(std::random_device{}()) + ".avi");
    return p;
}

void stampMetadata(const IRCameraDeviceFormat& cam, std::uint8_t* buffer, unsigned width, unsigned height) {
    RMH_AnalysisMode_AddIDAndMetaDataToFrameArray(width, height, buffer, cam.ThermalCameraSupportPool, cam.FrameMetadataSize,
                                                  cam.FrameWidthPixelOffset, cam.FrameHeightPixelOffset,
                                                  cam.TemperatureCorrectionSetting, cam.AmbientTemperatureSetting,
                                                  cam.ReflectedTemperatureSetting, cam.HumiditySetting, cam.EmissivitySetting,
                                                  static_cast<unsigned int>(cam.DistanceSetting));
}

std::unique_ptr<IRCameraDeviceFormat> camera(unsigned pool, unsigned w, unsigned h, unsigned metaRows, unsigned wOff, unsigned hOff) {
    auto cam = std::make_unique<IRCameraDeviceFormat>();
    cam->ThermalCameraSupportPool = static_cast<unsigned short>(pool);
    cam->FrameWidth = w;
    cam->FrameHeight = h;
    cam->FrameMetadataSize = metaRows;
    cam->FrameWidthPixelOffset = wOff;
    cam->FrameHeightPixelOffset = hOff;
    cam->TemperatureCorrectionSetting = 0.0f;
    cam->AmbientTemperatureSetting = 25.0f;
    cam->ReflectedTemperatureSetting = 25.0f;
    cam->HumiditySetting = 0.45f;
    cam->EmissivitySetting = 0.95f;
    cam->DistanceSetting = 1.0f;
    return cam;
}

// A frame buffer of `rows` rows (3 bytes per pixel view): raw 16-bit values at the pool's offset, metadata in row
// FrameHeight - 1 (recordings pass FrameHeight + 1 rows, like the legacy IRCameraFrameData).
Bytes rawFrame(const IRCameraDeviceFormat& cam, unsigned rows, std::uint16_t base) {
    Bytes b(std::size_t(cam.FrameWidth) * rows * 3, 0);
    const std::size_t start = (std::size_t(cam.FrameHeightPixelOffset) * cam.FrameWidth + cam.FrameWidthPixelOffset) * 2;
    const std::size_t pixels = std::size_t(cam.FrameWidth) * (cam.FrameHeight - cam.FrameMetadataSize);
    for (std::size_t i = 0; i < pixels && start + i * 2 + 1 < b.size(); i++) {
        const auto v = static_cast<std::uint16_t>(base + i % 97);
        b[start + i * 2] = static_cast<std::uint8_t>(v & 0xFF);
        b[start + i * 2 + 1] = static_cast<std::uint8_t>(v >> 8);
    }
    stampMetadata(cam, b.data(), cam.FrameWidth, cam.FrameHeight);  // row FrameHeight - 1, as the legacy app
    return b;
}

// The geometries the legacy app records/snapshots: P2 (pool 4), P2 Pro (pool 2), a pool 1 LUT camera, THOR001 (pool 6).
std::vector<std::unique_ptr<IRCameraDeviceFormat>> seedCameras() {
    std::vector<std::unique_ptr<IRCameraDeviceFormat>> v;
    v.push_back(camera(4, 256, 386, 194, 0, 194));
    v.push_back(camera(2, 256, 384, 192, 0, 192));
    v.push_back(camera(1, 256, 196, 4, 0, 0));
    v.push_back(camera(6, 256, 192, 0, 5, 0));
    return v;
}

Bytes frameInput(std::uint16_t w, std::uint16_t h, std::uint8_t rangeFlag, const Bytes& frame) {
    Bytes in = {static_cast<std::uint8_t>(w & 0xFF), static_cast<std::uint8_t>(w >> 8), static_cast<std::uint8_t>(h & 0xFF),
                static_cast<std::uint8_t>(h >> 8), rangeFlag};
    in.insert(in.end(), frame.begin(), frame.end());
    return in;
}

}  // namespace

// ------------------------------------------------------------------------------------------------ targets

int snapshot(const std::uint8_t* data, std::size_t size) {
    // Snapshot Analysis: open the PNG, then the analysis setup.
    g_accepted = false;
    auto image = ircam::decodeRgbPng({data, size});
    if (!image) return 0;
    for (int range : {1, 2})
        g_accepted = ircam::openSnapshotAnalysis(*image, nullptr, static_cast<unsigned char>(range)).has_value();
    return 0;
}

int snapshotFrame(const std::uint8_t* data, std::size_t size) {
    // The analysis setup on an arbitrary frame: [width u16][height u16][range flag][frame bytes...]. Reaches the
    // metadata checks and the legacy decode with file-controlled geometry without going through PNG.
    g_accepted = false;
    if (size < 5) return 0;
    const unsigned w = data[0] | data[1] << 8, h = data[2] | data[3] << 8;
    if (!RMH_FrameBuffer_IsFrameSizeSupported(w, h)) return 0;
    ircam::RgbImage image;
    image.width = w;
    image.height = h;
    image.rgb.assign(std::size_t(w) * h * 3, 0);
    std::copy_n(data + 5, std::min(size - 5, image.rgb.size()), image.rgb.begin());
    g_accepted = ircam::openSnapshotAnalysis(image, nullptr, static_cast<unsigned char>(1 + (data[4] & 1))).has_value();
    return 0;
}

int recording(const std::uint8_t* data, std::size_t size) {
    // Recording Analysis: open the AVI, read frames, run the setup.
    g_accepted = false;
    {
        std::ofstream f(scratchFile(), std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(data), std::streamsize(size));
    }
    ircam::RawRecordingReader reader;
    const RAWVideoFileInfo info = reader.open(scratchFile().string());
    if (info.IsFileOpenFlag && RMH_FrameBuffer_IsFrameSizeSupported(info.FrameWidth, info.FrameHeight)) {
        std::vector<std::uint8_t> frame(std::size_t(info.FrameWidth) * info.FrameHeight * 3);
        for (unsigned long i = 0; i < std::min<unsigned long>(info.NumberOfFrames, 3); i++) (void)reader.readFrame(i, frame);
        (void)reader.readFrame(info.NumberOfFrames, frame);  // out of range
    }
    // Every file reaches the open flow, so each refusal message path runs too.
    ircam::StatusLog log;
    g_accepted = ircam::openRecordingAnalysis(reader, info, nullptr, 1, &log).has_value();
    if (g_accepted != (!log.lines.empty() && log.lines.back().type == ircam::StatusType::Success)) std::abort();
    return 0;
}

int session(const std::uint8_t* data, std::size_t size) {
    const auto r = ircam::loadSession(std::string_view(reinterpret_cast<const char*>(data), size));
    g_accepted = r.status == ircam::SessionLoadStatus::Ok;
    if (g_accepted) (void)ircam::serializeSession(r.session);
    return 0;
}

// ------------------------------------------------------------------------------------------------ seeds

std::vector<Bytes> snapshotSeeds() {
    std::vector<Bytes> seeds;
    for (const auto& cam : seedCameras()) {
        const Bytes frame = rawFrame(*cam, cam->FrameHeight, cam->ThermalCameraSupportPool == 6 ? 2963 : 19000);
        ircam::RgbImage image{cam->FrameWidth, cam->FrameHeight, frame};
        seeds.push_back(ircam::encodeRgbPng(image));
    }
    return seeds;
}

std::vector<Bytes> snapshotFrameSeeds() {
    std::vector<Bytes> seeds;
    for (const auto& cam : seedCameras()) {
        const Bytes frame = rawFrame(*cam, cam->FrameHeight, 7000);
        seeds.push_back(frameInput(static_cast<std::uint16_t>(cam->FrameWidth), static_cast<std::uint16_t>(cam->FrameHeight), 0, frame));
    }
    // Pool 5 (P3) snapshot layout: 16 x 12 image at 3 bytes/pixel + one metadata row (metadata size 1, no offsets).
    auto p5 = camera(5, 16, 13, 1, 0, 0);
    Bytes b(16 * 13 * 3, 0);
    for (std::size_t i = 0; i < 16 * 12; i++) {
        b[i * 3] = static_cast<std::uint8_t>(19000 & 0xFF);
        b[i * 3 + 1] = static_cast<std::uint8_t>(19000 >> 8);
    }
    stampMetadata(*p5, b.data(), 16, 13);
    seeds.push_back(frameInput(16, 13, 1, b));
    return seeds;
}

std::vector<Bytes> recordingSeeds() {
    std::vector<Bytes> seeds;
    auto readBack = [&](auto&& write) {
        write();
        std::ifstream f(scratchFile(), std::ios::binary);
        seeds.emplace_back(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    };
    // A two-frame P2 recording (AVI 1.0), and a small multi-RIFF OpenDML recording of a pool 6 camera.
    readBack([] {
        auto cam = camera(4, 256, 386, 194, 0, 194);
        ircam::RawRecordingWriter w;
        w.open(scratchFile(), 256, 386, 25);
        for (int f = 0; f < 2; f++) w.write(rawFrame(*cam, 387, static_cast<std::uint16_t>(19000 + f)));
        w.close();
    });
    readBack([] {
        auto cam = camera(6, 32, 24, 0, 5, 0);
        ircam::RawRecordingWriter w;
        w.setRiffLimitForTesting(4096);
        w.open(scratchFile(), 32, 24, 9);
        for (int f = 0; f < 6; f++) w.write(rawFrame(*cam, 25, static_cast<std::uint16_t>(2963 + f)));
        w.close();
    });
    return seeds;
}

std::vector<Bytes> sessionSeeds() {
    const std::string lf = ircam::serializeSession(ircam::Session{});
    std::string crlf;
    for (char c : lf) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    return {Bytes(lf.begin(), lf.end()), Bytes(crlf.begin(), crlf.end())};
}

bool lastAccepted() { return g_accepted; }

const std::vector<Target>& targets() {
    static const std::vector<Target> t = {
        {"snapshot", snapshot, snapshotSeeds},
        {"snapshot_frame", snapshotFrame, snapshotFrameSeeds},
        {"recording", recording, recordingSeeds},
        {"session", session, sessionSeeds},
    };
    return t;
}

}  // namespace ircam_fuzz

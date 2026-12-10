// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// ircam-capture (handover §13 Phase 2): capture frames without the GUI and write them in the legacy formats, a RAW
// snapshot (SnapShotRAW_*.png, the last frame) and/or a RAW recording (RAWRecording_*.avi, every frame), readable by
// the Windows app's Snapshot/Recording Analysis modes. Prints the same measurements as ircam-doctor.
//
//   ircam-capture [--backend v4l2|p3|synthetic|replay] [--device NODE|FILE] [--camera INDEX] [--frames N]
//                 [--raw-snapshot] [--raw-avi] [--fps N] [--out DIR]

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <RMH_AnalysisMode_Core.h>

#include "ircam/camera/frame_stats.h"
#include "ircam/camera/p3_protocol.h"
#include "ircam/camera/replay_backend.h"
#include "ircam/camera/synthetic_backend.h"
#include "ircam/live_camera.h"
#include "ircam/raw_recording.h"
#include "ircam/snapshot.h"
#include "ircam/text_format.h"

#ifdef __linux__
#include "ircam/camera/v4l2_backend.h"
#endif
#ifdef IRCAM_HAVE_LIBUSB
#include "ircam/camera/p3_libusb_backend.h"
#endif

namespace fs = std::filesystem;
using namespace ircam::cam;
using CameraFormat = ThermalCameraDevice::IRCameraDeviceFormat;

namespace {

struct Args {
    std::string backend = "v4l2";
    std::string device;
    int camera = -1;
    unsigned frames = 250;
    bool snapshot = false, avi = false;
    unsigned fps = 25;
    std::string out = ".";
};

int usage() {
    std::fprintf(stderr,
                 "usage: ircam-capture [--backend v4l2|p3|synthetic|replay] [--device NODE|FILE] [--camera INDEX] [--frames N]\n"
                 "                     [--raw-snapshot] [--raw-avi] [--fps N] [--out DIR]\n");
    return 2;
}

ircam::LocalTime now(std::tm* tmOut = nullptr) {
    const auto t = std::chrono::system_clock::now();
    const std::time_t secs = std::chrono::system_clock::to_time_t(t);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &secs);
#else
    localtime_r(&secs, &tm);
#endif
    if (tmOut) *tmOut = tm;
    const int ms = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(t.time_since_epoch()).count() % 1000);
    return {tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, ms};
}

// The legacy frame buffer for a live frame: the camera bytes, zeros, the metadata row at row FrameHeight - 1
// (RMH_AnalysisMode_AddIDAndMetaDataToFrameArray, as the legacy app stamps it).
// The camera's bytes as the legacy getFrame delivered them: for the P3 (pool 5) with its last 6 pixels repeated.
std::vector<std::uint8_t> cameraBytes(const Frame& frame, const CameraFormat& cam) {
    std::vector<std::uint8_t> bytes = frame.data;
    if (cam.ThermalCameraSupportPool == 5) ircam::cam::p3::appendPool5Padding(bytes);
    return bytes;
}

std::vector<std::uint8_t> legacyBuffer(const Frame& frame, const CameraFormat& cam) {
    std::vector<std::uint8_t> buf(std::size_t(cam.FrameWidth) * (cam.FrameHeight + 1) * 3, 0);
    const auto bytes = cameraBytes(frame, cam);
    std::copy_n(bytes.begin(), std::min(bytes.size(), buf.size()), buf.begin());
    RMH_AnalysisMode_AddIDAndMetaDataToFrameArray(cam.FrameWidth, cam.FrameHeight, buf.data(), cam.ThermalCameraSupportPool,
                                                  cam.FrameMetadataSize, cam.FrameWidthPixelOffset, cam.FrameHeightPixelOffset,
                                                  cam.TemperatureCorrectionSetting, cam.AmbientTemperatureSetting,
                                                  cam.ReflectedTemperatureSetting, cam.HumiditySetting, cam.EmissivitySetting,
                                                  static_cast<unsigned int>(cam.DistanceSetting));
    return buf;
}

bool writeFile(const fs::path& p, const std::vector<std::uint8_t>& bytes) {
    std::ofstream f(p, std::ios::binary);
    f.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    return bool(f);
}

}  // namespace

int main(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; i++) {
        const std::string s = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        if (s == "--backend" && i + 1 < argc) a.backend = next();
        else if (s == "--device" && i + 1 < argc) a.device = next();
        else if (s == "--camera" && i + 1 < argc) a.camera = std::atoi(next());
        else if (s == "--frames" && i + 1 < argc) a.frames = static_cast<unsigned>(std::strtoul(next(), nullptr, 10));
        else if (s == "--raw-snapshot") a.snapshot = true;
        else if (s == "--raw-avi") a.avi = true;
        else if (s == "--fps" && i + 1 < argc) a.fps = static_cast<unsigned>(std::strtoul(next(), nullptr, 10));
        else if (s == "--out" && i + 1 < argc) a.out = next();
        else return usage();
    }
    if (a.frames == 0 || a.fps == 0 || a.fps > 25) return usage();  // the legacy Recording Frame Rate control: 1-25

    std::unique_ptr<ICameraBackend> backend;
    if (a.backend == "synthetic") backend = std::make_unique<SyntheticP2Backend>();
    else if (a.backend == "replay") backend = std::make_unique<ReplayBackend>(std::vector<std::string>{a.device}, ReplayBackend::Options{false, true, 25.0});
#ifdef __linux__
    else if (a.backend == "v4l2") backend = std::make_unique<V4l2Backend>();
#endif
#ifdef IRCAM_HAVE_LIBUSB
    else if (a.backend == "p3") backend = std::make_unique<ircam::cam::P3LibusbBackend>();
#endif
    else return usage();

    const auto devices = backend->enumerate();
    std::optional<DeviceInfo> device;
    for (const auto& d : devices)
        if (a.device.empty() || d.node == a.device || d.id == a.device) device = d;
    if (!device) {
        std::printf("No camera found%s%s.\n", a.device.empty() ? "" : " at ", a.device.c_str());
        return 1;
    }
    std::string error;
    if (!backend->open(*device, &error)) {
        std::fprintf(stderr, "open %s: %s\n", device->node.c_str(), error.c_str());
        return 1;
    }
    const FrameFormat format = backend->format();
    std::printf("Capturing %u frames from %s (%ux%u @ %.2f fps)\n", a.frames, device->name.c_str(), format.width, format.height, format.fps);

    // The camera setup that goes into the metadata row; a replayed file carries its own.
    std::unique_ptr<CameraFormat> camera;
    const bool replay = format.pixelFormat == kFourccRawBuffer;
    if (!replay) {
        const int index = a.camera >= 0 ? a.camera : (device->models.empty() ? -1 : device->models.front());
        auto setup = ircam::setupLiveCamera(index, format.width, format.height, &error);
        if (!setup) {
            std::fprintf(stderr, "camera setup: %s (pass --camera INDEX)\n", error.c_str());
            return 1;
        }
        camera = std::move(*setup);
    }

    ircam::RawRecordingWriter writer;
    fs::create_directories(a.out);
    fs::path aviPath;
    if (a.avi) {
        aviPath = fs::path(a.out) / ircam::rawRecordingFileName(now());
        if (!writer.open(aviPath, format.width, replay ? format.height : camera->FrameHeight, a.fps, &error)) {
            std::fprintf(stderr, "%s: %s\n", aviPath.string().c_str(), error.c_str());
            return 1;
        }
    }

    // The capture thread only queues frames; this thread writes them, so a slow disk never stalls capture.
    std::mutex m;
    std::deque<Frame> queue;
    CaptureStats stats;
    std::atomic<unsigned> received{0};
    if (!backend->start(
            [&](const Frame& f) {
                std::lock_guard lock(m);
                if (stats.frames() >= a.frames) return;
                stats.add(f);
                queue.push_back(f);
                received = static_cast<unsigned>(stats.frames());
            },
            &error)) {
        std::fprintf(stderr, "start: %s\n", error.c_str());
        return 1;
    }
    Frame last;
    unsigned written = 0;
    bool writeFailed = false;
    const double expected = a.frames / (format.fps > 0 ? format.fps : 25.0);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::duration<double>(expected * 2 + 3);
    while (std::chrono::steady_clock::now() < deadline) {
        std::deque<Frame> batch;
        {
            std::lock_guard lock(m);
            batch.swap(queue);
        }
        for (Frame& f : batch) {
            if (a.avi && !writeFailed) {
                const auto buf = replay ? f.data : legacyBuffer(f, *camera);
                writeFailed = !writer.write(buf);
            }
            written++;
            last = std::move(f);
        }
        if (written >= a.frames) break;
        if (batch.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        if (replay && static_cast<ReplayBackend&>(*backend).finished() && received == written) break;
    }
    backend->stop();
    backend->close();

    std::printf("%s\n", stats.summary().c_str());
    int status = written == a.frames ? 0 : 1;
    if (camera && written > 0) {
        if (const auto raw = rawStats(last, *camera)) {
            if (camera->ThermalCameraSupportPool == 4)
                std::printf("row %u marker: %s\n", camera->FrameHeightPixelOffset - 1, raw->markerFound ? "found" : "NOT FOUND");
            std::printf("raw (last frame): min %u, max %u, mean %.1f\n", raw->min, raw->max, raw->mean);
            if (camera->ThermalCameraSupportPool == 4)
                std::printf("firmware temperature (raw/64 - 273.15, no correction): min %.2f C, max %.2f C, mean %.2f C\n",
                            p2FirmwareCelsius(raw->min), p2FirmwareCelsius(raw->max), p2FirmwareCelsius(raw->mean));
        }
    }
    if (a.avi) {
        if (!writer.close() || writeFailed) {
            std::fprintf(stderr, "%s: write failed\n", aviPath.string().c_str());
            status = 1;
        } else {
            std::printf("wrote %s (%llu frames)\n", aviPath.string().c_str(), static_cast<unsigned long long>(writer.framesWritten()));
        }
    }
    if (a.snapshot && written > 0) {
        std::tm tm{};
        const ircam::LocalTime t = now(&tm);
        const fs::path p = fs::path(a.out) / ircam::rawSnapshotFileName(tm, t.millisecond);
        ircam::RgbImage image;
        if (replay) {
            image = {format.width, format.height, last.data};
        } else {
            std::vector<std::uint8_t> buf(std::size_t(camera->FrameWidth) * camera->FrameHeight * 3, 0);
            const auto bytes = cameraBytes(last, *camera);
            std::copy_n(bytes.begin(), std::min(bytes.size(), buf.size()), buf.begin());
            image = ircam::makeRawSnapshot(*camera, buf);
        }
        if (writeFile(p, ircam::encodeRgbPng(image))) {
            std::printf("wrote %s\n", p.string().c_str());
        } else {
            std::fprintf(stderr, "%s: write failed\n", p.string().c_str());
            status = 1;
        }
    }
    return status;
}

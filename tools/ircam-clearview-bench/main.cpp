// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// ircam-clearview-bench: measures Clear view (design 2026-12-12 Part C) on a real RAW recording, for tuning.
// For each contrast mode and sharpening setting it runs the live pipeline with Clear view off and on over a window
// of frames and prints the display field's fine grain (RMS of a 5x5 high-pass) and flicker (median over pixels of the
// frame-to-frame standard deviation), and the time per frame. Best on a still, low-contrast scene, camera on a stand.
//
//   ircam-clearview-bench RECORDING.avi [FIRST_FRAME [LAST_FRAME]]
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "ircam/camera/replay_backend.h"
#include "ircam/cameras.h"
#include "ircam/live_camera.h"
#include "ircam/live_pipeline.h"

namespace {

using Frames = std::vector<std::vector<std::uint8_t>>;

struct Metrics {
    double grain = 0.0, flicker = 0.0, msPerFrame = 0.0;
};

Metrics measure(const Frames& frames, const ircam::cam::FrameFormat& format, bool clearView, bool sharpening, int contrast,
                std::size_t first, std::size_t last) {
    std::string error;
    auto camera = ircam::setupLiveCamera(ircam::kThermalMasterP2, format.width, format.height, &error);
    if (!camera) {
        std::fprintf(stderr, "camera setup: %s\n", error.c_str());
        std::exit(1);
    }
    auto cam = std::move(*camera);
    ircam::LivePipeline pipeline(*cam);
    pipeline.regenerateLookUpTable(frames.front());
    ircam::LiveViewSettings settings;
    settings.clearView = clearView;
    settings.sharpening = sharpening;
    settings.contrast = contrast;
    std::vector<std::vector<std::uint16_t>> fields;
    std::uint32_t w = 0, h = 0;
    double ms = 0.0;
    for (std::size_t k = 0; k <= last; k++) {
        const auto t0 = std::chrono::steady_clock::now();
        const ircam::LiveFrame& f = pipeline.process(frames[k], settings);
        ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        w = f.width;
        h = f.height;
        if (k >= first) fields.push_back(f.agc);
    }
    Metrics m;
    m.msPerFrame = ms / double(last + 1);
    double sum = 0.0;
    std::size_t count = 0;
    for (const auto& f : fields)
        for (std::uint32_t y = 2; y + 2 < h; y++)
            for (std::uint32_t x = 2; x + 2 < w; x++, count++) {
                double box = 0.0;
                for (int dy = -2; dy <= 2; dy++)
                    for (int dx = -2; dx <= 2; dx++) box += f[std::size_t(int(y) + dy) * w + std::size_t(int(x) + dx)];
                const double hp = f[std::size_t(y) * w + x] - box / 25.0;
                sum += hp * hp;
            }
    m.grain = std::sqrt(sum / double(count));
    const std::size_t n = std::size_t(w) * h;
    std::vector<double> sd(n, 0.0);
    for (std::size_t k = 1; k < fields.size(); k++)
        for (std::size_t i = 0; i < n; i++) {
            const double d = double(fields[k][i]) - double(fields[k - 1][i]);
            sd[i] += d * d;
        }
    for (double& v : sd) v = std::sqrt(v / double(fields.size() - 1) / 2.0);
    std::nth_element(sd.begin(), sd.begin() + std::ptrdiff_t(n / 2), sd.end());
    m.flicker = sd[n / 2];
    return m;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s RECORDING.avi [FIRST_FRAME [LAST_FRAME]]\n", argv[0]);
        return 2;
    }
    ircam::cam::ReplayBackend::Options options;
    options.loop = false;
    options.realtime = false;
    ircam::cam::ReplayBackend replay({argv[1]}, options);
    const auto devices = replay.enumerate();
    std::string error;
    if (devices.empty() || !replay.open(devices.front(), &error)) {
        std::fprintf(stderr, "cannot open %s: %s\n", argv[1], error.c_str());
        return 1;
    }
    Frames frames;
    std::mutex lock;
    replay.start([&](const ircam::cam::Frame& f) {
        const std::lock_guard<std::mutex> guard(lock);
        frames.push_back(f.data);
    }, &error);
    while (!replay.finished()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    replay.stop();
    if (frames.size() < 3) {
        std::fprintf(stderr, "too few frames (%zu)\n", frames.size());
        return 1;
    }
    const std::size_t last = std::min(frames.size() - 1, argc > 3 ? std::size_t(std::strtoul(argv[3], nullptr, 10)) : frames.size() - 1);
    const std::size_t first = std::min(last - 1, argc > 2 ? std::size_t(std::strtoul(argv[2], nullptr, 10)) : last / 2);
    std::printf("%zu frames; measuring %zu..%zu\n", frames.size(), first, last);
    for (int contrast : {0, 1})
        for (bool sharpening : {true, false}) {
            const Metrics off = measure(frames, replay.format(), false, sharpening, contrast, first, last);
            const Metrics on = measure(frames, replay.format(), true, sharpening, contrast, first, last);
            std::printf("%-8s Y %-3s  grain %6.0f -> %6.0f (%.2fx less)   flicker %6.0f -> %6.0f (%.2fx less)   %.2f ms/frame\n",
                        contrast ? "Balanced" : "Linear", sharpening ? "on" : "off", off.grain, on.grain, off.grain / on.grain, off.flicker,
                        on.flicker, off.flicker / on.flicker, on.msPerFrame);
        }
    return 0;
}

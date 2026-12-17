// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// ircam-tracking-bench: runs smart tracking (WarmDetector + WarmTracker) over a real RAW recording, for tuning and as
// proof that tracking is steady. For each mode and preset it prints, per run: objects found per frame (average and
// most), tracks confirmed over the run (a steady scene starts few), tiles shown (average and most), for Hottest the
// relocks (a new target after a release) and the share of frames locked, and the time per frame. Accuracy, over the
// tiles shown: "aim" the mean distance in pixels from a target's aim to the nearest hot core found in that very frame,
// "IoU" how well its box fits the best object there (1: exactly), "ghosts" the share drawn with no object seen.
//
//   ircam-tracking-bench RECORDING.avi [--verbose PRESET]   (--verbose: one line per frame for that preset, Hottest)
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "ircam/camera/replay_backend.h"
#include "ircam/cameras.h"
#include "ircam/live_camera.h"
#include "ircam/live_pipeline.h"
#include "ircam/warm_tracking.h"

namespace {

using Frames = std::vector<std::vector<std::uint8_t>>;
using Fields = std::vector<std::vector<float>>;

struct Result {
    double objects = 0, shown = 0, locked = 0, ms = 0, aim = 0, iou = 0, ghosts = 0;
    std::size_t objectsMost = 0, shownMost = 0, confirmed = 0, relocks = 0;
};

Result run(const Fields& fields, std::uint32_t w, std::uint32_t h, int preset, int mode, bool verbose) {
    ircam::WarmDetector detector;
    ircam::WarmTracker tracker;
    ircam::CameraMotion camera;
    tracker.setSingle(mode == 0);
    Result r;
    std::set<int> confirmedIds;
    int lockedBefore = 0;
    double tiles = 0, seen = 0;
    for (std::size_t k = 0; k < fields.size(); k++) {
        const auto t0 = std::chrono::steady_clock::now();
        const ircam::FrameMotion motion = camera.update(fields[k], w, h);
        const auto objects = detector.detect(fields[k], w, h, ircam::warmPresets()[std::size_t(preset)], 0.0, mode == 2, motion);
        tracker.update(objects, mode == 2, detector.movementPaused(), w, h, motion);
        r.ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const auto shown = tracker.shown();
        r.objects += double(objects.size());
        r.objectsMost = std::max(r.objectsMost, objects.size());
        r.shown += double(shown.size());
        r.shownMost = std::max(r.shownMost, shown.size());
        for (const auto& t : shown) {
            tiles++;
            if (t.misses > 0) {
                r.ghosts++;
                continue;
            }
            double aim = 1e9, iou = 0;
            for (const auto& o : objects) {
                for (int c = 0; c < o.coreCount; c++)
                    aim = std::min(aim, std::hypot(o.cores[std::size_t(c)].ax - t.ax, o.cores[std::size_t(c)].ay - t.ay));
                const double iw = std::min(o.x + o.w, t.x + t.w) - std::max(o.x, t.x), ih = std::min(o.y + o.h, t.y + t.h) - std::max(o.y, t.y);
                const double both = iw > 0 && ih > 0 ? iw * ih : 0.0;
                iou = std::max(iou, both / (double(o.w) * o.h + double(t.w) * t.h - both));
            }
            r.aim += aim;
            r.iou += iou;
            seen++;
        }
        for (const auto& t : tracker.tracks())
            if (t.confirmed) confirmedIds.insert(t.id);
        if (tracker.lockedId() != 0) {
            r.locked += 1;
            if (lockedBefore != 0 && tracker.lockedId() != lockedBefore) r.relocks++;  // a new target after a release
            lockedBefore = tracker.lockedId();
        }
        if (verbose) {
            std::vector<float> sorted(fields[k]);
            std::sort(sorted.begin(), sorted.end());
            std::printf("%4zu room %5.1fC p90 %5.1fC max %5.1fC objects %2zu", k, sorted[sorted.size() / 2], sorted[sorted.size() * 9 / 10],
                        sorted.back(), objects.size());
            for (const auto& o : objects) std::printf("  [%d,%d %dx%d a%d %.1fC]", o.x, o.y, o.w, o.h, o.area, o.peak);
            for (const auto& t : shown) std::printf("  #%d %d,%d %dx%d %.1fC", t.id, t.x, t.y, t.w, t.h, t.peak);
            std::printf("\n");
        }
    }
    const double n = double(fields.size());
    r.objects /= n;
    r.shown /= n;
    r.locked /= n;
    r.ms /= n;
    r.confirmed = confirmedIds.size();
    r.aim /= std::max(1.0, seen);
    r.iou /= std::max(1.0, seen);
    r.ghosts /= std::max(1.0, tiles);
    return r;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s RECORDING.avi [--verbose PRESET]\n", argv[0]);
        return 2;
    }
    int verbosePreset = -1;
    for (int i = 2; i + 1 < argc; i++)
        if (std::strcmp(argv[i], "--verbose") == 0)
            for (std::size_t p = 0; p < ircam::warmPresets().size(); p++)
                if (std::strcmp(argv[i + 1], ircam::warmPresets()[p].name) == 0) verbosePreset = int(p);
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
    if (frames.empty()) {
        std::fprintf(stderr, "no frames\n");
        return 1;
    }
    auto camera = ircam::setupLiveCamera(ircam::kThermalMasterP2, replay.format().width, replay.format().height, &error);
    if (!camera) {
        std::fprintf(stderr, "camera setup: %s\n", error.c_str());
        return 1;
    }
    auto cam = std::move(*camera);
    ircam::LivePipeline pipeline(*cam);
    pipeline.regenerateLookUpTable(frames.front());
    ircam::LiveViewSettings settings;
    Fields fields;
    std::uint32_t w = 0, h = 0;
    for (const auto& frame : frames) {
        const ircam::LiveFrame& f = pipeline.process(frame, settings);
        w = f.width;
        h = f.height;
        const auto field = pipeline.temperatureFieldCelsius();
        fields.emplace_back(field.begin(), field.end());
    }
    std::printf("%zu frames, %ux%u\n", fields.size(), w, h);
    std::printf("%-12s %-8s %14s %10s %14s %9s %8s %7s %6s %7s %8s\n", "preset", "mode", "objects avg/max", "confirmed", "tiles avg/max",
                "relocks", "locked", "aim", "IoU", "ghosts", "ms");
    const char* modes[] = {"Hottest", "All", "Moving"};
    for (std::size_t p = 0; p + 1 < ircam::warmPresets().size(); p++)  // Custom has no values of its own here
        for (int mode = 0; mode < 3; mode++) {
            const Result r = run(fields, w, h, int(p), mode, int(p) == verbosePreset && mode == 0);
            std::printf("%-12s %-8s %8.2f /%3zu %10zu %8.2f /%3zu %9zu %7.0f%% %7.1f %6.2f %6.0f%% %8.2f\n", ircam::warmPresets()[p].name, modes[mode], r.objects,
                        r.objectsMost, r.confirmed, r.shown, r.shownMost, r.relocks, 100.0 * r.locked, r.aim, r.iou, 100.0 * r.ghosts, r.ms);
        }
    return 0;
}

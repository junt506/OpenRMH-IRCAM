// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Plays RAW recordings (RAWRecording_*.avi) and RAW snapshots (SnapShotRAW_*.png) as a camera. Each frame is the
// legacy frame buffer stored in the file (pixel format RMH3, 3 bytes per pixel, the IRCAM.RA metadata row last), so
// the consumer sets the camera up from metadata() exactly as Recording/Snapshot Analysis does.
#pragma once

#include <algorithm>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <RMH_AnalysisMode_Core.h>

#include "ircam/camera/backend.h"
#include "ircam/raw_recording.h"

namespace ircam::cam {

class ReplayBackend final : public ICameraBackend {
public:
    struct Options {
        bool loop = true;       // start again after the last frame
        bool realtime = true;   // false: as fast as the consumer takes them
        double snapshotFps = 25.0;  // a snapshot is one frame, repeated at this rate
        bool startPaused = false;   // open on frame 0, paused (the original's Recording Analysis mode)
    };

    explicit ReplayBackend(std::vector<std::string> files = {}) : files_(std::move(files)) {}
    ReplayBackend(std::vector<std::string> files, Options options) : options_(options), files_(std::move(files)) {}
    ~ReplayBackend() override;

    std::string_view name() const override { return "replay"; }
    std::vector<DeviceInfo> enumerate() override;  // the files given to the constructor that exist
    bool open(const DeviceInfo& device, std::string* error = nullptr) override;  // device.node = the file
    void close() override;
    bool isOpen() const override { return open_; }
    FrameFormat format() const override { return format_; }
    bool start(FrameCallback onFrame, std::string* error = nullptr) override;
    void stop() override;

    // The file's metadata row (from the first frame), the frame count, and the finished flag (loop = false).
    const RAWFileIDFormat& metadata() const { return metadata_; }
    std::uint64_t frameCount() const { return frameCount_; }
    bool finished() const { return finished_; }

    // Playback (the original's Video Playback Controls): paused, the current frame keeps being delivered at the
    // frame rate, as the original's stream loop re-read it. seek() is clamped to the last frame and takes effect with
    // the next frame read; position() is the index of the last frame delivered.
    void setPaused(bool paused) { paused_ = paused; }
    bool paused() const { return paused_; }
    // seek() wakes the worker, so the sought frame is delivered at once (a 1 fps recording does not wait a second).
    void seek(std::uint64_t index);
    std::uint64_t position() const { return position_; }
    std::uint64_t target() const { return next_; }  // the frame read next (a seek or step not yet delivered)

private:
    bool readFrame(std::uint64_t index, std::vector<std::uint8_t>& out);
    void run(FrameCallback onFrame);

    Options options_;
    std::vector<std::string> files_;
    bool open_ = false;
    FrameFormat format_;
    RAWFileIDFormat metadata_{};
    std::uint64_t frameCount_ = 0;
    RawRecordingReader recording_;
    std::vector<std::uint8_t> snapshot_;  // non-empty for a snapshot
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stopping_ = false;
    bool seekPending_ = false;
    std::atomic<bool> finished_{false};
    std::atomic<bool> paused_{false};
    std::atomic<std::uint64_t> next_{0}, position_{0};
};

}  // namespace ircam::cam

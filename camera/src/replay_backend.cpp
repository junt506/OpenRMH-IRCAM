// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/camera/replay_backend.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "ircam/snapshot.h"

namespace ircam::cam {

namespace {

std::filesystem::path utf8Path(const std::string& s) { return std::filesystem::path(std::u8string(s.begin(), s.end())); }

std::int64_t nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void setError(std::string* error, const std::string& text) {
    if (error) *error = text;
}

}  // namespace

ReplayBackend::~ReplayBackend() { close(); }

std::vector<DeviceInfo> ReplayBackend::enumerate() {
    std::vector<DeviceInfo> out;
    for (const std::string& f : files_) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(utf8Path(f), ec)) continue;
        DeviceInfo d;
        d.backend = "replay";
        d.id = f;
        d.node = f;
        d.name = utf8Path(f).filename().string();
        out.push_back(std::move(d));
    }
    return out;
}

bool ReplayBackend::open(const DeviceInfo& device, std::string* error) {
    close();
    const std::string& path = device.node.empty() ? device.id : device.node;
    std::vector<std::uint8_t> first;
    if (hasLegacyRecordingExtension(path)) {
        const RAWVideoFileInfo info = recording_.open(path);
        if (!info.IsFileOpenFlag || info.NumberOfFrames == 0 || !(info.FrameRate > 0)) {
            setError(error, "cannot open the RAW recording " + path);
            recording_.close();
            return false;
        }
        format_ = {info.FrameWidth, info.FrameHeight, kFourccRawBuffer, info.FrameRate};
        frameCount_ = info.NumberOfFrames;
        if (!readFrame(0, first)) {
            setError(error, "cannot read the first frame of " + path);
            close();
            return false;
        }
    } else if (hasLegacySnapshotExtension(path)) {
        std::ifstream in(utf8Path(path), std::ios::binary);
        const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::string why;
        auto image = decodeRgbPng(bytes, &why);
        if (!image) {
            setError(error, "cannot read the RAW snapshot " + path + ": " + why);
            return false;
        }
        format_ = {image->width, image->height, kFourccRawBuffer, options_.snapshotFps};
        frameCount_ = 1;
        snapshot_ = std::move(image->rgb);
        first = snapshot_;
    } else {
        setError(error, "not a RAW recording (.avi) or RAW snapshot (.png): " + path);
        return false;
    }
    metadata_ = readRawMetadata(first, format_.width, format_.height);
    open_ = true;
    finished_ = false;
    paused_ = options_.startPaused;
    next_ = 0;
    position_ = 0;
    return true;
}

void ReplayBackend::close() {
    stop();
    recording_.close();
    snapshot_.clear();
    format_ = {};
    metadata_ = {};
    frameCount_ = 0;
    open_ = false;
}

bool ReplayBackend::readFrame(std::uint64_t index, std::vector<std::uint8_t>& out) {
    if (!snapshot_.empty()) {
        out = snapshot_;
        return true;
    }
    out.assign(format_.frameBytes(), 0);
    return recording_.readFrame(index, out) == _ReadAVIFile_StatusCode_FrameReadOK;
}

bool ReplayBackend::start(FrameCallback onFrame, std::string* error) {
    if (!open_) {
        setError(error, "not open");
        return false;
    }
    if (thread_.joinable()) {
        setError(error, "already started");
        return false;
    }
    {
        std::lock_guard lock(mutex_);
        stopping_ = false;
    }
    finished_ = false;
    thread_ = std::thread([this, cb = std::move(onFrame)] { run(cb); });
    return true;
}

void ReplayBackend::stop() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void ReplayBackend::seek(std::uint64_t index) {
    next_ = frameCount_ == 0 ? 0 : std::min(index, frameCount_ - 1);
    {
        std::lock_guard lock(mutex_);
        seekPending_ = true;
    }
    wake_.notify_all();
}

void ReplayBackend::run(FrameCallback onFrame) {
    const auto period = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::duration<double>(1.0 / (format_.fps > 0 ? format_.fps : 25.0)));
    auto deadline = std::chrono::steady_clock::now();
    Frame frame;
    frame.format = format_;
    for (std::uint64_t sequence = 0;; sequence++) {
        std::uint64_t index = next_.load();
        if (options_.realtime) {
            deadline += period;
            std::unique_lock lock(mutex_);
            if (wake_.wait_until(lock, deadline, [this] { return stopping_ || seekPending_; }) && stopping_) return;
            if (seekPending_) {  // the sought frame now; the schedule continues from here
                seekPending_ = false;
                deadline = std::chrono::steady_clock::now();
            }
        } else {
            std::lock_guard lock(mutex_);
            if (stopping_) return;
        }
        index = next_.load();  // a seek during the wait
        if (!readFrame(index, frame.data)) break;  // a damaged frame ends the replay
        position_ = index;
        frame.sequence = sequence;
        frame.timestampNs = nowNs();
        frame.lost = 0;
        onFrame(frame);
        if (paused_) continue;  // the same frame again, until played or sought
        std::uint64_t after = index + 1;
        if (after >= frameCount_) {
            if (!options_.loop) break;
            after = 0;
        }
        next_.compare_exchange_strong(index, after);  // a seek since this frame was read wins
    }
    finished_ = true;
}

}  // namespace ircam::cam

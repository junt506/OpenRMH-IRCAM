// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/camera/frame_stats.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>

namespace ircam::cam {

void CaptureStats::add(const Frame& frame) {
    if (frames_ == 0) {
        firstNs_ = frame.timestampNs;
    } else if (frames_ == 1) {
        secondNs_ = frame.timestampNs;
        startupMs_ = double(frame.timestampNs - firstNs_) / 1e6;
        lost_ += frame.lost;
    } else {
        intervalsMs_.push_back(double(frame.timestampNs - lastNs_) / 1e6 / double(frame.lost + 1));
        lost_ += frame.lost;
        steadyLost_ += frame.lost;
    }
    lastNs_ = frame.timestampNs;
    frames_++;
}

double CaptureStats::seconds() const { return frames_ >= 2 ? double(lastNs_ - secondNs_) / 1e9 : 0.0; }

double CaptureStats::fps() const {
    const double s = seconds();
    return frames_ >= 3 && s > 0 ? double(frames_ - 1 + steadyLost_ - 1) / s : 0.0;
}

double CaptureStats::meanIntervalMs() const {
    return intervalsMs_.empty() ? 0.0 : std::accumulate(intervalsMs_.begin(), intervalsMs_.end(), 0.0) / double(intervalsMs_.size());
}

double CaptureStats::jitterMs() const {
    if (intervalsMs_.size() < 2) return 0.0;
    const double mean = meanIntervalMs();
    double sum = 0.0;
    for (double v : intervalsMs_) sum += (v - mean) * (v - mean);
    return std::sqrt(sum / double(intervalsMs_.size() - 1));
}

double CaptureStats::maxIntervalMs() const {
    return intervalsMs_.empty() ? 0.0 : *std::max_element(intervalsMs_.begin(), intervalsMs_.end());
}

std::string CaptureStats::summary() const {
    char buf[256];
    std::snprintf(buf, sizeof buf,
                  "%llu frames: %.2f fps, interval %.2f ms +- %.2f ms (max %.2f ms), lost %llu; start-up %.0f ms to the 2nd frame",
                  static_cast<unsigned long long>(frames_), fps(), meanIntervalMs(), jitterMs(), maxIntervalMs(),
                  static_cast<unsigned long long>(lost_), startupMs_);
    return buf;
}

std::optional<RawStats> rawStats(const Frame& frame, const ThermalCameraDevice::IRCameraDeviceFormat& camera) {
    const unsigned pool = camera.ThermalCameraSupportPool;
    if (frame.format.pixelFormat != kFourccYUYV || (pool != 2 && pool != 4)) return std::nullopt;
    const std::uint32_t w = frame.format.width;
    const std::uint32_t rows = camera.FrameHeight > camera.FrameMetadataSize ? camera.FrameHeight - camera.FrameMetadataSize : 0;
    const std::size_t start = (std::size_t(camera.FrameHeightPixelOffset) * w + camera.FrameWidthPixelOffset) * 2;
    const std::size_t count = std::size_t(rows) * w;
    if (rows == 0 || w != camera.FrameWidth || frame.data.size() < start + count * 2) return std::nullopt;
    RawStats s;
    s.pixels = static_cast<std::uint32_t>(count);
    s.min = 0xFFFF;
    double sum = 0.0;
    for (std::size_t i = 0; i < count; i++) {
        const std::uint16_t v = static_cast<std::uint16_t>(frame.data[start + i * 2] | frame.data[start + i * 2 + 1] << 8);
        s.min = std::min(s.min, v);
        s.max = std::max(s.max, v);
        sum += v;
    }
    s.mean = sum / double(count);
    if (pool == 4 && camera.FrameHeightPixelOffset >= 1) {
        const std::size_t row = std::size_t(camera.FrameHeightPixelOffset - 1) * w * 2;
        s.markerFound = true;
        for (std::size_t x = 0; x < std::size_t(w) * 2; x++)
            s.markerFound &= frame.data[row + x] == ((x % 2 == 0) ? 0xFF : 0x00);
    }
    return s;
}

}  // namespace ircam::cam

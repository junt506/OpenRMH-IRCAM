// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Capture measurements for ircam-doctor and ircam-capture (handover §9, HC-1): frame rate, interval jitter, lost
// frames, and for YUYV cameras with raw rows (pools 2/4) the raw minimum/maximum/mean and the P2's row-193 marker.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <RMH_ThermalCameraSupport_Core.h>

#include "ircam/camera/backend.h"

namespace ircam::cam {

class CaptureStats {
public:
    void add(const Frame& frame);

    std::uint64_t frames() const { return frames_; }
    std::uint64_t lost() const { return lost_; }
    double seconds() const;          // first to last frame
    double fps() const;              // (frames + lost - 1) / seconds: the camera's rate
    double meanIntervalMs() const;
    double jitterMs() const;         // standard deviation of the intervals
    double maxIntervalMs() const;
    std::string summary() const;     // one line, for the tools

private:
    std::uint64_t frames_ = 0, lost_ = 0;
    std::int64_t firstNs_ = 0, lastNs_ = 0;
    std::vector<double> intervalsMs_;
};

struct RawStats {
    std::uint32_t pixels = 0;
    std::uint16_t min = 0, max = 0;
    double mean = 0.0;
    bool markerFound = false;  // P2 (pool 4): row FrameHeightPixelOffset - 1 is FF 00 FF 00 ...
};

// The raw rows of a YUYV frame (FrameHeightPixelOffset onwards, FrameHeight - FrameMetadataSize rows) as
// little-endian uint16; nullopt for frames without raw rows (pools 1/3/6) or of the wrong size.
std::optional<RawStats> rawStats(const Frame& frame, const ThermalCameraDevice::IRCameraDeviceFormat& camera);

// The P2 firmware's own temperature for a raw value (handover §2.3): raw / 64 - 273.15 degC, before any correction.
inline double p2FirmwareCelsius(double raw) { return raw / 64.0 - 273.15; }

}  // namespace ircam::cam

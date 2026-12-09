// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/camera/backend.h"

#include <algorithm>

namespace ircam::cam {

std::size_t FrameFormat::frameBytes() const {
    const std::size_t pixels = std::size_t(width) * height;
    if (pixelFormat == kFourccYUYV) return pixels * 2;
    if (pixelFormat == kFourccRawBuffer) return pixels * 3;
    return 0;
}

std::vector<HotplugEvent> diffDevices(const std::vector<DeviceInfo>& before, const std::vector<DeviceInfo>& after) {
    auto same = [](const DeviceInfo& a, const DeviceInfo& b) { return a.backend == b.backend && a.id == b.id; };
    std::vector<HotplugEvent> events;
    for (const DeviceInfo& d : before)
        if (std::none_of(after.begin(), after.end(), [&](const DeviceInfo& x) { return same(d, x); }))
            events.push_back({HotplugEvent::Kind::Removed, d});
    for (const DeviceInfo& d : after)
        if (std::none_of(before.begin(), before.end(), [&](const DeviceInfo& x) { return same(d, x); }))
            events.push_back({HotplugEvent::Kind::Added, d});
    return events;
}

}  // namespace ircam::cam

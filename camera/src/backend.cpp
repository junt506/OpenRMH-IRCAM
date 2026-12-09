// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/camera/backend.h"

namespace ircam::cam {

std::size_t FrameFormat::frameBytes() const {
    const std::size_t pixels = std::size_t(width) * height;
    if (pixelFormat == kFourccYUYV) return pixels * 2;
    if (pixelFormat == kFourccRawBuffer) return pixels * 3;
    return 0;
}

}  // namespace ircam::cam

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The original's geometry rules for movable rectangles (ROIs and the dual-palette box), in one place.
#pragma once

#include <algorithm>

#include <QRectF>
#include <QSize>
#include <QSizeF>

namespace ircam::app {

// MinimumRectWidth = 20 x w/384, MinimumRectHeight = 20 x h/288 (RefFrameWidth/HeightToCurrentRatio).
inline QSizeF minimumRectSize(QSize frame) { return {20.0 * frame.width() / 384.0, 20.0 * frame.height() / 288.0}; }

// A rectangle kept at least the minimum size and wholly inside the frame (moved in, never shrunk below the minimum).
inline QRectF keepRectInFrame(QRectF r, QSize frame) {
    const QSizeF min = minimumRectSize(frame);
    const double w = std::clamp(r.width(), min.width(), double(frame.width()));
    const double h = std::clamp(r.height(), min.height(), double(frame.height()));
    return {std::clamp(r.x(), 0.0, frame.width() - w), std::clamp(r.y(), 0.0, frame.height() - h), w, h};
}

}  // namespace ircam::app

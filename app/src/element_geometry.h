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

// InitialRectWidth = 48 x (w/384 + h/288)/2, and the aspect-locked boxes' height InitialRectWidth x h/w.
inline QSizeF initialRectSize(QSize frame) {
    const double w = 48.0 * (frame.width() / 384.0 + frame.height() / 288.0) / 2.0;
    return {w, w * frame.height() / frame.width()};
}

// A box locked to the frame's aspect (the zoom box, FixedAspectRatioFlag): its size from the width, or from the height
// when `fromHeight`; at least the minimum in both directions, at most the frame; then moved inside the frame. The box
// grows from its top-left corner, as the original's edges do, except from the sides that moved: a dragged left
// (`leftMoved`) or top (`topMoved`) side keeps the right or bottom side where it is.
inline QRectF keepAspectBoxInFrame(QRectF r, QSize frame, bool fromHeight, bool leftMoved = false, bool topMoved = false) {
    const double aspect = double(frame.width()) / frame.height();
    const QSizeF min = minimumRectSize(frame);
    double w = fromHeight ? r.height() * aspect : r.width();
    w = std::min(std::max({w, min.width(), min.height() * aspect}), double(frame.width()));
    const double h = w / aspect;
    const double x = leftMoved ? r.right() - w : r.x(), y = topMoved ? r.bottom() - h : r.y();
    return {std::clamp(x, 0.0, frame.width() - w), std::clamp(y, 0.0, frame.height() - h), w, h};
}

// The smallest box of the frame's aspect that contains `r`, centred on it, kept in the frame (the whole frame when
// `r` needs more than the frame allows): "Fit" for the zoom box over the dual-palette box.
inline QRectF fitAspectBoxAround(QRectF r, QSize frame) {
    const double aspect = double(frame.width()) / frame.height();
    const double w = std::min(std::max(r.width(), r.height() * aspect), double(frame.width()));
    const double h = w / aspect;
    return keepAspectBoxInFrame(QRectF(r.center().x() - w / 2.0, r.center().y() - h / 2.0, w, h), frame, false);
}

}  // namespace ircam::app

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "tracker_motion.h"

#include <cmath>

namespace ircam::app {

QPoint StickyExtreme::update(QPoint framePixel, double frameValue, const std::function<double(int, int)>& valueAt, double unitScale) {
    if (!has_) {
        has_ = true;
        current_ = framePixel;
        return current_;
    }
    // Follow the spot itself as it moves a little.
    QPoint best = current_;
    double bestValue = valueAt(current_.x(), current_.y());
    for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++) {
            const double v = valueAt(current_.x() + dx, current_.y() + dy);
            if (std::isnan(bestValue) ? !std::isnan(v) : better(v, bestValue)) {
                best = QPoint(current_.x() + dx, current_.y() + dy);
                bestValue = v;
            }
        }
    current_ = best;
    // Switch only to a clearly hotter (colder) spot.
    const double lead = kind_ == Maximum ? frameValue - bestValue : bestValue - frameValue;
    if (std::isnan(bestValue) || lead > threshold_ * unitScale) current_ = framePixel;
    return current_;
}

QPointF Spring::step(double dt) {
    if (dt <= 0.0) return position_;
    if (dt > kSnapAfter) {
        snap(target_);
        return position_;
    }
    // Exact solution of x'' = -ω² e - 2ω x' (e = x - target) over dt, per axis.
    const double w = kOmega, decay = std::exp(-w * dt);
    auto axis = [&](double& x, double& v, double target) {
        const double e = x - target;
        const double c = v + w * e;
        x = target + (e + c * dt) * decay;
        v = (v - w * c * dt) * decay;
    };
    double x = position_.x(), y = position_.y(), vx = velocity_.x(), vy = velocity_.y();
    axis(x, vx, target_.x());
    axis(y, vy, target_.y());
    position_ = {x, y};
    velocity_ = {vx, vy};
    return position_;
}

}  // namespace ircam::app

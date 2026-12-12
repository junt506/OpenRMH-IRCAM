// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Display-only motion of the tracker crosshairs (design §5.6). StickyExtreme keeps a crosshair on its spot while
// another spot is only marginally hotter (or colder), so a near-tie does not make it hop; Spring glides the crosshair
// to its target at the display rate. Neither touches a measurement: the label always shows the frame's extreme.
#pragma once

#include <functional>

#include <QPoint>
#include <QPointF>

namespace ircam::app {

class StickyExtreme {
public:
    enum Kind { Maximum, Minimum };
    explicit StickyExtreme(Kind kind, double thresholdCelsius = 0.1) : kind_(kind), threshold_(thresholdCelsius) {}

    // framePixel/frameValue: this frame's extreme; valueAt(x, y): this frame's temperature (NaN outside the image);
    // unitScale: TemperatureUnitScaleFactor, which scales the °C threshold into the shown unit.
    // The first call takes framePixel. Then the current pixel moves to the local extreme of its 5x5 neighbourhood, and
    // jumps to framePixel only when frameValue beats it by more than the threshold.
    QPoint update(QPoint framePixel, double frameValue, const std::function<double(int, int)>& valueAt, double unitScale);
    void reset() { has_ = false; }
    void setThreshold(double celsius) { threshold_ = celsius; }
    double threshold() const { return threshold_; }

private:
    bool better(double a, double b) const { return kind_ == Maximum ? a > b : a < b; }

    Kind kind_;
    double threshold_;
    bool has_ = false;
    QPoint current_;
};

// Critically damped (no overshoot), ω = 75 rad/s: within 2 % of a step in about 80 ms (two camera frames).
class Spring {
public:
    static constexpr double kOmega = 75.0;
    static constexpr double kSnapAfter = 0.1;  // a longer gap (a stall) snaps to the target

    void snap(QPointF p) {
        position_ = target_ = p;
        velocity_ = {};
    }
    void setTarget(QPointF p) { target_ = p; }
    QPointF step(double dtSeconds);
    QPointF position() const { return position_; }
    QPointF target() const { return target_; }

private:
    QPointF position_, target_, velocity_;
};

}  // namespace ircam::app

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "tracker_model.h"

#include <limits>
#include <span>

#include "ircam/subpixel.h"
#include "live_session.h"
#include "live_view.h"

namespace ircam::app {

int Tracker::quadrantFor(QPointF pos, QSizeF frame, int current) {
    constexpr double kHysteresis = 4.0;
    const double cx = frame.width() * 0.5, cy = frame.height() * 0.5, x = pos.x(), y = pos.y();
    auto inside = [&](int q, double m) {
        switch (q) {
            case 1: return x >= cx - m && y <= cy + m;
            case 2: return x <= cx + m && y <= cy + m;
            case 3: return x <= cx + m && y >= cy - m;
            case 4: return x >= cx - m && y >= cy - m;
            default: return false;
        }
    };
    if (current >= 1 && current <= 4 && inside(current, kHysteresis)) return current;
    int q = 0;
    for (int candidate = 1; candidate <= 4; candidate++)
        if (inside(candidate, 0.0)) q = candidate;
    return q;
}

TrackerModel::TrackerModel(LiveSession* session, QObject* parent) : QObject(parent), session_(session) {
    connect(session_, &LiveSession::frameProcessed, this, &TrackerModel::onFrame);
    connect(session_, &LiveSession::stateChanged, this, &TrackerModel::relabel);  // e.g. C/F/K while stopped
    connect(session_, &LiveSession::pipelineChanged, this, [this] {
        stickyMax_.reset();
        stickyMin_.reset();
        max_.placed_ = min_.placed_ = centre_.placed_ = false;
    });
}

void TrackerModel::setExactTracking(bool exact) {
    if (exact_ == exact) return;
    exact_ = exact;
    stickyMax_.reset();
    stickyMin_.reset();
    emit settingsChanged();
}

void TrackerModel::setStickyThreshold(double celsius) {
    threshold_ = celsius;
    stickyMax_.setThreshold(celsius);
    stickyMin_.setThreshold(celsius);
    emit settingsChanged();
}

void TrackerModel::onFrame() {
    const LiveFrame* f = session_->lastFrame();
    if (!f || f->width == 0 || f->height == 0) return;
    const LivePipeline* pipe = session_->pipeline();
    const QString& unit = session_->unit();
    const double unitScale = session_->settings().unitScale;
    const std::span<const std::uint16_t> image(f->thermal.data(), std::size_t(f->width) * f->height);
    auto valueAt = [pipe](int x, int y) {
        return x < 0 || y < 0 ? std::numeric_limits<double>::quiet_NaN() : pipe->temperatureAt(std::uint32_t(x), std::uint32_t(y));
    };
    const QSizeF frame(f->width, f->height);

    auto place = [&](Tracker& t, QPointF target) {
        if (exact_ || !t.placed_) t.spring_.snap(target);
        else t.spring_.setTarget(target);
        t.placed_ = true;
        t.quadrant_ = Tracker::quadrantFor(t.spring_.target(), frame, t.quadrant_);
        emit t.changed();
    };
    auto extreme = [&](Tracker& t, StickyExtreme& sticky, std::uint16_t mx, std::uint16_t my, double value, const char* name) {
        t.measured_ = QPointF(mx, my);
        t.label_ = LiveView::temperatureLabel(name, value, unit);
        if (exact_) {
            place(t, t.measured_);
            return;
        }
        const QPoint pixel = sticky.update(QPoint(mx, my), value, valueAt, unitScale);
        const SubPixelPoint sp = subPixelExtreme(image, f->width, f->height, std::uint32_t(pixel.x()), std::uint32_t(pixel.y()));
        place(t, QPointF(sp.x, sp.y));
    };
    extreme(max_, stickyMax_, f->maxX, f->maxY, f->maximum, "Max");
    extreme(min_, stickyMin_, f->minX, f->minY, f->minimum, "Min");
    // RMH_OpenGL_RenderCrossHairCenterLabel at FrameWidth * 0.5, height * 0.5: the corner between the four centre
    // pixels, i.e. half a pixel before the centre of pixel (w/2, h/2).
    centre_.measured_ = QPointF(f->width * 0.5 - 0.5, f->height * 0.5 - 0.5);
    centre_.label_ = LiveView::temperatureLabel("Center", f->centre, unit);
    place(centre_, centre_.measured_);
}

void TrackerModel::relabel() {
    const LiveFrame* f = session_->lastFrame();
    if (!f) return;
    const QString& unit = session_->unit();
    max_.label_ = LiveView::temperatureLabel("Max", f->maximum, unit);
    min_.label_ = LiveView::temperatureLabel("Min", f->minimum, unit);
    centre_.label_ = LiveView::temperatureLabel("Center", f->centre, unit);
    emit max_.changed();
    emit min_.changed();
    emit centre_.changed();
}

void TrackerModel::advance(double dt) {
    const LiveSession::Tracking& on = session_->tracking();
    const bool have = session_->lastFrame() != nullptr;
    auto step = [&](Tracker& t, bool visible) {
        const QPointF before = t.spring_.position();
        if (!exact_) t.spring_.step(dt);
        const bool show = visible && have && t.placed_;
        if (t.visible_ != show || t.spring_.position() != before) {
            t.visible_ = show;
            emit t.changed();
        }
    };
    step(max_, on.maximum);
    step(min_, on.minimum);
    step(centre_, on.centre);
}

}  // namespace ircam::app

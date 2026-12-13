// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "measurement_model.h"

#include "element_geometry.h"
#include "undo_history.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "ircam/text_format.h"
#include "live_session.h"
#include "live_view.h"
#include "status_log.h"

namespace ircam::app {
namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

bool validKind(int kind) { return kind >= 0 && kind <= 2; }  // Spot, Line, Roi; QML may pass anything

QString elementName(int kind, int index) {
    switch (kind) {
        case 0: return QStringLiteral("TM%1").arg(index + 1);
        case 1: return QStringLiteral("Line %1").arg(index + 1);
        default: return QStringLiteral("ROI %1").arg(index + 1);
    }
}

QString valueText(double v) { return std::isnan(v) ? QStringLiteral("--") : QString::fromStdString(formatDotNetFixed(v, 3)); }

}  // namespace

MeasurementModel::MeasurementModel(LiveSession* session, StatusLog* log, QObject* parent)
    : QObject(parent), session_(session), log_(log) {
    connect(session_, &LiveSession::frameSizeChanged, this, &MeasurementModel::clampTo);  // before frameProcessed
    connect(session_, &LiveSession::frameProcessed, this, &MeasurementModel::refresh);
    connect(session_, &LiveSession::stateChanged, this, &MeasurementModel::refresh);  // e.g. C/F/K while stopped
}

QSize MeasurementModel::frameSize() const { return session_->frameSize(); }

QPointF MeasurementModel::clampPoint(QPointF p) const {
    const QSize s = frameSize();
    return {std::clamp(p.x(), 0.0, double(s.width() - 1)), std::clamp(p.y(), 0.0, double(s.height() - 1))};
}

QSizeF MeasurementModel::minimumRoiSize() const { return minimumRectSize(frameSize()); }

QRectF MeasurementModel::clampRect(QRectF r) const { return keepRectInFrame(r, frameSize()); }

void MeasurementModel::clampTo(QSize frame) {
    const QSize keep = frame;
    auto pt = [&](QPointF p) {
        return QPointF(std::clamp(p.x(), 0.0, double(keep.width() - 1)), std::clamp(p.y(), 0.0, double(keep.height() - 1)));
    };
    for (Spot& s : spots_) s.pos = pt(s.pos);
    for (Line& l : lines_) {
        l.p0 = pt(l.p0);
        l.p1 = pt(l.p1);
    }
    for (Roi& r : rois_) r.rect = keepRectInFrame(r.rect, keep);
    touched();
}

int MeasurementModel::add(int kindValue) {
    if (!validKind(kindValue)) return -1;
    const auto kind = static_cast<ElementKind>(kindValue);
    const QSize s = frameSize();
    const double cx = s.width() * 0.5, cy = s.height() * 0.5;
    int index = -1;
    auto firstFree = [&](auto& elements) {
        for (int i = 0; i < int(elements.size()); i++)
            if (!elements[std::size_t(i)].active) return i;
        return -1;
    };
    const int free = kind == ElementKind::Spot ? firstFree(spots_) : kind == ElementKind::Line ? firstFree(lines_) : firstFree(rois_);
    if (free >= 0) checkpoint(QStringLiteral("add ") + elementName(kindValue, free));
    switch (kind) {
        case ElementKind::Spot:
            index = firstFree(spots_);
            if (index < 0) {
                log_->writeLine("Maximum Number Of Temperature Measurements Reached!", StatusType::Warning);
                break;
            }
            spots_[std::size_t(index)] = Spot{true, QPointF(cx, cy), kNaN, {}};
            break;
        case ElementKind::Line:
            index = firstFree(lines_);
            if (index < 0) {
                log_->writeLine("Maximum Number Of Lines Reached!", StatusType::Warning);
                break;
            }
            lines_[std::size_t(index)] = Line{true, QPointF(cx - 50, cy), QPointF(cx + 50, cy), {}, {}, {}};
            break;
        case ElementKind::Roi: {
            index = firstFree(rois_);
            if (index < 0) {
                log_->writeLine("Maximum Number Of ROI Reached!", StatusType::Warning);
                break;
            }
            // InitialRectWidth = 48 x ((w/384 + h/288) / 2); InitialRectHeight = width x h/w.
            const double w = 48.0 * ((s.width() / 384.0 + s.height() / 288.0) * 0.5);
            rois_[std::size_t(index)] = Roi{true, QRectF(10, 10, w, w * s.height() / s.width()), {}, {}, {}};
            break;
        }
    }
    refused_[std::size_t(kind)] = index < 0;
    if (index >= 0) orderOf(kind).push_back(index);
    refresh();
    return index;
}

void MeasurementModel::remove(int kindValue, int index) {
    if (!validKind(kindValue)) return;
    const auto kind = static_cast<ElementKind>(kindValue);
    auto& order = orderOf(kind);
    if (std::find(order.begin(), order.end(), index) != order.end()) checkpoint(QStringLiteral("delete ") + elementName(kindValue, index));
    order.erase(std::remove(order.begin(), order.end(), index), order.end());
    switch (kind) {
        case ElementKind::Spot: if (index >= 0 && index < kMaxSpots) spots_[std::size_t(index)].active = false; break;
        case ElementKind::Line: if (index >= 0 && index < kMaxLines) lines_[std::size_t(index)].active = false; break;
        case ElementKind::Roi: if (index >= 0 && index < kMaxRois) rois_[std::size_t(index)].active = false; break;
    }
    if (selected_[std::size_t(kind)] == index) selected_[std::size_t(kind)] = -1;
    refused_[std::size_t(kind)] = false;
    touched();
}

void MeasurementModel::removeAll(int kind) {
    if (!validKind(kind)) return;
    const std::vector<int> all = orderOf(static_cast<ElementKind>(kind));
    if (all.empty()) return;
    static const char* const names[] = {"spots", "lines", "ROIs"};
    checkpoint(QStringLiteral("delete all ") + QLatin1String(names[kind]));
    undoDepth_++;
    for (int i : all) remove(kind, i);
    undoDepth_--;
}

void MeasurementModel::removeAllElements() {
    if (order_[0].empty() && order_[1].empty() && order_[2].empty()) return;
    checkpoint(QStringLiteral("delete all"));
    undoDepth_++;
    for (int k = 0; k < 3; k++) removeAll(k);
    undoDepth_--;
}

void MeasurementModel::checkpoint(const QString& what) {
    if (undo_ && undoDepth_ == 0) undo_->checkpoint(what);
}

MeasurementModel::State MeasurementModel::state() const {
    State st;
    for (int i = 0; i < kMaxSpots; i++) {
        st.spotOn[std::size_t(i)] = spots_[std::size_t(i)].active;
        st.spotPos[std::size_t(i)] = spots_[std::size_t(i)].pos;
    }
    for (int i = 0; i < kMaxLines; i++) {
        st.lineOn[std::size_t(i)] = lines_[std::size_t(i)].active;
        st.lineP0[std::size_t(i)] = lines_[std::size_t(i)].p0;
        st.lineP1[std::size_t(i)] = lines_[std::size_t(i)].p1;
    }
    for (int i = 0; i < kMaxRois; i++) {
        st.roiOn[std::size_t(i)] = rois_[std::size_t(i)].active;
        st.roiRect[std::size_t(i)] = rois_[std::size_t(i)].rect;
    }
    st.colours = {spotSelected_, spotPassive_, lineSelected_, linePassive_, roiSelected_, roiPassive_,
                  maxColour_, minColour_, centreColour_, labelColour_, labelBackgroundColour_};
    st.labelBackground = labelBackground_;
    st.classicColours = classicColours_;
    st.zOrder = zOrder_;
    st.order = order_;
    st.selected = selected_;
    return st;
}

void MeasurementModel::restore(const State& st) {
    for (int i = 0; i < kMaxSpots; i++) {
        spots_[std::size_t(i)].active = st.spotOn[std::size_t(i)];
        spots_[std::size_t(i)].pos = st.spotPos[std::size_t(i)];
    }
    for (int i = 0; i < kMaxLines; i++) {
        lines_[std::size_t(i)].active = st.lineOn[std::size_t(i)];
        lines_[std::size_t(i)].p0 = st.lineP0[std::size_t(i)];
        lines_[std::size_t(i)].p1 = st.lineP1[std::size_t(i)];
    }
    for (int i = 0; i < kMaxRois; i++) {
        rois_[std::size_t(i)].active = st.roiOn[std::size_t(i)];
        rois_[std::size_t(i)].rect = st.roiRect[std::size_t(i)];
    }
    if (st.colours.size() == 11) {
        QColor* targets[] = {&spotSelected_, &spotPassive_, &lineSelected_, &linePassive_, &roiSelected_, &roiPassive_,
                             &maxColour_, &minColour_, &centreColour_, &labelColour_, &labelBackgroundColour_};
        for (std::size_t i = 0; i < 11; i++) *targets[i] = st.colours[i];
    }
    labelBackground_ = st.labelBackground;
    classicColours_ = st.classicColours;
    zOrder_ = st.zOrder;
    order_ = st.order;
    selected_ = st.selected;
    refused_ = {};
    clampTo(frameSize());  // a frame of another size since: back inside it
    refresh();
}

void MeasurementModel::bringToFront(int kindValue, int index) {
    if (!validKind(kindValue)) return;
    const auto kind = static_cast<ElementKind>(kindValue);
    auto& order = orderOf(kind);
    const auto it = std::find(order.begin(), order.end(), index);
    if (it == order.end()) return;
    order.erase(it);
    order.push_back(index);
    selected_[std::size_t(kind)] = index;
    touched();
}

QVariantList MeasurementModel::order(int kind) const {
    QVariantList out;
    if (!validKind(kind)) return out;
    for (int i : order_[std::size_t(kind)]) out << i;
    return out;
}

int MeasurementModel::count(ElementKind kind) const {
    return validKind(int(kind)) ? int(order_[std::size_t(kind)].size()) : 0;
}

void MeasurementModel::moveSpot(int index, QPointF pos) {
    if (index < 0 || index >= kMaxSpots || !spots_[std::size_t(index)].active) return;
    spots_[std::size_t(index)].pos = clampPoint(pos);
    refresh();
}

void MeasurementModel::moveLine(int index, QPointF p0, QPointF p1) {
    if (index < 0 || index >= kMaxLines || !lines_[std::size_t(index)].active) return;
    lines_[std::size_t(index)].p0 = clampPoint(p0);
    lines_[std::size_t(index)].p1 = clampPoint(p1);
    refresh();
}

void MeasurementModel::setRoi(int index, QRectF rect) {
    if (index < 0 || index >= kMaxRois || !rois_[std::size_t(index)].active) return;
    rois_[std::size_t(index)].rect = clampRect(rect);
    refresh();
}

void MeasurementModel::setCursorEnabled(bool on) {
    cursorEnabled_ = on;
    if (!on) cursorValid_ = false;
    refresh();
}

void MeasurementModel::setCursor(QPointF pos) {
    cursorPos_ = clampPoint(pos);
    cursorValid_ = cursorEnabled_;
    refresh();
}

void MeasurementModel::clearCursor() {
    cursorValid_ = false;
    touched();
}

void MeasurementModel::setLabelBackground(bool on) {
    labelBackground_ = on;
    touched();
}

void MeasurementModel::refresh() {
    const LiveFrame* f = session_->lastFrame();
    LivePipeline* pipe = session_->pipeline();
    const QString& unit = session_->unit();
    const float scale = session_->settings().unitScale, offset = session_->settings().unitOffset;
    const bool have = f && pipe && f->width > 0 && f->height > 0;
    auto* raw = have ? const_cast<unsigned short*>(f->thermal.data()) : nullptr;
    for (int i = 0; i < kMaxSpots; i++) {
        Spot& s = spots_[std::size_t(i)];
        if (!s.active) continue;
        s.value = have ? spotTemperature(pipe->camera(), raw, f->width, f->height, s.pos.x(), s.pos.y(), scale, offset) : kNaN;
        s.label = QStringLiteral("TM%1: ").arg(i + 1) + valueText(s.value) + (std::isnan(s.value) ? QString() : QStringLiteral(" ") + unit);
    }
    for (Line& l : lines_) {
        if (!l.active) continue;
        if (have) {
            const LineSpecs spec = linePixelCoordinates(float(l.p0.x()), float(l.p0.y()), float(l.p1.x()), float(l.p1.y()));
            l.stats = lineStatistics(pipe->camera(), raw, spec, 0.0, f->width, f->height, double(f->width) / f->height, scale, offset);
            l.maxLabel = LiveView::temperatureLabel("Max", l.stats.max, unit);
            l.minLabel = LiveView::temperatureLabel("Min", l.stats.min, unit);
        } else {
            l.stats = {};
            l.maxLabel = l.minLabel = QString();
        }
    }
    for (Roi& r : rois_) {
        if (!r.active) continue;
        if (have) {
            r.stats = roiStatistics(pipe->camera(), raw, f->width, f->height, r.rect.x(), r.rect.y(), r.rect.width(), r.rect.height(), scale, offset);
            r.maxLabel = LiveView::temperatureLabel("Max", r.stats.max, unit);
            r.minLabel = LiveView::temperatureLabel("Min", r.stats.min, unit);
        } else {
            r.stats = {};
            r.maxLabel = r.minLabel = QString();
        }
    }
    if (session_->splitView() && have) {
        const QRectF z = session_->zoomBox();
        const RoiStatistics st = roiStatistics(pipe->camera(), raw, f->width, f->height, z.x(), z.y(), z.width(), z.height(), scale, offset);
        zoom_ = {{QStringLiteral("max"), st.max},
                 {QStringLiteral("min"), st.min},
                 {QStringLiteral("maxPos"), QPointF(st.maxX, st.maxY)},
                 {QStringLiteral("minPos"), QPointF(st.minX, st.minY)},
                 {QStringLiteral("maxLabel"), LiveView::temperatureLabel("Max", st.max, unit)},
                 {QStringLiteral("minLabel"), LiveView::temperatureLabel("Min", st.min, unit)}};
    } else {
        zoom_.clear();
    }
    if (cursorEnabled_ && cursorValid_ && have) {
        const double t = spotTemperature(pipe->camera(), raw, f->width, f->height, cursorPos_.x(), cursorPos_.y(), scale, offset);
        // "Temp: 23.456 °C: X: 100 Y: 80", as RMH_OpenGL_RenderStringOnTexture draws the cursor label.
        cursorLabel_ = LiveView::temperatureLabel("Temp", t, unit) +
                       QStringLiteral(": X: %1 Y: %2").arg(int(cursorPos_.x())).arg(int(cursorPos_.y()));
        cursorValue_ = t;
    } else {
        cursorLabel_.clear();
        cursorValue_ = std::numeric_limits<double>::quiet_NaN();
    }
    touched();
}

void MeasurementModel::touched() {
    revision_++;
    emit changed();
}

QColor MeasurementModel::distinctColour(int index) {
    static const QColor colours[kMaxSpots] = {QColor(0xd4, 0xff, 0x3a), QColor(0xff, 0x3a, 0xd4), QColor(0x3a, 0xe8, 0xff),
                                              QColor(0xff, 0xe8, 0x3a), QColor(0xff, 0x9a, 0x3a), QColor(0xff, 0xff, 0xff),
                                              QColor(0xff, 0x7a, 0xa8), QColor(0x6a, 0xb8, 0xff), QColor(0x6a, 0xff, 0xb8),
                                              QColor(0xb4, 0x8c, 0xff)};
    return colours[((index % kMaxSpots) + kMaxSpots) % kMaxSpots];
}

double MeasurementModel::cursorValue() const {
    return cursorEnabled_ && cursorValid_ ? cursorValue_ : std::numeric_limits<double>::quiet_NaN();
}

QVariantMap MeasurementModel::spot(int index) const {
    if (index < 0 || index >= kMaxSpots) return {};
    const Spot& s = spots_[std::size_t(index)];
    return {{QStringLiteral("active"), s.active},
            {QStringLiteral("pos"), s.pos},
            {QStringLiteral("value"), s.value},
            {QStringLiteral("label"), s.label},
            {QStringLiteral("selected"), selected_[0] == index},
            {QStringLiteral("colour"), classicColours_ ? (selected_[0] == index ? spotSelected_ : spotPassive_) : distinctColour(index)}};
}

QVariantMap MeasurementModel::line(int index) const {
    if (index < 0 || index >= kMaxLines) return {};
    const Line& l = lines_[std::size_t(index)];
    return {{QStringLiteral("active"), l.active},
            {QStringLiteral("p0"), l.p0},
            {QStringLiteral("p1"), l.p1},
            {QStringLiteral("max"), l.stats.max},
            {QStringLiteral("min"), l.stats.min},
            {QStringLiteral("average"), l.stats.average},
            {QStringLiteral("maxPos"), QPointF(l.stats.maxX, l.stats.maxY)},
            {QStringLiteral("minPos"), QPointF(l.stats.minX, l.stats.minY)},
            {QStringLiteral("maxLabel"), l.maxLabel},
            {QStringLiteral("minLabel"), l.minLabel},
            {QStringLiteral("colour"), selected_[1] == index ? lineSelected_ : linePassive_}};
}

QVariantMap MeasurementModel::roi(int index) const {
    if (index < 0 || index >= kMaxRois) return {};
    const Roi& r = rois_[std::size_t(index)];
    return {{QStringLiteral("active"), r.active},
            {QStringLiteral("rect"), r.rect},
            {QStringLiteral("title"), QStringLiteral("ROI %1").arg(index + 1)},
            {QStringLiteral("max"), r.stats.max},
            {QStringLiteral("min"), r.stats.min},
            {QStringLiteral("average"), r.stats.average},
            {QStringLiteral("maxPos"), QPointF(r.stats.maxX, r.stats.maxY)},
            {QStringLiteral("minPos"), QPointF(r.stats.minX, r.stats.minY)},
            {QStringLiteral("maxLabel"), r.maxLabel},
            {QStringLiteral("minLabel"), r.minLabel},
            {QStringLiteral("colour"), selected_[2] == index ? roiSelected_ : roiPassive_}};
}

}  // namespace ircam::app

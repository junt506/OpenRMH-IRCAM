// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "temperature_tape_item.h"

#include "ircam/text_format.h"

#include <QFontMetricsF>

#include <algorithm>
#include <cmath>

#include <QImage>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QWheelEvent>

#include <RMH_MathConversions_Core.h>

#include "colorbar_widget.h"
#include "live_session.h"

namespace ircam::app {
namespace {

constexpr double kPad = ColorBarModel::kPadding, kBar = ColorBarModel::kPixelHeight;
constexpr double kStripX0 = 9.0, kStripW = 4.0;  // ColorBarX0TexturePos, ColorBarTextureWidth
const QColor kLime(0xd4, 0xff, 0x3a), kText(0xe9, 0xeb, 0xe4), kDim(0x9a, 0xa0, 0x8f), kCharcoal(0x14, 0x15, 0x13);

QColor paletteColour(const PaletteTable& p, int i) {
    auto c = [&](int ch) { return int(std::lround(p.rgb[ch][i] * 255.0 / 65535.0)); };
    return {c(0), c(1), c(2)};
}

}  // namespace

TemperatureTapeItem::TemperatureTapeItem(QQuickItem* parent) : QQuickPaintedItem(parent) {
    setAcceptedMouseButtons(Qt::AllButtons);  // TexturePanel_MouseDown fires for any button
    setAntialiasing(true);
}

void TemperatureTapeItem::setSession(LiveSession* session) {
    if (session_ == session) return;
    if (session_) disconnect(session_, nullptr, this, nullptr);
    session_ = session;
    if (session_) {
        connect(session_, &LiveSession::frameProcessed, this, [this] { update(); });
        connect(session_, &LiveSession::stateChanged, this, [this] { update(); });
        connect(session_, &LiveSession::pipelineChanged, this, [this] { update(); });
    }
    emit sessionChanged();
    update();
}

ColorBarModel& TemperatureTapeItem::model() {
    return session_ && session_->pipeline() ? session_->pipeline()->colorBar() : own_;
}
const ColorBarModel& TemperatureTapeItem::model() const {
    return const_cast<TemperatureTapeItem*>(this)->model();
}

QString TemperatureTapeItem::unit() const { return session_ ? session_->unit() : QStringLiteral("°C"); }

QStringList TemperatureTapeItem::tickLabels() const {
    QStringList out;
    const unsigned minor = unsigned(std::clamp(minorTicks_, 0, 18));
    for (const auto& t : model().labels(minor, unit().toStdString()).ticks) out << QString::fromStdString(t);
    // Balanced contrast: the ticks stay evenly spaced, labelled with the temperature that falls at each.
    const LiveFrame* f = session_ ? session_->lastFrame() : nullptr;
    if (f && f->balancedLevels.size() >= 2 && out.size() >= 2) {
        const auto& lv = f->balancedLevels;
        const int n = int(out.size());
        for (int i = 0; i < n; i++) {
            const double p = (1.0 - double(i) / (n - 1)) * double(lv.size() - 1);  // top = hottest
            const std::size_t k = std::min(std::size_t(p), lv.size() - 2);
            const double v = lv[k] + (lv[k + 1] - lv[k]) * (p - double(k));
            const bool end = i == 0 || i == n - 1;
            out[i] = QString::fromStdString(formatDotNetFixed(v, end ? 2 : 1)) + QStringLiteral(" ") + unit();
        }
    }
    return out;
}

bool TemperatureTapeItem::tagsShown() const {
    const LiveFrame* f = session_ ? session_->lastFrame() : nullptr;
    return !(f && !f->balancedLevels.empty());
}

QPointF TemperatureTapeItem::unitsToItem(double ux, double uy) const { return {ux * width() / kUnitsWide, uy * height() / kUnitsHigh}; }

QPointF TemperatureTapeItem::itemToUnits(QPointF p) const {
    // RMH_OpenGL_TranslateOverlayPanelMouseX/YPosToTextureX/YPos.
    auto translate = [](double v, double units, double size) {
        return double(RMH_Math_Round(std::clamp(v * (units / std::max(1.0, size)), 0.0, units)));
    };
    return {translate(p.x(), kUnitsWide, width()), translate(p.y(), kUnitsHigh, height())};
}

void TemperatureTapeItem::paint(QPainter* p) {
    const ColorBarModel& m = model();
    const double W = width(), H = height();
    auto X = [&](double u) { return u * W / kUnitsWide; };
    auto Y = [&](double u) { return u * H / kUnitsHigh; };
    p->fillRect(QRectF(0, 0, W, H), QColor(0x14, 0x15, 0x13, 185));

    // The formatted palette strip (and the dual one over its left half), one sample per device row.
    const LiveFrame* f = session_ ? session_->lastFrame() : nullptr;
    const LiveViewSettings* s = session_ ? &session_->settings() : nullptr;
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    auto strip = [&](const PaletteTable* pal, bool inverted, double widthUnits) {
        const QRectF area(X(kStripX0), 0.0, X(widthUnits), H);
        QImage column(1, std::max(1, int(std::lround(H * dpr))), QImage::Format_RGB32);
        column.fill(QColor(0x22, 0x23, 0x20));
        for (int row = 0; row < column.height(); ++row) {
            const int i = colorBarPaletteIndex((row + 0.5) / dpr, H, inverted);
            if (i >= 0 && pal) column.setPixelColor(0, row, paletteColour(*pal, i));
        }
        p->drawImage(area, column);
    };
    strip(f ? f->livePalette : nullptr, s && s->invertLive, kStripW);
    if (f && s && s->dualPaletteEnabled && f->dualPalette) strip(f->dualPalette, s->invertDual, kStripW / 2.0);

    // Ticks and labels.
    QFont numbers(QStringLiteral("Martian Mono"));
    numbers.setPixelSize(10);
    p->setFont(numbers);
    const QStringList labels = tickLabels();
    const int ticks = int(labels.size());
    const double tickX = X(kStripX0 + kStripW + 1.0), top = Y(kPad), bottom = Y(kPad + kBar);
    p->setPen(QPen(kDim, 1.0));
    p->drawLine(QPointF(tickX, top), QPointF(tickX, bottom));
    for (int i = 0; i < ticks; ++i) {
        const bool major = i == 0 || i == ticks - 1;
        const double y = ticks > 1 ? top + (bottom - top) * i / (ticks - 1) : top;
        p->setPen(QPen(major ? kLime : kDim, 1.0));
        p->drawLine(QPointF(tickX, y), QPointF(tickX + (major ? 8 : 5), y));
        p->setPen(major ? kLime : kText);
        p->drawText(QPointF(tickX + 11, y + 3.5), labels.at(i));
    }

    // MAX / MIN / Center arrows and the out-of-range triangles, per range mode (as ColorBarWidget::paintEvent).
    const float maxY = f ? m.arrowY(float(f->maximum)) : 0.0f, minY = f ? m.arrowY(float(f->minimum)) : 0.0f;
    const float cntY = f ? m.arrowY(float(f->centre)) : 0.0f;
    const float top8 = float(kPad), bottom8 = float(kPad + kBar);
    bool showTop = false, showBottom = false;
    auto arrow = [&](float yUnits, const QString& label) {
        const double y = Y(yUnits), x0 = X(kStripX0) - 2;
        QPainterPath path;
        path.moveTo(x0, y);
        path.lineTo(x0 - 7, y - 4);
        path.lineTo(x0 - 7, y + 4);
        path.closeSubpath();
        p->fillPath(path, kLime);
        p->setPen(kLime);
        p->drawText(QPointF(2, y - 6), label);
    };
    if (f) {
        const ColorBarModel::RangeFlags fl = m.rangeFlags();
        auto maxArrow = [&] {
            if (maxY < top8) showTop = true;
            else if (maxY < bottom8) arrow(maxY, QStringLiteral("MAX"));
            else showBottom = true;
        };
        auto minArrow = [&] {
            if (minY > bottom8) showBottom = true;
            else if (minY > top8) arrow(minY, QStringLiteral("MIN"));
            else showTop = true;
        };
        if (fl.manual && !fl.manualHigh && !fl.manualLow) { maxArrow(); minArrow(); }
        else if (!fl.manual && fl.manualHigh && !fl.manualLow) maxArrow();
        else if (!fl.manual && !fl.manualHigh && fl.manualLow) minArrow();
        if (centreArrow_) {
            if (cntY > top8 && cntY < bottom8) arrow(cntY, QStringLiteral("Center"));
            else if (cntY <= top8) showTop = true;
            else showBottom = true;
        }
    }
    auto triangle = [&](double y0, double h) {
        QPainterPath path;
        path.moveTo(X(4), Y(y0));
        path.lineTo(X(6), Y(y0 + h));
        path.lineTo(X(2), Y(y0 + h));
        path.closeSubpath();
        p->fillPath(path, kLime);
    };
    if (showTop) triangle(3, 4);
    if (showBottom) triangle(kBar + kPad + 3, -4);

    // The movable MAX/MIN tags: lime arrows pointing at the strip, with their labels in charcoal.
    const ColorBarModel::Labels tagLabels = m.labels(unsigned(std::clamp(minorTicks_, 0, 18)), unit().toStdString());
    QFont small(QStringLiteral("Martian Mono"));
    small.setPixelSize(tagFontPixels());
    auto tag = [&](int id, const QString& text) {
        // The body comes from tagRect (room for the text, inside the tape); the arrow points at the strip as the
        // original's tag does (ColorBarModel::kTagX0).
        const QRectF body = tagRect(id);
        const double tip = X(ColorBarModel::kTagX0 - ColorBarModel::kTagX0Offset);
        QPainterPath path;
        path.moveTo(tip, body.center().y());
        path.lineTo(body.right(), body.top());
        path.lineTo(body.left(), body.top());
        path.lineTo(body.left(), body.bottom());
        path.lineTo(body.right(), body.bottom());
        path.closeSubpath();
        p->fillPath(path, kLime);
        p->setFont(small);
        p->setPen(kCharcoal);
        p->drawText(body, Qt::AlignCenter, text);
    };
    if (tagsShown()) {
        tag(ColorBarModel::kMaxTag, QString::fromStdString(tagLabels.maxTag));
        tag(ColorBarModel::kMinTag, QString::fromStdString(tagLabels.minTag));
    }
}

QString TemperatureTapeItem::tagText(int tag) const {
    const ColorBarModel::Labels labels = model().labels(unsigned(std::clamp(minorTicks_, 0, 18)), unit().toStdString());
    return QString::fromStdString(tag == ColorBarModel::kMaxTag ? labels.maxTag : labels.minTag);
}

QRectF TemperatureTapeItem::tagRect(int tag) const {
    const double W = width(), H = height();
    if (W <= 0 || H <= 0) return {};
    auto X = [&](double u) { return u * W / kUnitsWide; };
    auto Y = [&](double u) { return u * H / kUnitsHigh; };
    QFont small(QStringLiteral("Martian Mono"));
    small.setPixelSize(tagFontPixels());
    const QFontMetricsF fm(small);
    // The body starts 2 px inside the tape and holds its text ("MAX", or a temperature once moved) with 3 px on each
    // side (6 for "MAX"), leaving at least 6 px of arrow before the tip that points at the strip; at least the
    // original's height and the text's with 2 px to spare, centred on the tag's position.
    const double left = 2.0;
    const double tip = X(ColorBarModel::kTagX0 - ColorBarModel::kTagX0Offset);
    const double wanted = std::max(std::ceil(fm.horizontalAdvance(tagText(tag))) + 6.0, std::ceil(fm.horizontalAdvance(QStringLiteral("MAX"))) + 12.0);
    const double width = std::min(wanted, tip - 6.0 - left);
    const double height = std::max(Y(ColorBarModel::kTagHeight), fm.height() + 4.0);
    const double y = Y(model().tagY(tag));
    return {left, y - height / 2.0, width, height};
}

void TemperatureTapeItem::mousePressEvent(QMouseEvent* e) {
    if (!tagsShown()) {  // Balanced: no tags to drag
        e->accept();
        return;
    }
    const QPointF u = itemToUnits(e->position());
    model().mouseDown(u.x(), u.y());
    e->accept();
}

void TemperatureTapeItem::mouseMoveEvent(QMouseEvent* e) {
    ColorBarModel& m = model();
    const bool moving = m.tagBeingMoved();
    const QPointF u = itemToUnits(e->position());
    m.mouseMove(u.x(), u.y());
    if (moving || m.tagBeingMoved()) {
        update();
        emit rangeChanged();
    }
}

void TemperatureTapeItem::mouseReleaseEvent(QMouseEvent* e) {
    model().mouseUp();
    e->accept();
}

void TemperatureTapeItem::wheelEvent(QWheelEvent* e) {
    const int delta = e->angleDelta().y();
    if (delta == 0) return;
    model().wheel(delta, itemToUnits(e->position()).y());
    update();
    emit rangeChanged();
}

}  // namespace ircam::app

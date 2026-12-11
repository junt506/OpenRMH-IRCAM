// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "colorbar_widget.h"

#include <algorithm>
#include <cmath>

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <RMH_MathConversions_Core.h>

namespace ircam::app {
namespace {

constexpr double kPad = ColorBarModel::kPadding;          // ColorBarPanelTexturePadding
constexpr double kBarHeight = ColorBarModel::kPixelHeight;  // ColorBarPixelHeight
constexpr double kBarX0 = 9.0, kBarWidth = 4.0;           // ColorBarX0TexturePos, ColorBarTextureWidth
constexpr double kTickOffset = 1.0;                       // TickLineColorBarOffset
constexpr double kMajorTick = 0.5, kMinorTick = 0.3;      // ColorBarMajor/MinorTickLength (fixed)
constexpr double kTickLabelX = 0.5, kTickLabelY = 0.8;    // TickLabelX/YOffset (fixed)
constexpr double kTagLabelX = 4.0, kTagLabelY = 0.7;      // TagLabelX/YOffset (fixed)
constexpr unsigned kMaxTicks = 20;                        // _ColorBarMaxNumberOfTicks
// ColorBarTexture_u: the strip's texture coordinates run 0..16384 / (8 + 16384 + 8).
constexpr float kTextureU = 16384.0f / ((8.0f + 16384.0f) + 8.0f);

QColor paletteColour(const PaletteTable& p, int i) {
    auto c = [&](int ch) { return int(std::lround(p.rgb[ch][i] * 255.0 / 65535.0)); };
    return {c(0), c(1), c(2)};
}

}  // namespace

ColorBarWidget::ColorBarWidget(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(false);
}

void ColorBarWidget::setModel(ColorBarModel* model) {
    model_ = model ? model : &own_;
    update();
}

void ColorBarWidget::setState(const State& state) {
    state_ = state;
    auto copy = [](const PaletteTable* from, std::unique_ptr<PaletteTable>& to) {
        if (!from) { to.reset(); return; }
        if (!to) to = std::make_unique<PaletteTable>();
        *to = *from;
    };
    copy(state.livePalette, live_);
    copy(state.dualPalette, dual_);
    state_.livePalette = live_.get();
    state_.dualPalette = dual_.get();
    update();
}

QPointF ColorBarWidget::toPixels(double textureX, double textureY) const {
    return {textureX * width() / kTextureWidth, textureY * height() / kTextureHeight};
}

QPointF ColorBarWidget::mouseToTexture(QPointF p) const {
    // RMH_OpenGL_TranslateOverlayPanelMouseX/YPosToTextureX/YPos.
    auto translate = [](double v, double texture, double panel) {
        double t = v * (texture / panel);
        t = std::clamp(t, 0.0, texture);
        return double(RMH_Math_Round(t));
    };
    return {translate(p.x(), kTextureWidth, std::max(1, width())), translate(p.y(), kTextureHeight, std::max(1, height()))};
}

int colorBarPaletteIndex(double y, double height, bool inverted) {
    const double top = kPad * height / ColorBarWidget::kTextureHeight;
    const double bottom = (kPad + kBarHeight) * height / ColorBarWidget::kTextureHeight;
    const double t = (y - top) / (bottom - top);  // 0 at the top edge, 1 at the bottom edge
    if (t < 0.0 || t >= 1.0) return -1;
    // Not inverted: the top vertices carry v = u, the bottom ones v = 0; inverted swaps them.
    const float v = static_cast<float>(inverted ? kTextureU * t : kTextureU * (1.0 - t));
    return std::clamp(static_cast<int>(std::floor(v * 16384.0f)), 0, 16383);
}

int ColorBarWidget::paletteIndexAt(double y, bool inverted) const { return colorBarPaletteIndex(y, height(), inverted); }


void ColorBarWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor(35, 35, 35));  // glClearColor(0.13725, ...)
    const ColorBarModel& m = *model_;
    const double W = width(), H = height();
    auto X = [&](double u) { return u * W / kTextureWidth; };
    auto Y = [&](double u) { return u * H / kTextureHeight; };

    // Palette strip (RMH_OpenGL_RenderColorBarPalette), the dual palette over its left half.
    // Sampled once per device pixel row (fractional scale factors would leave seams between 1 px logical rows).
    const qreal dpr = devicePixelRatioF();
    auto strip = [&](const PaletteTable* pal, bool inverted, double widthUnits) {
        if (!pal) return;
        const QRectF area(X(kBarX0), 0.0, X(widthUnits), H);
        QImage column(1, std::max(1, int(std::lround(H * dpr))), QImage::Format_RGB32);
        column.fill(QColor(35, 35, 35));
        for (int row = 0; row < column.height(); ++row) {
            const int i = paletteIndexAt((row + 0.5) / dpr, inverted);
            if (i >= 0) column.setPixelColor(0, row, paletteColour(*pal, i));
        }
        p.drawImage(area, column);
    };
    strip(state_.livePalette, state_.invertLive, kBarWidth);
    if (state_.dualEnabled) strip(state_.dualPalette, state_.invertDual, kBarWidth / 2.0);

    QFont font(QStringLiteral("Arial"));
    font.setPixelSize(12);
    font.setBold(true);
    p.setFont(font);
    auto text = [&](double x, double y, const QString& s, const QColor& c) {
        p.setPen(c);
        p.drawText(QPointF(x, y), s);
    };

    // Tick line, ticks and labels (RMH_OpenGL_RenderColorBarTickLinesAndLabels / ...Labels).
    const unsigned minor = std::min(state_.minorTicks, kMaxTicks - 2);
    const ColorBarModel::Labels labels = m.labels(minor, state_.unit.toStdString());
    const double tickX = X(kBarX0 + kBarWidth + kTickOffset), tickTop = Y(kPad), tickBottom = Y(kPad + kBarHeight);
    const double step = (tickBottom - tickTop) / (minor + 1);
    p.setPen(tickColor);
    p.drawLine(QPointF(tickX, tickTop), QPointF(tickX, tickBottom));
    for (unsigned i = 0; i <= minor + 1; ++i) {
        const bool major = i == 0 || i == minor + 1;
        const double y = i == minor + 1 ? tickBottom : tickTop + step * i;
        const double len = fixedX(major ? kMajorTick : kMinorTick);
        p.setPen(tickColor);
        p.drawLine(QPointF(tickX, y), QPointF(tickX + len, y));
        const double ly = y + fixedY(kTickLabelY) + (i == 0 ? fixedY(1.0) : i == minor + 1 ? -fixedY(1.0) : 0.0);
        if (i < labels.ticks.size())
            text(tickX + len + fixedX(kTickLabelX), ly, QString::fromStdString(labels.ticks[i]), tickColor);
    }

    // Arrows (RMH_OpenGL_RenderArrowWithLabel) and the out-of-range indicators, per range mode.
    auto arrow = [&](double yUnits, double length, double head, const QString& label, const QColor& line,
                     const QColor& labelColour) {
        const double x0 = X(ColorBarModel::kTagX0 - 1.0), y0 = Y(yUnits), l = X(length);
        p.setPen(line);
        p.drawLine(QPointF(x0, y0), QPointF(x0 - l, y0));
        p.drawLine(QPointF(x0, y0), QPointF(x0 - l / head, y0 - fixedY(1.0)));
        p.drawLine(QPointF(x0, y0), QPointF(x0 - l / head, y0 + fixedY(1.0)));
        text(x0 - l, y0 - fixedY(0.5), label, labelColour);
    };
    const float top = float(kPad), bottom = float(kPad + kBarHeight);
    const float maxY = m.arrowY(state_.maximum), minY = m.arrowY(state_.minimum), cntY = m.arrowY(state_.centre);
    bool showTop = false, showBottom = false;
    auto maxArrow = [&] {
        if (maxY < top) showTop = true;
        else if (maxY < bottom) arrow(maxY, 5, 5, QStringLiteral("MAX"), maxArrowColor, maxArrowLabelColor);
        else showBottom = true;
    };
    auto minArrow = [&] {
        if (minY > bottom) showBottom = true;
        else if (minY > top) arrow(minY, 5, 5, QStringLiteral("MIN"), minArrowColor, minArrowLabelColor);
        else showTop = true;
    };
    const ColorBarModel::RangeFlags f = m.rangeFlags();
    if (f.manual && !f.manualHigh && !f.manualLow) { maxArrow(); minArrow(); }
    else if (!f.manual && f.manualHigh && !f.manualLow) maxArrow();
    else if (!f.manual && !f.manualHigh && f.manualLow) minArrow();
    if (state_.centreArrow) {
        if (cntY > top) {
            if (cntY < bottom) arrow(cntY, 7, 7, QStringLiteral("Center"), centreArrowColor, centreArrowLabelColor);
            else showBottom = true;
        } else {
            showTop = true;
        }
    }
    p.setPen(Qt::NoPen);
    auto triangle = [&](double x0, double y0, double h, double w, const QColor& c) {  // apex at (x0, y0)
        QPainterPath path;
        path.moveTo(X(x0), Y(y0));
        path.lineTo(X(x0 + w * 0.5), Y(y0 + h));
        path.lineTo(X(x0 - w * 0.5), Y(y0 + h));
        path.closeSubpath();
        p.fillPath(path, c);
    };
    if (showTop) triangle(4, 3, 4, 4, maxArrowColor);                               // ...MaxArrowOutsideIndicator
    if (showBottom) triangle(4, kBarHeight + kPad + 3, -4, 4, minArrowColor);       // ...MinArrowOutsideIndicator

    // Movable tags (RMH_OpenGL_RenderColorBarLimitTag): an arrow pointing at the strip, and their labels.
    auto tag = [&](int id, const QColor& c) {
        const double x0 = ColorBarModel::kTagX0 - ColorBarModel::kTagX0Offset, y0 = m.tagY(id);
        const double x1 = x0 - ColorBarModel::kTagArrowLength, x2 = x1 - ColorBarModel::kTagLength;
        const double y1 = y0 - ColorBarModel::kTagHeight * 0.5, y2 = y0 + ColorBarModel::kTagHeight * 0.5;
        QPainterPath path;
        path.moveTo(X(x0), Y(y0));
        path.lineTo(X(x1), Y(y1));
        path.lineTo(X(x2), Y(y1));
        path.lineTo(X(x2), Y(y2));
        path.lineTo(X(x1), Y(y2));
        path.closeSubpath();
        p.fillPath(path, c);
    };
    tag(ColorBarModel::kMaxTag, maxTagColor);
    tag(ColorBarModel::kMinTag, minTagColor);
    const double tagLabelX = X(kBarX0) - fixedX(kTagLabelX);
    text(tagLabelX, Y(m.tagY(ColorBarModel::kMaxTag)) + fixedY(kTagLabelY), QString::fromStdString(labels.maxTag), tickColor);
    text(tagLabelX, Y(m.tagY(ColorBarModel::kMinTag)) + fixedY(kTagLabelY), QString::fromStdString(labels.minTag), tickColor);
}

void ColorBarWidget::mousePressEvent(QMouseEvent* e) {
    // TexturePanel_MouseDown fires for any button (the right one also opens the context menu).
    const QPointF t = mouseToTexture(e->position());
    model_->mouseDown(t.x(), t.y());
    QWidget::mousePressEvent(e);
}

void ColorBarWidget::mouseMoveEvent(QMouseEvent* e) {
    const bool moving = model_->tagBeingMoved();
    const QPointF t = mouseToTexture(e->position());
    model_->mouseMove(t.x(), t.y());
    if (moving || model_->tagBeingMoved()) {
        update();
        emit rangeChanged();
    }
}

void ColorBarWidget::mouseReleaseEvent(QMouseEvent* e) {
    model_->mouseUp();
    QWidget::mouseReleaseEvent(e);
}

void ColorBarWidget::wheelEvent(QWheelEvent* e) {
    const int delta = e->angleDelta().y();
    if (delta == 0) return;
    model_->wheel(delta, mouseToTexture(e->position()).y());
    update();
    emit rangeChanged();
}

}  // namespace ircam::app

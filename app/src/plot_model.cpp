// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "plot_model.h"

#include <cmath>

#include <QFont>
#include <QPainter>
#include <QSettings>

#include "data_logger.h"
#include "live_session.h"
#include "reading_sources.h"

namespace ircam::app {
namespace {

// RMH_OpenGL_2DPlot.h's colours.
const QColor kBackground(35, 35, 35);       // glClearColor(0.13725, ...)
const QColor kAxes(100, 100, 100);          // PlotAxesColor, PlotBoxColor, PlotTickLinesColor
const QColor kGrid(60, 60, 60);             // PlotGridLinesColor
const QColor kText(255, 255, 255);          // PlotTitleColor, MouseCursorDataLabelColor
const QColor kLogging(50, 205, 50);         // the label while logging
const QColor kLoggingIdle(60, 60, 60);      // and otherwise
constexpr double kTickLength = 5;           // _2DPlotTickLinePixelLength
constexpr double kTitleX = 30, kTitleY = 15;  // _2DPlotTitleX/YOffsetValue
constexpr double kYLabelOffset = 60;        // _2DPlotYAxesLabelOffset
constexpr double kIndicatorY = 5;           // _2DPlotIndicatorLabelYOffset
constexpr double kCursorX = 12, kCursorY = -10;  // MouseCursorDataLabelX/YOffset

}  // namespace

PlotModel::PlotModel(LiveSession* session, ReadingSources* sources, DataLogger* logger, QObject* parent)
    : QObject(parent), session_(session), sources_(sources), logger_(logger) {
    QSettings s;
    if (const int x = s.value(QStringLiteral("plots/xTicks"), 25).toInt(); xTickChoices().contains(x)) xTicks_ = x;
    if (const int y = s.value(QStringLiteral("plots/yTicks"), 10).toInt(); yTickChoices().contains(y)) yTicks_ = y;
    showBox_ = s.value(QStringLiteral("plots/showBox"), true).toBool();
    showGrid_ = s.value(QStringLiteral("plots/showGrid"), true).toBool();
    syncSets();
    connect(logger_, &DataLogger::changed, this, [this] {
        syncSets();
        emit changed();
        emit updated();  // a set's colour, width or tick box: redraw now, even with live view stopped
    });
    connect(logger_, &DataLogger::progress, this, &PlotModel::updated);
    connect(logger_, &DataLogger::runningChanged, this, &PlotModel::updated);
    connect(session_, &LiveSession::frameProcessed, this, &PlotModel::frame);
    connect(session_, &LiveSession::stateChanged, this, &PlotModel::updated);  // the unit
}

void PlotModel::syncSets() {
    const QVariantList sets = logger_->sets();
    for (int i = 0; i < Plot2DModel::kDataSets && i < sets.size(); i++) {
        const bool on = sets[i].toMap().value(QStringLiteral("enabled")).toBool();
        if (on == data_.enabled(i)) continue;
        if (!on) data_.resetRenderOffset(i);  // its history is hidden, then revealed again from the right
        data_.enable(i, on);
    }
}

void PlotModel::frame() {
    if (!active_) return;
    const QVariantList sets = logger_->sets();
    for (int i = 0; i < Plot2DModel::kDataSets && i < sets.size(); i++)
        if (data_.enabled(i)) data_.addPoint(float(sources_->logValue(sets[i].toMap().value(QStringLiteral("source")).toInt())), i);
    data_.updateYRange();
    data_.plot(1000.0f, 100.0f);  // the render pass: the max / min and the render offsets (the lines are drawn in paint)
    emit updated();
}

void PlotModel::setActive(bool on) {
    if (active_ == on) return;
    active_ = on;
    emit changed();
}

void PlotModel::setXTicks(int ticks) {
    if (!xTickChoices().contains(ticks) || ticks == xTicks_) return;
    xTicks_ = ticks;
    save();
    emit changed();
    emit updated();
}

void PlotModel::setYTicks(int ticks) {
    if (!yTickChoices().contains(ticks) || ticks == yTicks_) return;
    yTicks_ = ticks;
    save();
    emit changed();
    emit updated();
}

void PlotModel::setShowBox(bool on) {
    showBox_ = on;
    save();
    emit changed();
    emit updated();
}

void PlotModel::setShowGrid(bool on) {
    showGrid_ = on;
    save();
    emit changed();
    emit updated();
}

void PlotModel::setCursorReadout(bool on) {
    cursorReadout_ = on;
    emit changed();
    emit updated();
}

QVariantList PlotModel::legend() const {
    QVariantList out;
    const QStringList names = ReadingSources::logSourceNames();
    for (const QVariant& v : logger_->sets()) {
        const QVariantMap set = v.toMap();
        if (!set.value(QStringLiteral("enabled")).toBool()) continue;
        out << QVariantMap{{QStringLiteral("name"), names.value(set.value(QStringLiteral("source")).toInt())},
                           {QStringLiteral("color"), set.value(QStringLiteral("color"))}};
    }
    return out;
}

void PlotModel::clear() {
    data_.clear();
    emit updated();
}

void PlotModel::save() const {
    QSettings s;
    s.setValue(QStringLiteral("plots/xTicks"), xTicks_);
    s.setValue(QStringLiteral("plots/yTicks"), yTicks_);
    s.setValue(QStringLiteral("plots/showBox"), showBox_);
    s.setValue(QStringLiteral("plots/showGrid"), showGrid_);
}

QString PlotModel::loggingText(qint64 ms) {
    const qint64 hours = (ms / 3600000) % 720, minutes = (ms / 60000) % 60, seconds = (ms / 1000) % 60, milli = ms % 1000;
    return QStringLiteral("Data Logging - Duration: %1:%2:%3:%4")
        .arg(hours, 3, 10, QLatin1Char('0'))
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(seconds, 2, 10, QLatin1Char('0'))
        .arg(milli, 3, 10, QLatin1Char('0'));
}

QString PlotModel::cursorText(QPointF pointer, QSizeF size, float yMax, float yMin, const QString& unit) {
    const double w = size.width(), h = size.height();
    const double fromBottom = h - pointer.y();
    if (pointer.x() > kLeft && pointer.x() < w - kRight && fromBottom >= kBottom && fromBottom <= h - kTop) {
        const float step = (yMax - yMin) / float((h - kBottom) - kTop);
        const float t = float(fromBottom - kBottom) * step + yMin;
        return QStringLiteral("Temperature: %1 %2").arg(double(t), 0, 'f', 2).arg(unit);
    }
    return QStringLiteral("Temperature: N/A %1").arg(unit);
}

void PlotModel::paint(QPainter& p, QSizeF size, std::optional<QPointF> pointer) const {
    const double w = size.width(), h = size.height();
    const QString unit = session_ ? session_->unit() : QStringLiteral("°C");
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(QRectF(0, 0, w, h), kBackground);
    QFont font(QStringLiteral("Arial"));
    font.setBold(true);
    font.setPixelSize(12);  // CreateFont(-12, ... FW_BOLD, ... "Arial")
    p.setFont(font);

    // RMH_OpenGL_Render2DPlotBaseStructure.
    const double x0 = kLeft, x1 = w - kRight, yTop = kTop, yBottom = h - kBottom;
    const double xLength = x1 - x0, yLength = yBottom - yTop;
    const double xSpacing = xLength / xTicks_, ySpacing = yLength / yTicks_;
    const double yMax = data_.yMax(), yMin = data_.yMin();
    p.setPen(kText);
    p.drawText(QPointF(xLength / 2.0 - kTitleX, kTop - kTitleY), QStringLiteral("2D Temperature Measurements Plot"));
    p.setPen(QPen(kAxes, 1));
    p.drawLine(QPointF(x0, yBottom), QPointF(x1, yBottom));
    p.drawLine(QPointF(x0, yTop), QPointF(x0, yBottom));
    if (showBox_) {
        p.drawLine(QPointF(x1, yBottom), QPointF(x1, kTop));
        p.drawLine(QPointF(kLeft, kTop), QPointF(x1, kTop));
    }
    p.setPen(kText);
    const double yStep = (yMax - yMin) / yTicks_;
    for (int i = 0; i <= yTicks_; i++)
        p.drawText(QPointF(x0 - kYLabelOffset, yTop + i * ySpacing), QStringLiteral("%1 %2").arg(yMax - i * yStep, 0, 'f', 2).arg(unit));
    for (int i = 0; i <= xTicks_; i++) {
        const double x = x0 + i * xSpacing;
        if (showGrid_ && i > 0 && i < xTicks_) {
            p.setPen(QPen(kGrid, 1));
            p.drawLine(QPointF(x, kTop), QPointF(x, yBottom + kTickLength));
        }
        p.setPen(QPen(kAxes, 1));
        p.drawLine(QPointF(x, yBottom), QPointF(x, yBottom + kTickLength));
    }
    for (int i = 0; i <= yTicks_; i++) {
        const double y = yTop + i * ySpacing;
        if (showGrid_ && i > 0 && i < yTicks_) {
            p.setPen(QPen(kGrid, 1));
            p.drawLine(QPointF(x1, y), QPointF(x0 - kTickLength, y));
        }
        p.setPen(QPen(kAxes, 1));
        p.drawLine(QPointF(x0, y), QPointF(x0 - kTickLength, y));
    }

    // RMH_OpenGL_PlotDataSets: each ticked set from its render offset, in its colour and width. A segment with a
    // non-finite end (a flat range divides by zero; a source without a reading is NaN) is skipped.
    p.setRenderHint(QPainter::Antialiasing, true);
    const QVariantList sets = logger_->sets();
    const float xMax = float(Plot2DModel::kLength);
    for (int s = 0; s < Plot2DModel::kDataSets && s < sets.size(); s++) {
        if (!data_.enabled(s)) continue;
        const QVariantMap set = sets[s].toMap();
        QPen pen(set.value(QStringLiteral("color")).value<QColor>(), set.value(QStringLiteral("width")).toInt());
        pen.setCapStyle(Qt::RoundCap);
        p.setPen(pen);
        for (int i = data_.renderOffset(s); i < Plot2DModel::kLength - 1; i++) {
            const auto a = Plot2DModel::toPixel(float(i), data_.sample(s, i), xMax, 0.0f, data_.yMax(), data_.yMin(), float(xLength), float(yLength));
            const auto b = Plot2DModel::toPixel(float(i + 1), data_.sample(s, i + 1), xMax, 0.0f, data_.yMax(), data_.yMin(), float(xLength),
                                                float(yLength));
            if (!std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(b.x) || !std::isfinite(b.y)) continue;
            p.drawLine(QPointF(a.x, a.y), QPointF(b.x, b.y));
        }
    }
    p.setRenderHint(QPainter::Antialiasing, false);

    // The data logging label and the cursor readout.
    const bool logging = logger_->running();
    if (logging) const_cast<PlotModel*>(this)->lastLoggingMs_ = qint64(std::llround(logger_->elapsedSeconds() * 1000.0));
    p.setPen(logging ? kLogging : kLoggingIdle);
    p.drawText(QPointF(kLeft, kTop / 2.0 + kIndicatorY), loggingText(lastLoggingMs_));
    if (cursorReadout_ && pointer) {
        p.setPen(kText);
        p.drawText(*pointer + QPointF(kCursorX, kCursorY), cursorText(*pointer, size, data_.yMax(), data_.yMin(), unit));
    }
    p.restore();
}

}  // namespace ircam::app

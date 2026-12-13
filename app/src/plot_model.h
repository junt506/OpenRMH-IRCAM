// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Plots screen's model (plots design 2026-12-13): the original's TempMeasGUI and RMH_OpenGL_2DPlot settings around
// the core Plot2DModel. The ten data sets are DataLogger's (one set of rows serves the plot and logging, as the
// original's Plot2DDataSetCheckBoxs / ComboBoxs / ColorPanels). While active (the screen shown or its window open)
// every processed frame adds each ticked set's reading, reads the Y range and runs one plot pass, as the original's
// "2D Plot Data" step followed by its render. paint() draws it as RMH_OpenGL_Render2DPlot. UI-neutral.
#pragma once

#include <optional>

#include <QColor>
#include <QObject>
#include <QPointF>
#include <QSizeF>
#include <QVariantList>

#include "ircam/plot2d.h"

class QPainter;

namespace ircam::app {

class DataLogger;
class LiveSession;
class ReadingSources;

class PlotModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY changed)
    Q_PROPERTY(int xTicks READ xTicks WRITE setXTicks NOTIFY changed)  // XAxesNumberOfTicks
    Q_PROPERTY(int yTicks READ yTicks WRITE setYTicks NOTIFY changed)  // YAxesNumberOfTicks
    Q_PROPERTY(bool showBox READ showBox WRITE setShowBox NOTIFY changed)
    Q_PROPERTY(bool showGrid READ showGrid WRITE setShowGrid NOTIFY changed)
    Q_PROPERTY(bool cursorReadout READ cursorReadout WRITE setCursorReadout NOTIFY changed)  // EnablePlotMouseCursorDataFlag
    Q_PROPERTY(QVariantList legend READ legend NOTIFY changed)  // {name, color} of the ticked sets, in order
    Q_PROPERTY(QVariantList xTickChoices READ xTickChoices CONSTANT)
    Q_PROPERTY(QVariantList yTickChoices READ yTickChoices CONSTANT)
public:
    // RMH_OpenGL_2DPlot.h: padding, title and the logging label.
    static constexpr double kLeft = 75, kRight = 30, kTop = 40, kBottom = 10;

    PlotModel(LiveSession* session, ReadingSources* sources, DataLogger* logger, QObject* parent = nullptr);

    bool active() const { return active_; }
    void setActive(bool on);
    int xTicks() const { return xTicks_; }
    void setXTicks(int ticks);  // RMH_OpenGL_Set2DPlotNumberOfXTicks: 5, 10, 20, 25 or 50
    int yTicks() const { return yTicks_; }
    void setYTicks(int ticks);  // RMH_OpenGL_Set2DPlotNumberOfYTicks: 5, 10, 15, 20, 25 or 30
    bool showBox() const { return showBox_; }
    void setShowBox(bool on);  // RMH_OpenGL_Enable2DPlotBox
    bool showGrid() const { return showGrid_; }
    void setShowGrid(bool on);  // RMH_OpenGL_Enable2DPlotGridLines
    bool cursorReadout() const { return cursorReadout_; }
    void setCursorReadout(bool on);
    QVariantList legend() const;
    static QVariantList xTickChoices() { return {5, 10, 20, 25, 50}; }
    static QVariantList yTickChoices() { return {5, 10, 15, 20, 25, 30}; }

    Q_INVOKABLE void clear();  // RMH_OpenGL_Clear2DPlot ("Clear Plot Data")
    const Plot2DModel& data() const { return data_; }

    // RMH_OpenGL_Render2DPlot at size, with the cursor readout at pointer (item coordinates) when it is on.
    void paint(QPainter& p, QSizeF size, std::optional<QPointF> pointer) const;
    // "Data Logging - Duration: HHH:MM:SS:mmm" (RMH_OpenGL_RenderDataLoggingIndicatorLabelWithTimer).
    static QString loggingText(qint64 ms);
    // "Temperature: <F2> <unit>" or "Temperature: N/A <unit>" (RMH_2DPlot_RenderPlotMouseCursorPointData).
    static QString cursorText(QPointF pointer, QSizeF size, float yMax, float yMin, const QString& unit);

signals:
    void changed();
    void updated();  // new samples: redraw

private:
    void syncSets();
    void frame();
    void save() const;

    LiveSession* session_;
    ReadingSources* sources_;
    DataLogger* logger_;
    Plot2DModel data_;
    bool active_ = false;
    int xTicks_ = 25, yTicks_ = 10;
    bool showBox_ = true, showGrid_ = true, cursorReadout_ = false;
    qint64 lastLoggingMs_ = 0;  // the label keeps the last duration, grey, once logging stops
};

}  // namespace ircam::app

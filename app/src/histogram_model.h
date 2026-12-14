// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The original's live view histogram (histogram design 2026-12-14): RMH_ThermalViewer_EnableLiveViewHistogram, the
// "Histogram" step of RMH_ThermalViewer_ImageProcessingSequence and RMH_OpenGL_Histogram.h's drawing. While enabled,
// each processed frame is binned from the chosen source (a line, the whole image, the zoom box, an ROI) over the
// colour bar's range per mode, with the core's histogramRaw / histogramTemperature / histogramLine. UI-neutral.
#pragma once

#include <memory>
#include <vector>

#include <QObject>
#include <QSizeF>
#include <QVariantList>

#include "ircam/live_pipeline.h"

class QPainter;

namespace ircam::app {

class LiveSession;
class MeasurementModel;

class HistogramModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)  // LiveViewHistogramEnableFlag
    Q_PROPERTY(int source READ source WRITE setSource NOTIFY changed)       // HistogramDataSourceTag
    Q_PROPERTY(int bins READ bins WRITE setBins NOTIFY changed)             // NumberOfHistogramBins
    Q_PROPERTY(bool ranged READ ranged WRITE setRanged NOTIFY changed)      // HistogramShowRangedPaletteFlag
    Q_PROPERTY(bool dual READ dual WRITE setDual NOTIFY changed)            // HistogramDualOrLiveViewPaletteFlag
    Q_PROPERTY(QVariantList binChoices READ binChoices CONSTANT)
    Q_PROPERTY(QVariantList sources READ sources CONSTANT)  // {tag, name} in the menu's order
public:
    static constexpr double kRightOffset = 12, kMargin = 22;  // RefLineRightPanelOffset, TexturePanelTopButMargin

    HistogramModel(LiveSession* session, MeasurementModel* measurements, QObject* parent = nullptr);

    bool enabled() const { return enabled_; }
    void setEnabled(bool on);
    Q_INVOKABLE void toggle() { setEnabled(!enabled_); }  // the tool, hotkey 6
    int source() const { return source_; }
    void setSource(int tag);  // RMH_ThermalViewer_ChangeHistoramDataSource
    int bins() const { return bins_; }
    void setBins(int bins);  // RMH_OpenGL_SetHistogramNumberOfBins
    bool ranged() const { return ranged_; }
    void setRanged(bool on);
    bool dual() const { return dual_; }
    void setDual(bool on);
    static QVariantList binChoices() { return {512, 256, 128, 64, 32, 16, 8, 4}; }
    static QVariantList sources();
    const std::vector<unsigned>& counts() const { return counts_; }

    void paint(QPainter& p, QSizeF size) const;  // RMH_OpenGL_RenderHistogram

signals:
    void changed();
    void updated();

private:
    void frame();    // a processed frame
    void refresh();  // the frozen frame again (stopped): the original re-bins on every loop
    void compute();
    std::vector<unsigned short> areaPixels(QRectF rect) const;  // RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea
    const PaletteTable* table() const;

    LiveSession* session_;
    MeasurementModel* measurements_;
    bool enabled_ = false, ranged_ = true, dual_ = false;
    int source_ = 5, bins_ = 256;
    std::vector<unsigned> counts_;
    unsigned highest_ = 0;
    mutable std::unique_ptr<PaletteTable> full_;
    mutable int fullIndex_ = -1;
};

}  // namespace ircam::app

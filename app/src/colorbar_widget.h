// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The live view's colour bar panel (LiveViewStream's ColorBarMainPanel drawn by the author's RMHOpenGLColorBar,
// src/RMH_OpenGL_ColorBar.h). The behaviour (range, wheel offsets, movable tags, labels, arrow positions) is
// ircam::ColorBarModel; this widget draws it and feeds it the mouse, with the legacy layout:
//
// - The legacy scene is 24 x 272 texture units stretched over the panel. Positions given in those units scale with the
//   panel; a few offsets (tick lengths, label offsets, arrow heads) were added after scaling and so stay a fixed number
//   of pixels, sized for the panel the GL window was created with (171 x 837 in LiveViewStream.h, scale factor 2).
// - The palette strip (x 9..13, y 8..264) samples the formatted live palette, the dual palette over its left half;
//   GL_NEAREST over texture coordinates 0..16384/16400, so the top 16 entries never show (as in the original).
// - Tick line, ticks and labels on the right; MAX/MIN arrows (manual modes) and the Center arrow on the left;
//   out-of-range triangles; the two grey movable tags and their labels.
// Text is 12 px bold Arial (Liberation Sans where Arial is missing), as wglUseFontBitmaps in RMH_OpenGL_BuildFont.
#pragma once

#include <memory>

#include <QColor>
#include <QPointF>
#include <QString>
#include <QWidget>

#include "ircam/colorbar.h"
#include "ircam/live_pipeline.h"

namespace ircam::app {

// The palette index the colour-bar strip shows at height y of a bar `height` tall (the 24 x 272 unit scene: strip
// from 8 to 264 units; GL_NEAREST over 0..16384/16400, top 16 entries never shown), or -1 outside the strip.
int colorBarPaletteIndex(double y, double height, bool inverted);

class ColorBarWidget : public QWidget {
    Q_OBJECT
public:
    static constexpr double kTextureWidth = 24.0, kTextureHeight = 272.0;   // ColorBarPanelTextureWidth, 8+256+8
    static constexpr double kInitialWidth = 171.0, kInitialHeight = 837.0;  // ColorBarMainPanel at construction
    static constexpr double kResolutionScale = 2.0;                         // RMHOpenGLColorBar(..., 2)

    explicit ColorBarWidget(QWidget* parent = nullptr);

    // The model to draw and drive: the live pipeline's (nullptr = an idle bar of its own).
    void setModel(ColorBarModel* model);
    ColorBarModel& model() { return *model_; }

    // What the frame sequence hands the bar each frame (RMH_OpenGL_LoadFirst/SecondColorPalettesData,
    // ...FormatColorBarTickAndTagLabelStrings, ...UpdateColorBarMaxMinCenterTempArrowsPos) and the
    // RMH_OpenGL_RenderColorBar arguments. Palettes are copied.
    struct State {
        const PaletteTable* livePalette = nullptr;  // FormattedLiveViewPalette
        const PaletteTable* dualPalette = nullptr;  // FormattedDualLiveViewPalette
        bool invertLive = false, invertDual = false;  // RMH_OpenGL_InvertColorBarPalettes
        bool dualEnabled = false;                     // DualColorPaletteEnableFlag
        unsigned minorTicks = 15;                     // NmbOfColorBarTempTicks
        bool centreArrow = false;                     // ColorBarCenterTrackEnableFlag
        float maximum = 0.0f, minimum = 0.0f, centre = 0.0f;  // frame temperatures in the unit
        QString unit = QStringLiteral("°C");                   // DefaultTempUnitString
    };
    void setState(const State& state);

    // Texture units <-> widget pixels: the scaled mapping, and the legacy mouse translation (rounded, clamped).
    QPointF toPixels(double textureX, double textureY) const;
    QPointF mouseToTexture(QPointF widgetPos) const;
    // The palette index the strip shows at widget height y (logical pixels), or -1 outside the strip;
    // paletteIndexAtRow samples a row's centre.
    int paletteIndexAt(double y, bool inverted) const;
    int paletteIndexAtRow(int y, bool inverted) const { return paletteIndexAt(y + 0.5, inverted); }

    QSize sizeHint() const override { return {171, 837}; }
    QSize minimumSizeHint() const override { return {60, 120}; }

    QColor tickColor{255, 255, 255}, maxTagColor{90, 90, 90}, minTagColor{90, 90, 90};
    QColor maxArrowColor{255, 255, 255}, minArrowColor{255, 255, 255}, centreArrowColor{255, 255, 255};
    QColor maxArrowLabelColor{255, 255, 255}, minArrowLabelColor{255, 255, 255}, centreArrowLabelColor{255, 255, 255};

signals:
    void rangeChanged();  // a tag moved or the wheel changed an offset: the frame sequence should re-run

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    double fixedX(double units) const { return units * kInitialWidth * kResolutionScale / kTextureWidth; }
    double fixedY(double units) const { return units * kInitialHeight * kResolutionScale / kTextureHeight; }

    ColorBarModel own_;
    ColorBarModel* model_ = &own_;
    State state_;
    std::unique_ptr<PaletteTable> live_, dual_;
};

}  // namespace ircam::app

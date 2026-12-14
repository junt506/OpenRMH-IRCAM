<!-- SPDX-License-Identifier: MIT -->
# Live view histogram — design

Date: 2026-12-14. Part of step 2 of the viewfinder design (every original tool keeps working). The owner asked for
development to continue. The binning already exists in the core (`ircam/line_analysis.h`: histogramRaw,
histogramTemperature, histogramLine).

## What the original does (facts from `src/`)

- **Tool** ShowLineHistButton (hotkey 6, `RMH_ThermalViewer_EnableLiveViewHistogram`): toggles the histogram (off by
  default); the button's border is lime while on; a 100 px panel docked on the right of the live view.
- **Every frame while on** (`RMH_ThermalViewer_ImageProcessingSequence`): the palette — the live view's (default) or
  the dual one; ranged (default: the palette formatted to the colour bar's tags) or full; inverted with the live /
  dual inversion. The source (HistogramDataSourceTag, default 5): Line 1–5 Spectrum (tags 0–4, along the line), Live
  View Spectrum (5, the whole image), Zoom Window (6, the zoom box's pixels), ROI 1–10 Area (10–19). The range per
  colour bar mode: Manual: the manual max / min; Manual High: manual max and the frame minimum; Manual Low: the frame
  maximum and the manual min (temperatures); Auto: the raw values between the frame's raw max and min (lines: those
  raws' temperatures).
- **Drawing** (`RMH_OpenGL_Histogram.h`): background (35,35,35); X0 = width − 12, Y0 = 22, Y1 = height − 22; a black
  line at X0; bins as bars from X0 leftwards, length = count × (X0 / highest count), at least 1 px; the top row is the
  highest bin; row i's colour is the palette at p = (16384 / bins) × (i + 1) − 1, read at 16383 − p (inverted: p).
- **Menu** (HistPanelContextStrip, "Live View Histogram:"): Histogram Source (Line 1–5 Spectrum, ROI 1–10 Area, Zoom
  Window, Live View Spectrum); Number Of Bins (512, 256, 128, 64, 32, 16, 8, 4; default 256); Allow Palette Range
  Change (Show Ranged Palette / Show Full Palette); Current Color Palette (Use Live View Palette / Use Dual Palette).

## Decided

- **`HistogramModel` (app, UI-neutral):** enabled (the tool), source, bins, ranged, dual; one histogram per processed
  frame while enabled, from the frame's raw data, the measurement elements and the zoom box, with the original's range
  rules; `paint(QPainter&, QSizeF)` as the original. A missing element (no line 3, no ROI 7) gives an empty histogram.
- **`HistogramView`** (QQuickPaintedItem) in a 100 px panel to the left of the temperature tape; right click: the menu.
- The tool (and hotkey 6) is ported.

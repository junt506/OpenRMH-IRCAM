<!-- SPDX-License-Identifier: MIT -->
# Plots screen (the live 2D temperature plot) — design

Date: 2026-12-13. Part of step 2 of the viewfinder design (`2026-12-10-viewfinder-ui-design.md` §5.3: the rail's
"Plots" screen, the original's TempMeasGUI; approved 2026-12-10). The owner asked for development to continue while
away. The data handling already exists: `core/plot2d` (`Plot2DModel`, ported 2026-12-10, D29 fixed).

## What the original does (facts from `src/`)

- **One set of ten data sets serves the plot and data logging.** `ThermalCameraGUI`'s data set rows
  (`Plot2DDataSetCheckBoxs`, `Plot2DDataSetComboBoxs`, `Plot2DDataSetColorPanels`, `DataSetNUpDown`) give each set:
  enabled, source (the 61 sources), colour, line width. Logging reads the same tick boxes and sources at its start.
- **Colours** (the designer's panel colours): Red, Blue, Lime, Yellow, (255,128,0), Fuchsia, Cyan, White, Gray,
  (128,255,128). The colour panel opens a colour dialog (`RMH_ThermalViewer_Change2DPlotDataSetAndSettingsPanelColor`).
- **Line width:** 1–5, default 1 (`RMH_ThermalViewer_Change2DPlotDataSetLineWidth`).
- **Unticking a set** resets its render offset (its history is hidden and revealed again from the right when re-ticked)
  (`RMH_ThermalViewer_Enable2DPlotDataSet`).
- **Feeding:** while the plot window is shown (docked or undocked), every processed frame adds each enabled set's
  current reading, then reads the Y range (`RMH_ThermalViewer_ImageProcessingSequence`, "2D Plot Data").
- **Drawing** (`RMH_OpenGL_2DPlot.h`):
  - background (35,35,35); padding left 75, right 30, top 40, bottom 10; X axis 0..1000 samples;
  - title "2D Temperature Measurements Plot" (white) above the plot;
  - axes and box (100,100,100), grid (60,60,60), ticks 5 px (100,100,100);
  - Y labels at each tick: value "F2" + " " + unit, white, from the Y max at the top down to the Y min;
  - X ticks default 25 (menu 5, 10, 20, 25, 50); Y ticks default 10 (menu 5, 10, 15, 20, 25, 30);
  - box shown and grid shown by default (menu Show / Hide Box, Show / Hide Grid);
  - data logging label at top left: "Data Logging - Duration: HHH:MM:SS:mmm", green (50,205,50) while logging,
    grey (60,60,60) otherwise (keeping the last duration);
  - a left click toggles the cursor readout: "Temperature: <value F2> <unit>" next to the pointer, or
    "Temperature: N/A <unit>" outside the plot area;
- **Legend:** one label per ticked set, in order, with the source's name in the set's colour.
- **Menu (right click):** X ticks, Y ticks, box, grid, "Clear Plot Data", "Start / Stop Data Logging Session".
- **Window:** "Temperature Measurements Plot"; the main menu's Plots button docks it, its undock button opens it as its
  own window; closing hides it.

## Decided

- **`PlotModel` (app, UI-neutral):** owns `ircam::Plot2DModel`; mirrors the logger's sets (enabled, source); on each
  `frameProcessed` while `active`, adds the points, updates the Y range and runs one plot pass (advancing the render
  offsets exactly once per frame, as the original's render followed its frames). Settings: xTicks, yTicks, showBox,
  showGrid, clear(), cursor readout toggle; legend list. Remembered in QSettings (`plots/*`), like ADR-025.
- **Colours and widths** join the data sets in `DataLogger` (`color`, `width`), since the original has one row per set.
  Remembered in QSettings.
- **`PlotView` (QQuickPaintedItem):** draws the plot with QPainter from the model's samples at the item's size (no
  stale geometry on resize). Segments with a non-finite end (a flat range, a NaN source) are skipped.
- **Plots screen (QML):** the rail's Plots screen shows `PlotView`, the legend, and a menu button / right-click menu
  with the original's items; a "pop out" button opens the same plot in its own window (TempMeasUndockButton); closing
  that window docks nothing and only hides it, as the original.
- **Settings → DATA LOGGING** becomes "DATA SETS AND LOGGING": each set row gains a colour swatch (opens a colour
  dialog) and a width box (1–5).
- **Active:** the plot is fed while the Plots screen is shown or its window is open, as the original.

## Not in this step

- Session presets (the original's saved sessions) — a later plan.
- 3D Surface, Emissivity, Statistics.

## Left to the builder

- The exact look of the menu button and legend placement on the screen (keep the original's look: dark background,
  white title, coloured legend labels).

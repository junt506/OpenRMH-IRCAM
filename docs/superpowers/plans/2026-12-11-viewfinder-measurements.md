<!-- SPDX-License-Identifier: MIT -->
# Viewfinder Measurements Implementation Plan (plan 2 of the Viewfinder series)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** add the original's live-view measurement elements to the Qt Quick viewfinder, with their behaviour, limits,
labels, colours and messages unchanged, and the parity map marking each as ported:
- spots TM1–TM10 (LV-03);
- lines 1–5 with max/min/avg (LV-04);
- regions of interest (ROIs) 1–10 (LV-05);
- mouse-cursor temperature (LV-06);
- the dual-palette box (LV-07);
- the live-view context menu for these elements (parts of LV-16/LV-17/LV-19).

**Architecture:**
- **Core:** readings come from the author's routines in the core (`RMH_IRThermalCamera_ReadFramePixelTemperature`,
  `RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea`, `ircam::lineStatistics`), wrapped as pure functions.
- **App:** a UI-neutral `MeasurementModel` (QObject in `app/src`) owns the elements, the original's add/delete/order
  rules, readings and labels.
- **QML:** items in the viewfinder draw them and turn drags into model calls.
- **Tools:** buttons and hotkeys 4, 5, 7, 8, 9 go through `ToolController`.

**Tech Stack:** C++20, Qt 6.10 Quick/QuickControls2, doctest (core), QTest (app), Python 3 (parity map).

**Spec:** `docs/superpowers/specs/2026-12-10-viewfinder-ui-design.md` (approved). Plan 1:
`docs/superpowers/plans/2026-12-10-viewfinder-shell.md` (merged). Read both.

**Series:** zoom/split view (LV-08) and rotation (LV-15) are plan 2b. They touch every element's coordinates, so they
come after the elements exist. Rotation is 0° throughout this plan.

## Global Constraints

- Everything except layout and look matches the original (`src/RMH_Application_ThermalViewer.cpp`,
  `src/RMH_OpenGL_Winforms.h`).
  - **Limits:** `_MaxNumberOfMovableCrosshairs` 10 spots, `_MaxNumberOfMovableLines` 5 lines, 10 ROIs.
  - **Placement:** a new element takes the first free index.
  - **Limit messages** (`StatusType::Warning`):
    - "Maximum Number Of Temperature Measurements Reached!"
    - "Maximum Number Of ROI Reached!"
    - "Maximum Number Of Lines Reached!"
  - **Start positions** (`RMH_OpenGL_InitializeGlobalVariabelsAndArrays`):
    - spots at the frame centre (w/2, h/2);
    - lines from (w/2 − 50, h/2) to (w/2 + 50, h/2);
    - ROIs at (10, 10), sized `InitialRectWidth = 48 × (w/384 + h/288)/2` × `InitialRectWidth × h/w`.
  - **Minimum ROI size:** `MinimumRectWidth = 20 × w/384`, `MinimumRectHeight = 20 × h/288`.
  - **Labels** (`TemperaturePrecision` "F3", unit symbol):
    - spot: "TM<n>: 23.456 °C";
    - ROI title: "ROI <n>";
    - ROI and line extremes: "Max: …" / "Min: …" at the extreme pixel;
    - cursor: "Temp: …".
  - **Default colours:**
    - spots, lines and ROIs: selected lime (0,255,0), passive white;
    - extremes: Max red (255,0,0), Min (0,127,255);
    - label background rgba(35,35,35,180), on by default (`EnableLabelBackgroundFlag`).
  - **Tool borders:**
    - Add Spot / Line / ROI: lime after a successful add; magenta (255,0,255) after a refused add (at the limit); grey
      40 when none exist;
    - Cursor (8) and Dual Palette (9): lime while on.
- Every reading comes from the frame's measured data; display-only smoothing (noise reduction, glide) never feeds
  them.
- **Known legacy defect D32, fixed with a test diff:** dragging a spot to the right/bottom edge clamps it to w+1 / h+1
  (`RMH_OpenGL_HandleCrosshairMouseMoveEvents`), so the reading wraps into the next row (or index 0). This port
  clamps reads to [0, w−1] × [0, h−1]. Add the D32 row to `docs/DEFECTS.md` in Task 1.
- All Plan 1 constraints still apply (bundled fonts, A1 look, motion ≤ 300 ms, Windows builds, MIT headers, no sudo,
  hotkeys skip text fields).

## Review Focus

1. **An element dragged off the image:** spots clamp to the image, ROIs stay inside and keep their minimum size, line
   ends stay inside. Readings never index outside the frame. Tests in Tasks 1 and 3.
2. **Unit change (C/F/K) while stopped:** every element label switches unit at once, like the trackers (plan 1 fix).
   Test in Task 2.
3. **Reconnect or a camera of another size:** element positions stay inside the new frame (re-clamped), nothing
   crashes. Test in Task 2.
4. **The 11th spot, 6th line or 11th ROI:** refused, with the legacy warning and the magenta border. Then deleting one
   allows adding again. Test in Task 2.
5. **Right-click context menu with no camera / no elements:** delete items disabled, nothing crashes. Test in Task 6.

---

### Task 1: Core readings for spots and ROIs (and D32)

**Files:**
- Create: `core/include/ircam/measurements.h`, `core/src/measurements.cpp` (added to `core/CMakeLists.txt`)
- Modify: `docs/DEFECTS.md` (D32 row)
- Test: `tests/core/test_measurements.cpp` (added to the core test list)

**Interfaces:**
- Produces (namespace `ircam`):
  - `double spotTemperature(ThermalCameraDevice::IRCameraDeviceFormat* camera, const unsigned short* raw, std::uint32_t width, std::uint32_t height, double x, double y, float unitScale, float unitOffset)`
    - `x`, `y` are truncated to whole pixels, then clamped to [0, w−1] × [0, h−1] (D32).
    - It is `RMH_IRThermalCamera_ReadFramePixelTemperature × unitScale + unitOffset`.
  - `struct RoiStatistics { double max, min, average; std::uint32_t maxX, maxY, minX, minY, pixels; }`
  - `RoiStatistics roiStatistics(ThermalCameraDevice::IRCameraDeviceFormat* camera, const unsigned short* raw, std::uint32_t width, std::uint32_t height, double x0, double y0, double w, double h, float unitScale, float unitOffset)`
    - The rectangle is truncated and then clipped to the image.
    - It is `RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea` with unit conversion as in
      `RMH_ThermalViewer_ReadAndFormatROITempAndLabels`.

- [ ] **Step 1: Write the failing tests.** Use the `test_live_pipeline.cpp` fixture idea: a P2 camera from
  `setupLiveCamera(kThermalMasterP2, 256, 386)` and a raw field with a known ramp and one hot and one cold pixel.
  - `measurements: a spot reads its pixel`: equals `ReadFramePixelTemperature` at (100, 50), and after a unit change
    (scale 1.8, offset 32) equals that × 1.8 + 32.
  - `measurements: a spot past the edge reads the edge pixel (D32)`: x = 257.0 reads pixel 255 of the same row; the
    legacy routine at 257 would read row y+1, pixel 1.
  - `measurements: ROI statistics match the legacy routine`: on the rectangle (90, 40, 20, 20), max/min/avg and the
    extreme positions equal what `RMH_IRThermalCamera_ReadROIAreaPixelInfoInsideFrameArea` returns, and pixels == 400.
  - `measurements: an ROI hanging off the image is clipped`: (250, 180, 20, 20) gives pixels == 6 × 12.
- [ ] **Step 2: Run** `ctest --preset linux-gcc-debug -R core`. Expected: build failure (no `measurements.h`).
- [ ] **Step 3: Implement the two functions.** Add D32 to `docs/DEFECTS.md`: what, where, the reproduction, "fixed in
  the port (test `measurements: a spot past the edge…`)".
- [ ] **Step 4: Run the core tests.** They pass.
- [ ] **Step 5: Commit** `feat(core): spot and ROI readings for the live-view elements (D32 fixed)`.

### Task 2: `MeasurementModel`: the elements and their rules

**Files:**
- Create: `app/src/measurement_model.h`, `app/src/measurement_model.cpp` (added to `ircam_app`)
- Test: `tests/app/test_measurements.cpp` (new QTest executable `ircam_measurement_tests`, offscreen like
  `app.live_session`)

**Interfaces:**
- Consumes: `LiveSession` (frames, unit, `pipeline()->camera()`; add `LivePipeline::camera()` if missing),
  `StatusLog`, and Task 1's functions.
- Produces (namespace `ircam::app`):
  - `enum class ElementKind { Spot, Line, Roi }`.
  - `struct Spot { bool active; QPointF pos; double value; QString label; }` (label "TM<n>: …").
  - `struct Line { bool active; QPointF p0, p1; LineStatistics stats; QString maxLabel, minLabel; }`.
  - `struct Roi { bool active; QRectF rect; RoiStatistics stats; QString title, maxLabel, minLabel; }`.
  - `class MeasurementModel : public QObject`:
    - constructed as `(LiveSession*, StatusLog*, QObject* parent = nullptr)`;
    - `Q_INVOKABLE int add(int kind)`: returns the new index, or −1 at the limit (legacy warning);
    - `Q_INVOKABLE void remove(int kind, int index)`, `Q_INVOKABLE void removeAll(int kind)`,
      `Q_INVOKABLE void removeAllElements()`;
    - `Q_INVOKABLE void bringToFront(int kind, int index)` (the rendering order: the most recently grabbed on top);
    - `Q_INVOKABLE QVariantList order(int kind) const` (active indices, back to front);
    - `Q_INVOKABLE void moveSpot(int index, QPointF imagePos)`, `Q_INVOKABLE void moveLine(int index, QPointF p0, QPointF p1)`,
      `Q_INVOKABLE void setRoi(int index, QRectF rect)`: each clamps to the image (spots and line ends inside; ROI inside,
      at least the minimum size);
    - read access for QML: `Q_INVOKABLE QVariantMap spot(int)`, `line(int)`, `roi(int)` (fields as above, colours
      included);
    - `Q_PROPERTY(bool cursorEnabled …)`, `Q_INVOKABLE void setCursor(QPointF imagePos)` / `clearCursor()`,
      `Q_PROPERTY(QString cursorLabel …)` ("Temp: …");
    - `Q_PROPERTY(bool labelBackground …)` (default true; the trackers' QML reads it too);
    - colour properties `spotSelected`/`spotPassive`, `lineSelected`/`linePassive`, `roiSelected`/`roiPassive`,
      `maxColour`, `minColour`, with the legacy defaults;
    - `int count(int kind) const`, `bool refused(int kind) const` (the last add hit the limit; cleared by the next add or
      delete);
    - signal `changed()`.
  - Readings are refreshed on `LiveSession::frameProcessed` and on `stateChanged` (unit), all from
    `session->lastFrame()->thermal`. Lines use `linePixelCoordinates` + `lineStatistics` with rotation 0 and the native
    size.
  - On `pipelineChanged`, positions are clamped into the new frame size.

- [ ] **Step 1: Write the failing tests** (synthetic session, one frame, then stopped):
  - `addsTakeTheFirstFreeIndexUpToTheLimit`: 10 spots get indices 0..9; the 11th returns −1 with the warning text,
    and `refused(Spot)` is true; `remove(Spot, 3)` then `add` returns 3.
  - `limitsAndMessagesForLinesAndRois` (5 lines, 10 ROIs, their messages).
  - `newElementsStartWhereTheOriginalPutsThem`:
    - spot at (128, 96);
    - line (78, 96)–(178, 96);
    - ROI at (10, 10) sized 48 × (256/384 + 192/288)/2 = 32 wide and 32 × 192/256 = 24 high.
  - `spotReadingAndLabelFollowTheFrameAndUnit`: label == "TM1: " + `formatDotNetFixed(value, 3)` + " °C"; after the
    controller's F (stopped) it is in °F without a new frame.
  - `roiAndLineReadingsMatchTheCore`: equal `roiStatistics` / `lineStatistics` for their geometry; labels "Max: …",
    "Min: …"; ROI title "ROI 4" for index 3.
  - `movesAreClampedInsideTheImage`:
    - spot to (500, −20) goes to (255, 0);
    - ROI moved to x = 250 keeps its width and ends inside, and resized to 5×5 keeps the minimum
      (20 × 256/384 = 13.333, 20 × 192/288 = 13.333);
    - line ends clamp.
  - `bringToFrontOrdersBackToFront`.
  - `cursorLabel` ("Temp: …" at the pixel; empty when disabled).
  - `positionsSurviveACameraOfAnotherSize`: reopen with a smaller frame; positions are re-clamped and nothing crashes.
- [ ] **Step 2: Run them; expect a build failure.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run them, plus all app suites; they pass.**
- [ ] **Step 5: Commit** `feat(app): MeasurementModel — spots, lines, ROIs and cursor with the original's rules`.

### Task 3: Tools 4, 5, 7, 8, 9 through `ToolController`

**Files:**
- Modify: `app/src/tool_controller.h/.cpp`: optional `MeasurementModel*` (setter `setMeasurements`); AddSpot,
  AddLine, AddRoi, CursorTrack and DualPalette become ported; hotkeys 4, 5, 7, 8, 9.
- Modify: `app/src/live_session.h/.cpp`:
  - the dual-palette box `QRectF dualBox()` / `setDualBox(QRectF)` (image pixels; default as the original's rectangle
    id 1: (10, 10) at the initial ROI size);
  - `settings().dualPaletteEnabled` toggled through `setDualPaletteEnabled(bool)` (emits `stateChanged`).
- Modify: `app/quick/thermal_image_item.cpp`: pass the dual box to the renderer (`setDualBox`) when enabled.
- Modify: `app/quick/viewfinder_app.h/.cpp`: own a `MeasurementModel`, wire it to the tools, and expose it to QML as
  `measurements`.
- Test: `tests/app/test_measurements.cpp`, `tests/app/test_viewfinder.cpp`

**Interfaces:**
- Consumes: Task 2's model.
- Produces: borders per Global Constraints; `ToolController::ported()` true for these five.

- [ ] **Step 1: Write the failing tests:**
  - `toolsAddElementsAndShowTheLegacyBorders`: 4 adds a spot and the border is lime; 11 presses make it magenta and
    write the warning; deleting all makes it grey.
  - `dualPaletteToolTogglesTheBox`: 9 sets `dualPaletteEnabled` and the border; the drawn image inside the box uses the
    dual palette. Viewfinder test: grab and compare one pixel inside the box with `mapCpu(box)`.
  - `cursorToolEnablesTheCursorLabel` (8).
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run all suites; pass.**
- [ ] **Step 5: Commit** `feat(app): add-spot/line/ROI, cursor and dual-palette tools`.

### Task 4: QML elements: spots, lines, ROIs, cursor, dual box

**Files:**
- Create in `app/quick/qml/`:
  - `SpotItem.qml`: a draggable crosshair in the element colour, with the "TM<n>: …" label;
  - `LineItem.qml`: Qt Quick Shapes line, two draggable end handles, the body drags the whole line, and the Max/Min
    extreme crosshairs and labels;
  - `RoiItem.qml`: a rectangle with the "ROI <n>" title, drag the body, resize from the four corners, and the Max/Min
    extreme crosshairs and labels;
  - `CursorLabel.qml`: follows the pointer while the cursor tool is on;
  - `DualBoxItem.qml`: like the ROI but titled "Palette", no readings.
- Modify: `app/quick/qml/Viewfinder.qml`: Repeaters over the model's `order(kind)`, in front of the trackers. All
  positions go through `image.imageToItem`; drags convert back with a new
  `Q_INVOKABLE QPointF ThermalImageItem::itemToImage(double x, double y) const` (add to Task 5 of plan 1's item, with a
  test).
- Modify: `app/CMakeLists.txt`, `app/quick/CMakeLists.txt` (`QuickShapes`)
- Test: `tests/app/test_viewfinder.cpp`

**Interfaces:**
- Consumes: `measurements` (Task 2), `image.imageToItem` / `itemToImage`.
- Produces `objectName`s: `"spot.<n>"`, `"line.<n>"`, `"roi.<n>"`, `"cursorLabel"`, `"dualBox"`, each with its handles
  `"…handle.0"` / `"…handle.1"` (line ends) and `"…corner.br"` (ROI resize).

- [ ] **Step 1: Write the failing tests:**
  - `itemToImageInvertsImageToItem` (at two window sizes, fixed aspect on and off);
  - `dragASpotMovesItsReading`: mouse drag on "spot.1" by 40 screen px; the model position moves by 40 × 256 / image
    width, and the label changes to the new pixel's reading;
  - `dragALineEndAndBody`;
  - `resizeAnRoiFromTheCorner` (the minimum size holds);
  - `grabbingAnElementBringsItToFront` (`order` ends with it; selected colour lime, the others white);
  - `cursorLabelFollowsThePointer` (on: moves; off: hidden).
- [ ] **Step 2: Run; fail.** **Step 3: Implement** (selected = the element being dragged or last clicked, as the
  original). **Step 4: Run on Wayland and under Xvfb; pass.**
- [ ] **Step 5: Commit** `feat(quick): spots, lines, ROIs, cursor label and dual box on the viewfinder`.

### Task 5: Live-view context menu (these elements' entries)

**Files:**
- Create: `app/quick/qml/LiveContextMenu.qml` (Controls `Menu`, A1-styled)
- Modify: `app/quick/qml/Viewfinder.qml` (right-click on the image opens it)
- Test: `tests/app/test_viewfinder.cpp`

**Interfaces:** the entries, with the original's captions and in its order (`LiveViewStream.h` `LiveViewContextStrip`):
- "Invert Color Palette" with "Invert Live View Palette", "Invert Live View Dual Palette" and "Invert ColorBar
  Background Palette" (`settings().invertLive/invertDual/invertBackground`; add `LiveSession` setters that emit
  `stateChanged`);
- the delete submenus for lines, ROIs and temperature labels (one item per index, enabled only when active);
- "Delete All";
- "Enable Label Background" (checkable; drives `measurements.labelBackground` and the trackers);
- the colour entries for lines, ROIs, temperature labels and label colours: a Controls `ColorDialog`, setting the
  model's colour properties;
- "Change Z-Order": bring the element under the pointer to the front.
- Copy the exact captions from `src/LiveViewStream.h` (grep each `ToolStripMenuItem->Text`) into the QML as written.
- Each entry gets an `objectName` `"menu.<legacyItemName>"` (for example `"menu.deleteAllToolStripMenuItem2"`), so the
  parity map can point to it.

- [ ] **Step 1: Write the failing tests:**
  - `contextMenuDeletesAndToggles`: delete line 2 via its item; "Delete All" clears everything; "Enable Label
    Background" toggles the model and the trackers' background;
  - `contextMenuWithNothingIsSafe` (no camera, no elements: the delete items are disabled, opening does not crash);
  - `invertEntriesFlipTheSettings`.
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run all; pass.**
- [ ] **Step 5: Commit** `feat(quick): the live view's context menu for elements, colours and inversion`.

### Task 6: Parity map, docs

**Files:**
- Modify: `app/parity-map.json`: mark ported, each with the element `objectName` and the covering test:
  - LiveViewTools Add Spot/Line/ROI, Cursor and Dual Palette (`tool.*`);
  - LiveViewStream's context-menu wirings implemented in Task 5 (`menu.*`).
- Modify: `PROGRESS.md` (plan 2 section), `docs/PARITY.md` (LV-03..LV-07, LV-16 and the LV-17/LV-19 parts → app),
  `docs/DEFECTS.md` (D32 from Task 1)
- Test: `python3 tools/port/parity_map.py --check`, `everyPortedParityItemExists`

- [ ] **Step 1: Update the map; run** `parity_map.py --check` and the viewfinder test `everyPortedParityItemExists`. Both
  pass, with the ported count increased.
- [ ] **Step 2: Docs; commit** `docs,port: measurements ported (parity map, PARITY, PROGRESS)`.
- [ ] **Step 3: Push, open the PR, watch CI on both platforms, and merge when green** (after the final review per the
  executing skill).

<!-- SPDX-License-Identifier: MIT -->
# Viewfinder Polish Implementation Plan (Part A of the tracking/clarity design)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** fix what the owner hit while using the viewfinder.
- Zoom-window crosshairs that glide like the main ones and can be hidden.
- Roomy MAX/MIN tape tags.
- Tracker labels kept clear of the tape.
- Undo/redo.
- A distinct colour per spot.
- "Fit"/"Linked" for the zoom box over the palette box.

**Architecture:**
- **UI-neutral C++ in `app/src` or `app/quick` models:**
  - region trackers in `TrackerModel`;
  - an `UndoHistory` of screen-state snapshots;
  - colours in `MeasurementModel`;
  - the fit/link in `LiveSession`.
- **QML** draws and calls them.
- Readings never change.

**Tech Stack:** C++20, Qt 6.10 Quick/QuickControls2, QTest.

**Spec:** `docs/superpowers/specs/2026-12-12-tracking-clarity-design.md` §2 (Part A), approved by the owner on
2026-12-12. It extends `docs/superpowers/specs/2026-12-10-viewfinder-ui-design.md`; read both.

## Global Constraints

- **Readings:** display-only changes; `LiveFrame` temperatures and every reading stay as they are.
- **Zoom marks:** the same motion as the main trackers: `Spring` (ω = 75), `subPixelExtreme`, `StickyExtreme` with
  `TrackerModel::stickyThreshold` (default 0.1 °C), and `exactTracking` snaps.
- **Undo:**
  - Ctrl+Z undoes; Ctrl+Shift+Z and Ctrl+Y redo.
  - At least 50 steps; a new action clears the redo history; one drag is one step.
  - Toasts say "Undo: <what>" / "Redo: <what>".
  - Covered: add, delete (one, a kind, all), move/resize of spots, lines, ROIs, the dual box and the zoom box, and
    context-menu colour changes.
  - Not covered: camera, palette, unit, rotation, split view.
- **Spot colours (in index order TM1…TM10):** lime #d4ff3a, magenta #ff3ad4, cyan #3ae8ff, yellow #ffe83a,
  orange #ff9a3a, white #ffffff, pink #ff7aa8, sky blue #6ab8ff, mint #6affb8, violet #b48cff.
  - Every spot keeps its dark outline. The selected one gets a highlight ring. Label chips carry a colour stripe.
  - "Classic Spot Colors" (context menu, checkable, default off) restores the original's selected/passive colours.
- **Fit:**
  - The chip shows "Fit" while the zoom box overlaps the visible dual box.
  - Clicking it sets the zoom box to the smallest frame-aspect box containing the dual box, centred on it, kept in
    the frame. The chip then shows "Linked", and the zoom box follows dual-box moves and resizes.
  - Dragging the zoom box, or clicking "Linked", unlinks.
- All earlier plan constraints apply (A1 look, motion ≤ 300 ms, Windows builds, MIT headers, no sudo, hotkeys skip
  text fields).

## Review Focus

1. **Undo after the camera's frame size changed:** restored positions are re-clamped into the frame; no element sits
   outside the image. Test in Task 4.
2. **Ctrl+Z while dragging, or with the right-click menu open:** no half-applied state, no crash. Test in Task 4.
3. **Fit with the dual box at the frame edge, or larger than the frame's aspect allows:** the zoom box stays inside
   and keeps its aspect. Test in Task 5.
4. **Classic colours toggled with spots present:** colours switch at once; Selected/Passive menu colours apply only
   in classic mode. Test in Task 3.
5. **Zoom marks while the zoom box is moved fast or resized smaller than the marks:** marks stay inside the region
   and never show for a region with no pixels. Test in Task 1.

---

### Task 1: Zoom-window crosshairs: smooth, sticky, can be hidden

**Files:**
- Modify: `app/quick/tracker_model.h/.cpp`; `app/quick/qml/ZoomPane.qml`, `app/quick/qml/Viewfinder.qml` (pass
  `trackers`)
- Test: `tests/app/test_viewfinder.cpp`

**Interfaces:**
- Produces:
  - `Tracker* TrackerModel::zoomMaximum()` / `zoomMinimum()` (Q_PROPERTY CONSTANT);
  - `Q_PROPERTY(bool zoomMarks READ zoomMarks WRITE setZoomMarks NOTIFY settingsChanged)` (default true).
- Behaviour:
  - While split view is on, each frame takes the zoom box's extreme pixel from `ircam::roiStatistics` over the
    box, then the `StickyExtreme` neighbourhood search (the value function is NaN outside the rounded box), then
    `subPixelExtreme`, clamped to the box.
  - Labels "Max: …" / "Min: …".
  - The quadrant comes from the position relative to the box.
  - `advance()` shows them while `splitView && zoomMarks`.
- In `ZoomPane.qml`, two `TrackerCrosshair`s with objectNames `zoom.max` / `zoom.min` replace the `ExtremeMark`s.
  `MeasurementModel::zoom` stays.
- Right-click in the zoom pane opens a `Menu` (objectName `zoomMenu`) with a checkable "Show Max/Min" (objectName
  `menu.zoomShowMarks`) bound to `zoomMarks`.

- [ ] **Step 1: Write the failing tests:**
  - `zoomMarksGlideAndStayInTheRegion`:
    - split on, box (60, 40, 64, 48), frames running;
    - `trackers().zoomMaximum()->isVisible()`;
    - its `position()` lies inside the box (inclusive) on every frame for 1 s;
    - after `setZoomBox(QRectF(10, 10, 32, 24))` it stays inside the new box within 200 ms;
    - with `exactTracking` off, `target() != position()` right after a jump (it glides).
  - `zoomMarksCanBeHidden`: trigger `menu.zoomShowMarks`; `zoom.max` hides; trigger again; it shows.
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run on Wayland and under Xvfb; pass.**
- [ ] **Step 5: Commit** `feat(quick): smooth zoom-window crosshairs that can be hidden`.

### Task 2: Roomy tape tags; tracker labels clear of the tape

**Files:**
- Modify: `app/quick/temperature_tape_item.h/.cpp` (tag drawing), `app/quick/qml/TrackerCrosshair.qml`
- Test: `tests/app/test_viewfinder.cpp`

**Interfaces:**
- Produces `Q_INVOKABLE QRectF TemperatureTapeItem::tagRect(int tag) const`: the drawn tag body in item coordinates.
- Drawing:
  - the tag body is as wide as its text plus 6 px padding each side, plus the arrow;
  - its left edge is at least 2 px inside the item, and it extends from the strip's left side;
  - text centred.
- Hit-testing stays `ColorBarModel`'s (the drag works as now).
- `TrackerCrosshair`'s label goes left of the cross when its right edge would pass `image.overlayRight`, and right
  when its left edge would pass 0. The quadrant rule decides otherwise.

- [ ] **Step 1: Write the failing tests:**
  - `tapeTagsFitTheirText`: for both tags at 640 × 480 and 1280 × 800:
    - `tagRect.left() >= 2`;
    - `tagRect.width() >= QFontMetrics(font).horizontalAdvance("MAX") + 12`.
  - `trackerLabelsStayLeftOfTheTape`:
    - window 520 × 390, the centre tracker on (press `CentreTrack`);
    - the label's right edge in scene ≤ the tape's left edge.
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run; pass.**
- [ ] **Step 5: Commit** `fix(quick): roomy MAX/MIN tags; tracker labels clear of the tape`.

### Task 3: A distinct colour per spot, with "Classic Spot Colors"

**Files:**
- Modify: `app/src/measurement_model.h/.cpp`; `app/quick/qml/SpotItem.qml`, `ElementLabel.qml` (accent stripe),
  `LiveContextMenu.qml`
- Test: `tests/app/test_measurements.cpp`, `tests/app/test_viewfinder.cpp`

**Interfaces:**
- Produces:
  - `static QColor MeasurementModel::distinctColour(int index)` (the list above);
  - `Q_PROPERTY(bool classicColours MEMBER … NOTIFY changed)` (default false);
  - `spot(i)` gains `"selected"` (bool), and `"colour"` follows the mode.
- `ElementLabel` gains `property color accent` (transparent = no stripe).
- Menu entry: "Classic Spot Colors" (objectName `menu.classicSpotColors`, checkable), placed after "Change Crosshair
  Colors".

- [ ] **Step 1: Write the failing tests:**
  - `spotsTakeDistinctColours`: add 3 spots; colours are `distinctColour(0..2)`; `selected` follows `bringToFront`.
  - `classicColoursRestoreSelectedAndPassive`:
    - set `classicColours`;
    - the selected spot is `spotSelected` and the others `spotPassive`;
    - `applyColour("labelPassiveColorToolStripMenuItem", c)` changes passive spots only in classic mode.
  - Update `grabbingAnElementBringsItToFront` to check the highlight (the `SpotItem`'s `selected` property) instead
    of the colour, and check classic colours under `classicColours`.
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run; pass.**
- [ ] **Step 5: Commit** `feat(app): a distinct colour per spot, classic colours as an option`.

### Task 4: Undo and redo

**Files:**
- Create: `app/src/undo_history.h/.cpp` (add to `app/CMakeLists.txt`)
- Modify:
  - `app/src/measurement_model.h/.cpp`: `struct State`, `State state() const`, `void restore(const State&)`, with
    restore re-clamping to the current frame;
  - `app/src/live_session.h/.cpp`: restore the dual and zoom boxes;
  - `app/quick/viewfinder_app.h/.cpp`: owns `UndoHistory`, initial property `undo`;
  - `app/quick/hotkey_filter.cpp`: Ctrl+Z, Ctrl+Shift+Z, Ctrl+Y;
  - QML press handlers: `SpotItem`, `LineItem`, `BoxFrame` owners, menu actions.
- Test: `tests/app/test_measurements.cpp` (history), `tests/app/test_viewfinder.cpp` (keys, drags)

**Interfaces:**
- Produces `class UndoHistory : QObject`:
  - `UndoHistory(MeasurementModel*, LiveSession*, StatusLog*)`;
  - `Q_INVOKABLE void checkpoint(const QString& what)`: saves the state before a change;
  - `Q_INVOKABLE bool undo()` and `Q_INVOKABLE bool redo()`;
  - `Q_PROPERTY(bool canUndo/canRedo NOTIFY changed)`;
  - `static constexpr int kDepth = 100`.
- A checkpoint equal to the current state when undone is skipped, so a click without a move costs nothing.
- `MeasurementModel`'s add/remove/removeAll/removeAllElements call `checkpoint` through an optional
  `setUndo(UndoHistory*)`. QML calls `undo.checkpoint("move TM2")` on press.

- [ ] **Step 1: Write the failing tests:**
  - `undoAndRedoElementChanges`:
    - add spot, move it, add ROI, remove all;
    - undo ×4 returns to empty, with each intermediate state exact;
    - redo ×4 returns to removed;
    - a new action after an undo clears redo.
  - `undoSkipsUnchangedCheckpoints`: two checkpoints with no change between them, then one change; one undo
    restores it.
  - `undoReclampsAfterAFrameSizeChange` (Review Focus 1): via `LiveSession::noteFrameSize(QSize(160, 120))`.
  - `ctrlZUndoesADrag`: drag spot 1, Ctrl+Z; the position is back and a toast "Undo: move TM1" was logged.
  - `ctrlZDuringADragIsSafe` (Review Focus 2): press, Ctrl+Z, move, release; no crash; the state is consistent.
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run; pass.**
- [ ] **Step 5: Commit** `feat(app): undo and redo for the elements on screen`.

### Task 5: Fit and link the zoom box to the palette box

**Files:**
- Modify: `app/src/live_session.h/.cpp`, `app/src/element_geometry.h`, `app/quick/qml/ZoomBoxItem.qml`
- Test: `tests/app/test_measurements.cpp`, `tests/app/test_viewfinder.cpp`

**Interfaces:**
- Produces:
  - `QRectF fitAspectBoxAround(QRectF r, QSize frame)` (element_geometry);
  - `Q_INVOKABLE void LiveSession::fitZoomToDualBox()`;
  - `Q_PROPERTY(bool zoomLinked READ zoomLinked WRITE setZoomLinked NOTIFY stateChanged)`.
- `setDualBox` refits while linked. A user `setZoomBox` unlinks.
- Chip: objectName `zoomBox.fit`. Text "Fit" or "Linked"; visible while the boxes overlap and the dual box is shown,
  or while linked.

- [ ] **Step 1: Write the failing tests:**
  - `fitWrapsTheDualBoxInTheFrameAspect`:
    - dual (100, 80, 40, 40) → zoom w = 53.333, h = 40, centred on (120, 100);
    - dual (230, 150, 26, 40) at the edge → inside the frame, aspect kept;
    - dual larger than the frame's aspect allows → the whole frame.
  - `linkedZoomFollowsTheDualBox`: fit, move the dual box; the zoom box follows; a user `setZoomBox` unlinks.
  - `fitChipAppearsWhenTheBoxesOverlap`: the chip is hidden apart, shows "Fit" when overlapping, and "Linked" after
    a click.
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run; pass.**
- [ ] **Step 5: Commit** `feat(quick): fit and link the zoom box to the palette box`.

### Task 6: Docs

- Modify:
  - `PROGRESS.md` (a "Viewfinder polish" section);
  - `docs/DECISIONS.md` (ADR-019: distinct spot colours by default, classic as an option; undo scope);
  - `docs/PARITY.md` (LV-17: per-spot colours and classic mode).
- [ ] **Step 1: Write; commit** `docs: viewfinder polish (PROGRESS, ADR-019, PARITY)`.
- [ ] **Step 2: Final review; push, PR, CI on both platforms, merge when green.**

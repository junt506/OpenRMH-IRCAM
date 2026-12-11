<!-- SPDX-License-Identifier: MIT -->
# Viewfinder Zoom and Rotation Implementation Plan (plan 2b of the Viewfinder series)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** add the original's split view with its zoom window (LV-08) and live-view rotation (LV-15) to the Qt Quick
viewfinder. Spots, lines, ROIs, the cursor, the dual box and the trackers all keep working at every rotation. The
parity map marks each wiring as ported.

**Architecture:**
- **Renderer:** `ThermalRenderer` (render/) learns two view settings: a quarter-turn rotation and a source window
  (the part of the frame to show). The bit-exact palette path is unchanged.
- **App:** `LiveSession` owns the view state: rotation, wheel rotation on/off, split view on/off and the zoom box. It
  is UI-neutral and tested without a window.
- **Geometry:** `ThermalImageItem` gains rotation-aware `imageRect`, `imageToItem` and `itemToImage`.
  - Every element already draws and drags through these, so elements follow the image.
  - The model keeps image coordinates and its readings are unchanged.
- **Zoom:** a second `ThermalImageItem` shows the zoom box's region, in a `SplitView` beside the main view.
- **Menu:** the zoom box is a `BoxFrame` with a locked aspect. The context menu and the R hotkey get the original's
  entries.

**Tech Stack:** C++20, Qt 6.10 Quick/QuickControls2, OpenGL 3.3, doctest (render), QTest (app), Python 3 (parity map).

**Spec:** `docs/superpowers/specs/2026-12-10-viewfinder-ui-design.md` (approved). Plans 1 and 2:
`docs/superpowers/plans/2026-12-10-viewfinder-shell.md` and `docs/superpowers/plans/2026-12-11-viewfinder-measurements.md`
(merged). Read all three.

## Global Constraints

Everything except layout and look matches the original (`src/RMH_OpenGL_Winforms.h`, `src/RMH_LiveView_ZoomWindow.h`,
`src/LiveViewStream.h`, `src/RMH_Application_ThermalViewer.cpp`). Exact values:

- **Rotation** (`LiveViewRotationDegrees`):
  - The states are 0, 90, 180 and 270, default 0. They are not persisted.
  - The legacy names the image turned counter-clockwise: 90 shows the image's top edge on the left.
  - **CCW** (`RMH_OpenGL_RotateLiveViewCCW`) adds 90, so 270 → 0. **CW** subtracts 90, so 0 → 270.
  - **Hotkey:** R turns CW. It is "taken" in `ToolController::hotKey` today.
  - **Mouse wheel** over the image turns the image only while "Live View Mouse Wheel Rotation" is enabled (default
    off). `angleDelta().y() < 0` turns CW; anything else turns CCW.
  - **Fit:** at 90 and 270 the fixed-aspect fit uses the swapped frame (H × W).
  - **Colour bar:** does not rotate.
- **Rotation menu entries** (captions and item names exactly as `LiveViewStream.h`):
  - "Live View Mouse Wheel Rotation" (`LiveViewMWRotationStripMenuItem`) is a submenu with "Enable"
    (`toolStripMenuItem2`) and "Disable" (`toolStripMenuItem3`), not checkable;
  - "Rotate Live View Image CW" (`RotateLiveViewCWStripMenuItem`);
  - "Rotate Live View Image CCW" (`RotateLiveViewCCWStripMenuItem`).
  - All three are enabled once a camera is open.
- **Split view:**
  - **Entry:** "Toggle Live View Split View" (`LiveViewSplitViewToolStripMenuItem`), enabled once a camera is open,
    off by default and not persisted.
  - **Pane split:** every toggle sets the split to 50 % of the live area (`_LiveViewStream_DefaultSplitterDistanceRatio`).
    The main pane is at least 385 px wide and the zoom pane at least 200 px. The border can be dragged.
  - **The zoom box:** the "Zoom" rectangle on the main view, in the ROI selected/passive colours, shown only while
    split view is on.
    - Default (10, 10, `InitialRectWidth` × `InitialRectWidth`·H/W), i.e. 32 × 24 on the P2.
    - Aspect locked to W/H: an edge sets the other side from it (top/bottom → width = height·W/H; left/right →
      height = width·H/W).
    - Minimum 20·W/384 × 20·H/288, kept inside the frame.
  - **The zoom pane:** shows the zoom box's region of the same palette-mapped frame (palette, inversion and dual box
    included), with linear filtering (`GL_LINEAR`), at the main view's rotation and fixed-aspect setting, on a
    (0.1, 0.1, 0.1) background.
- **Port choices** (ADR-018, written in Task 6; the owner's "keep every feature" holds, these only make features
  behave):
  1. **Elements stay on the object when the image rotates.** The original stores spots, lines and boxes in screen
     positions, so after a rotation they measure a different part of the scene. The port keeps image coordinates and
     the elements turn with the image. Readings are those of the same pixels.
  2. **The zoom pane shows the region's Max and Min marks with labels.** The original computes them every frame
     ("ZOOM TEMPERATURE LABELS - NOT FINISHED !!!", `RMH_Application_ThermalViewer.cpp`) but never draws them.
  3. **The cursor label's X/Y are image pixels.** The original prints screen positions, which change meaning with
     rotation.
- **Out of scope:** the histogram's "Zoom Window" source (`liveViewToolStripMenuItem`) comes with the histogram plan.
  `LiveSession` exposes the zoom box and split flag it needs.
- **Tracker label placement** follows the original's quadrant remap (Q1 = right-top … Q4 = right-bottom, from image
  position):
  - 90°: Q1→Q2, Q2→Q3, Q3→Q4, Q4→Q1;
  - 180°: Q1→Q3, Q2→Q4, Q3→Q1, Q4→Q2;
  - 270°: Q1→Q4, Q2→Q1, Q3→Q2, Q4→Q3.
- All plan 1 and plan 2 constraints still apply (A1 look, motion ≤ 300 ms, Windows builds, MIT headers, no sudo,
  hotkeys skip text fields, ADR-017 edge reach).

## Review Focus

1. **Rotation with fixed aspect off** (stretch): an element dragged at 90° moves along the pointer, and
   `itemToImage(imageToItem(p)) == p`. Test in Task 3.
2. **Resizing an ROI or the zoom box by an edge at 90°/270°:** the side under the pointer moves, not its image-space
   neighbour. Test in Task 3 (ROI) and Task 4 (zoom box).
3. **The zoom box at the frame edge, resized to below the minimum:** the aspect lock and the minimum both hold, and the
   box stays inside. Test in Task 4.
4. **Split view toggled with no camera, or the window narrower than 385 + 200 px:** nothing crashes; the menu entry is
   disabled without a camera; the panes keep their minimums or the zoom pane closes. Test in Task 5.
5. **A camera of another size while split and rotated:** the zoom box is re-clamped (`frameSizeChanged`) and the panes
   still show the right region. Test in Task 2.

---

### Task 1: Renderer rotation and source window

**Files:**
- Modify: `render/include/ircam/render/thermal_renderer.h`, `render/src/thermal_renderer.cpp` (vertex/texcoord setup)
- Test: `tests/render/test_thermal_renderer.cpp`

**Interfaces:**
- Produces:
  - `void ThermalRenderer::setView(int rotationDegrees, float u0, float v0, float u1, float v1)`;
  - rotation ∈ {0, 90, 180, 270} in the legacy sense (90 = top edge on the left);
  - (u0, v0)–(u1, v1) is the source window in normalised frame coordinates, default (0, 0)–(1, 1);
  - other rotation values are treated as 0.
- `renderExact` stays unrotated and full-frame (the verification path). `renderGray(w, h, upscale)` honours the view.

- [ ] **Step 1: Write the failing tests:**
  - `renderer: rotation 90 shows the top edge on the left`: a 4×3 ramp (W = 4, H = 3), `renderGray(3, 4, Nearest)` at
    90 gives `out[y][x] = in[x][W−1−y]` (`in[row][col]`). Likewise 180 at (4, 3): `out[y][x] = in[H−1−y][W−1−x]`, and 270
    at (3, 4): `out[y][x] = in[H−1−x][y]`.
  - `renderer: a source window shows that region`: window (0.25, 0, 0.75, 0.5) at native size of the window equals the
    crop, nearest.
  - `renderer: renderExact ignores the view` (unchanged bytes with any view set).
- [ ] **Step 2: Run; fail.** **Step 3: Implement** (texcoords of the full-viewport quad from the window and rotation;
  the upscalers sample the same coordinates). **Step 4: Run render.unit; pass.**
- [ ] **Step 5: Commit** `feat(render): quarter-turn rotation and a source window`.

### Task 2: View state in `LiveSession` (rotation, wheel, split view, zoom box)

**Files:**
- Modify: `app/src/live_session.h/.cpp`, `app/src/element_geometry.h` (aspect-locked clamp), `app/src/tool_controller.cpp`
  (R)
- Test: `tests/app/test_live_session.cpp` (or the session test file in `tests/app`), `tests/app/test_measurements.cpp`

**Interfaces:**
- Produces `LiveSession` Q_PROPERTYs (NOTIFY `stateChanged`):
  - `int rotation` with `Q_INVOKABLE void rotateCw()` and `rotateCcw()`;
  - `bool wheelRotation` (setter);
  - `bool splitView` (setter);
  - `QRectF zoomBox` (setter: aspect-locked clamp; it keeps the side the caller changed). Rule: a box whose
    width/height ratio differs from W/H is fixed from its width, unless `setZoomBox(QRectF, bool fromHeight)` says
    otherwise. Lock first, then minimum, then inside the frame.
- `QRectF keepAspectBoxInFrame(QRectF r, QSize frame, bool fromHeight)` in `element_geometry.h`.
- `noteFrameSize` re-clamps the zoom box too. On a new size the default zoom box is recomputed if the box was never
  moved.
- `ToolController::hotKey('R')` → `session->rotateCw()`.

- [ ] **Step 1: Write the failing tests:**
  - `rotationStepsLikeTheOriginal` (CW from 0 → 270 → 180 …, CCW 270 → 0);
  - `zoomBoxDefaultsAndLocksItsAspect` (default 10, 10, 32, 24 on the P2; a 50-wide request gets height 37.5; from
    height 30 gets width 40; below the minimum gives the aspect-locked minimum; at the right edge it stays inside);
  - `zoomBoxFollowsAFrameOfAnotherSize` (through `noteFrameSize`);
  - `rHotkeyRotatesClockwise` (measurement or session suite with `ToolController`).
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run; pass.**
- [ ] **Step 5: Commit** `feat(app): rotation, wheel rotation, split view and zoom box in LiveSession`.

### Task 3: Rotation on the viewfinder

**Files:**
- Modify:
  - `app/quick/thermal_image_item.h/.cpp`: rotation from the session, passed to `setView`;
  - `imageRect`: the displayed rectangle, fitted to the swapped frame at 90/270;
  - `imageToItem` / `itemToImage` with the legacy formulas, in item space;
  - new `Q_INVOKABLE int displayQuadrant(int imageQuadrant) const` (the remap table).
- Modify: `app/quick/qml/TrackerCrosshair.qml` (uses `displayQuadrant`), `BoxFrame.qml`.
  - Boxes are drawn from the min/max of their mapped corners.
  - An edge or corner handle names a screen side; map it to the image side for the session's rotation:
    - 90: screen left = image top, screen right = image bottom, screen top = image right, screen bottom = image left;
    - 180: each side maps to its opposite;
    - 270: the inverse of 90.
- Modify: `Viewfinder.qml` (the wheel: `WheelHandler` or the background `MouseArea.onWheel` while `wheelRotation`; it
  does not eat the wheel when off).
- Test: `tests/app/test_viewfinder.cpp`

- [ ] **Step 1: Write the failing tests:**
  - `itemToImageInvertsImageToItemAtEveryRotation` (4 rotations × fixed on/off × two window sizes);
  - `rotatedImageIsDrawnRotated`: grab at 90°; the image pixel (0, 0) colour appears at the screen's bottom-left of the
    image rect, using the `mapCpu` colours like `dualPaletteBoxIsDrawnWithTheDualPalette`;
  - `dragASpotAtNinetyDegrees` (40 px right on screen moves the spot in image y);
  - `roiEdgeUnderThePointerMovesAtNinetyDegrees` (screen right edge → image bottom grows);
  - `trackerLabelsRemapTheirQuadrant` (each rotation, the label side as the table);
  - `wheelRotatesOnlyWhenEnabled`.
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run on Wayland and under Xvfb; pass.**
- [ ] **Step 5: Commit** `feat(quick): rotation on the viewfinder, elements turning with the image`.

### Task 4: The zoom box and the zoom pane

**Files:**
- Create: `app/quick/qml/ZoomBoxItem.qml`
  - `BoxFrame` titled "Zoom", objectName `zoomBox`, in the ROI colours;
  - edges call `session.setZoomBox(rect, fromHeight)`: top/bottom edges are from height, left/right from width;
  - corners follow the dominant drag axis.
- Create: `app/quick/qml/ZoomPane.qml`: a `ThermalImageItem` (objectName `zoomImage`) and the region's Max/Min marks
  (`ExtremeMark`, readings from `ircam::roiStatistics` over the zoom box).
- Modify:
  - `app/quick/thermal_image_item.h/.cpp`: `Q_PROPERTY(QRectF sourceRect)` (image pixels; empty = whole frame) and
    `Q_PROPERTY(bool forceLinear)`;
  - `imageRect` / `imageToItem` / `itemToImage` account for the source rect.
- Modify: `app/src/measurement_model.h/.cpp`: `Q_PROPERTY(QVariantMap zoom)` with {max, min, maxPos, minPos,
  maxLabel, minLabel}, refreshed with the others while split view is on.
- Modify: `Viewfinder.qml`: a `SplitView` with the main view and the zoom pane; minimums 385 / 200; a toggle sets the
  split to 50 %.
- Test: `tests/app/test_viewfinder.cpp`, `tests/app/test_measurements.cpp`

- [ ] **Step 1: Write the failing tests:**
  - `zoomPaneShowsTheZoomBoxRegion`: split on, box (60, 40, 64, 48), stopped frame. The pane's centre pixel colour
    equals `mapCpu` at image (92, 64), within the linear-filter tolerance (compare against the bilinear mix of the 4
    neighbours, ±2).
  - `zoomPaneFollowsRotation`.
  - `zoomBoxKeepsItsAspectWhenAnEdgeIsDragged` (right edge +40 px → height follows; at the frame edge it stays
    inside).
  - `zoomBoxShowsOnlyInSplitView`.
  - `zoomReadingsAreTheRegionsExtremes` (model; equals `roiStatistics` of the box).
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run on Wayland and under Xvfb; pass.**
- [ ] **Step 5: Commit** `feat(quick): split view with the zoom window`.

### Task 5: Context-menu entries and enabling

**Files:**
- Modify: `app/quick/qml/LiveContextMenu.qml`. Insert in the original's order:
  - before "Invert Color Palette": "Toggle Live View Split View", then a separator;
  - after it: a separator, "Live View Mouse Wheel Rotation" ▸ Enable / Disable, "Rotate Live View Image CW",
    "Rotate Live View Image CCW", then a separator.
  - objectNames are `menu.<legacy name>`; all are enabled with `live`.
- Test: `tests/app/test_viewfinder.cpp`

- [ ] **Step 1: Write the failing tests:**
  - `contextMenuRotatesAndSplits` (each entry's effect; captions as above);
  - `splitViewEntriesWithNoCameraAreDisabled` (and triggering them is safe);
  - `splitViewSurvivesANarrowWindow` (500 px wide: no crash; the panes respect their minimums or the zoom pane
    collapses).
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run; pass.**
- [ ] **Step 5: Commit** `feat(quick): rotation and split-view entries in the live context menu`.

### Task 6: Parity map, docs

**Files:**
- Modify: `app/parity-map.json`. Mark as ported, with element and test:
  - `LiveViewSplitViewToolStripMenuItem`;
  - `RotateLiveViewCWStripMenuItem` and `RotateLiveViewCCWStripMenuItem`;
  - `toolStripMenuItem2` and `toolStripMenuItem3` (EnableDisableMouseWheelRotation).
- Modify: `docs/PARITY.md` (LV-08, LV-15 → app), `docs/DECISIONS.md` (ADR-018: the three port choices above),
  `PROGRESS.md` (plan 2b section).
- Test: `python3 tools/port/parity_map.py --check`, `everyPortedParityItemExists`

- [ ] **Step 1: Update the map; both checks pass with the ported count increased.**
- [ ] **Step 2: Docs; commit** `docs,port: zoom and rotation ported (parity map, PARITY, ADR-018)`.
- [ ] **Step 3: Final review; push, PR, CI on both platforms, merge when green.**

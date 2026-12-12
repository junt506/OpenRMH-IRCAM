<!-- SPDX-License-Identifier: MIT -->
# Smart Tracking Implementation Plan (Part B of the tracking/clarity design)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** up to 10 zoomed tiles that follow things warmer than their surroundings, in a panel on the right, each
joined to its target by a coloured outline and line, with presets, a sensitivity slider, Movement, pin and dismiss.

**Architecture:**
- **Core (pure C++):**
  - `WarmDetector` turns a frame's temperature field into warm objects: local background, threshold, connected
    components, preset filters, a movement mask;
  - `WarmTracker` keeps their identities over time: prediction, association, grace, pins, dismissals, a cap of 10.
- **App:** a UI-neutral `TrackingModel` (QObject) runs them on each processed frame and exposes the tracks to QML.
- **QML:**
  - a `TrackingPanel` of tiles (`ThermalImageItem` with `sourceRect`) on the right, shared with the split view's zoom
    window;
  - a `TrackingOverlay` drawing the outlines and links over the live view.
- Readings never change; the tracker reads temperatures and writes nothing back.

**Tech Stack:** C++20 core (doctest), Qt 6.10 Quick (QTest), QSettings for the Custom preset.

**Spec:** `docs/superpowers/specs/2026-12-12-tracking-clarity-design.md` §3 (Part B), approved by the owner on
2026-12-12.

## Global Constraints

- **Presets (starting values; the size limits are in pixels at 256 × 192, scaled by the frame's pixel count):**

  | Preset | Warmth | Area (px) | Temperature (°C) | Movement |
  |---|---|---|---|---|
  | Human | ≥ 2.0 °C | 40–6000 | 26–38 | off |
  | Animal | ≥ 1.5 °C | 12–8000 | 20–40 | off |
  | Electronics | ≥ 3.0 °C | 2–2000 | ≥ ambient + 3 | off |
  | Drone | ≥ 1.0 °C | 2–400 | any | on |
  | Vehicle | ≥ 3.0 °C | 200–20000 | 30–120 (hot parts) | off |
  | Custom | the slider | remembered | remembered | remembered |

  - "Ambient" is the frame's median temperature.
  - The sensitivity slider (0.3–10 °C) overrides the preset's warmth.
  - Custom remembers its values between runs (QSettings `tracking/custom/*`).
- **Detection:**
  - the surroundings are a box mean over radius max(8, ⌊min(W, H)/8⌋) of temperatures clipped at
    median + 2 × warmth;
  - an object is a 4-connected warm region. Specks of 1–2 px count only under Electronics and Drone, whose minimum
    area is 2.
- **Movement:**
  - a pixel moves if |T − slow background (α 0.05)| ≥ max(warmth, 1.0 °C);
  - an object moves if ≥ 10 % of its pixels move;
  - while more than 30 % of the frame moves (the camera is moving), Movement pauses (`movementPaused`) and warmth
    tracking carries on.
  - Movement *starts* tracks; it is not needed to keep them.
- **Tracking:**
  - **Matching:** constant-velocity prediction; an object matches the nearest track within max(12 px, the box
    diagonal), each used once, preferring overlap.
  - **Lifetime:** a track ends after 25 missed frames (≈ 1 s); a pinned one never does (marked lost while unseen,
    and picked up again by an object near its last place).
  - **Dismissed:** a dismissed track stays hidden until its object leaves, and is never shown again.
  - **Capacity:** at most 10 shown, pinned first. Then by start time; new tracks take free slots, and the most
    clearly warm waiting object is first in line.
  - **Stickiness:** a track never switches objects.
- **Tiles:**
  - **Layout:** 1–4 shown → one column; 5–10 → two columns. The panel is two columns from the fifth track and goes
    back after ≤ 4 for 3 s. Width: one column = clamp(20 % of the window, 160, 280) px, two columns = up to ⅓ of the
    window; the panel's width is fixed while Tracking is on.
  - **Colour:** each tile's colour is `MeasurementModel::distinctColour(slot)`, slot 0..9 by appearance (①…⑩).
  - **Framing:** the target fills about half the tile at the frame's aspect, never below 16 × 12 image px. The zoom
    and outline glide with the spring of Viewfinder spec §5.6 (ω = 75).
  - **Timing:** tiles slide in and others make room; a tile whose track ended fades out over 1 s. Motion ≤ 300 ms
    otherwise.
  - **Clicks:** left-click pins / unpins; right-click dismisses.
  - **Split view:** the zoom window sits at the top of the same right-hand panel, tiles under it. The split border
    and minimums (live ≥ 385 px, panel ≥ 200 px) apply.
- **Controls:**
  - a "TRACK" toggle and a "MOVE" toggle in the rail (under the tool grid);
  - hotkey **G** toggles tracking;
  - the panel header holds the preset picker and the sensitivity slider. Settings → "TRACKING" holds the same, plus
    Custom's limits.
- **Readings:** the tracker never changes a reading; recording and snapshots of tiles come with plan 3.
- Earlier constraints apply (A1 look, Windows MSVC / Linux -O2 -Werror builds, MIT headers, no sudo).

## Review Focus

1. **Two targets crossing:** they keep their tiles (no swap) through the crossing. Test in Task 2.
2. **A target partly leaving the frame, or splitting into two blobs** (a person behind a post): the track survives
   on the larger part; the other part may start a new track. No crash and no jump to a far object. Test in Task 2.
3. **The whole frame warm** (sun-heated wall, warmth below the threshold everywhere) or nothing warm: no tracks, no
   flicker. A hot frame with everything above `maxTemp`: no tracks. Test in Task 1.
4. **Panic resize:** the window shrunk to 600 px with 10 tracks and split view on. The panel never covers the image
   rect; tiles keep a usable minimum size (≥ 80 px), or the panel scrolls. Test in Task 5.
5. **Camera disconnected while tracking:** tracks end and the panel empties; reconnecting starts fresh. Test in
   Task 3.

---

### Task 1: `WarmDetector` and the presets (core)

**Files:** create `core/include/ircam/warm_tracking.h`, `core/src/warm_detector.cpp`; test
`tests/core/test_warm_detector.cpp`.

**Interfaces:**
- `struct WarmPreset { const char* name; double warmth; int minArea, maxArea; double minTemp, maxTemp; bool aboveAmbient; bool movement; };`
- `const std::array<WarmPreset, 6>& warmPresets();` (index 5 = Custom).
- `struct WarmObject { double cx, cy; int x, y, w, h, area; double peak, warmth; bool moving; };`
- `class WarmDetector { public: std::vector<WarmObject> detect(std::span<const float> celsius, std::uint32_t w, std::uint32_t h, const WarmPreset& p, double warmthOverride /* <=0: the preset's */, bool movement); bool movementPaused() const; void reset(); };`

- [ ] **Step 1: Write the failing tests** (synthetic °C fields, 256 × 192, background 20 °C ± noise σ 0.05):
  - `detector: warm blobs are found`: discs of 34 °C (r 6) at three places → 3 objects whose centroids are within
    1 px and whose peaks are 34 (Human preset).
  - `detector: below the warmth nothing`: a disc 1 °C warmer → 0 objects under Human (2 °C), 1 under sensitivity 0.5.
  - `detector: presets filter`:
    - a 2-px 60 °C speck: Electronics finds it, Human does not;
    - a 30000-px warm area: Vehicle's max area drops it, Animal's drops it too;
    - a 50 °C disc: Human (≤ 38) drops it, Electronics keeps it.
  - `detector: a uniformly warm or cold frame gives nothing` (Review Focus 3): 30 °C everywhere; a gentle ramp
    20→24 °C across the frame.
  - `detector: movement`:
    - a static disc with Movement → `moving == false`;
    - the disc moving 4 px per frame for 10 frames → `moving == true` at the end;
    - the whole frame shifting 5 px per frame → `movementPaused()`.
- [ ] **Step 2: Run; fail.** **Step 3: Implement** (integral image for the box mean, a two-pass labelling with union
  find; buffers reused). **Step 4: Run; pass.**
- [ ] **Step 5: Commit** `feat(core): WarmDetector — warm objects against their surroundings, with presets and movement`.

### Task 2: `WarmTracker` (core)

**Files:** add to `core/include/ircam/warm_tracking.h`, create `core/src/warm_tracker.cpp`; test
`tests/core/test_warm_tracker.cpp`.

**Interfaces:**
- `struct WarmTrack { int id; int slot; double cx, cy; int x, y, w, h; double peak; bool pinned, lost, dismissed; int age, misses; };`
- `class WarmTracker { public: static constexpr int kMaxShown = 10, kGraceFrames = 25; const std::vector<WarmTrack>& update(const std::vector<WarmObject>& objects, bool movementRequired, bool movementPaused); void pin(int id, bool on); void dismiss(int id); void reset(); std::vector<WarmTrack> shown() const; };`
- Slots: the lowest free slot 0..9 at the time a track is shown; kept for the track's life.

- [ ] **Step 1: Write the failing tests:**
  - `tracker: one object, one stable track` (100 frames, small jitter): one id, slot 0.
  - `tracker: crossing keeps identities` (Review Focus 1): two objects moving towards each other and past; the ids
    end on the right objects.
  - `tracker: grace and end`: an object vanishes; its track stays for 25 frames, then ends.
  - `tracker: pin survives, then picks up`: a pinned track's object vanishes for 100 frames and reappears within
    10 px; same id, `lost` while gone.
  - `tracker: dismiss hides until it leaves`: dismissed; hidden while its object stays; the object leaves and comes
    back (20 frames gone) → a new id, shown.
  - `tracker: at most 10 shown, pinned first`: 12 objects → 10 shown; pin one of the hidden ones' later tracks →
    shown.
  - `tracker: movement starts tracks only`: with `movementRequired`, a static object starts no track, a moving one
    does; when it stops it keeps its track. With `movementPaused`, tracks continue and none start from movement.
  - `tracker: a split blob keeps the larger part` (Review Focus 2).
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run; pass.**
- [ ] **Step 5: Commit** `feat(core): WarmTracker — identities over time, grace, pins, dismissals, ten at most`.

### Task 3: `TrackingModel` (app)

**Files:** create `app/src/tracking_model.h/.cpp` (add to `app/CMakeLists.txt`); modify `core/include/ircam/live_pipeline.h/.cpp`
(`std::span<const float> temperatureField()`: the last frame in °C, computed lazily once per frame);
`app/quick/viewfinder_app.*` (owns it; initial property `tracking`); `app/quick/foreign_types.h`. Test:
`tests/app/test_tracking.cpp` (new executable `ircam_tracking_tests`, test `app.tracking`, offscreen).

**Interfaces:**
- `class TrackingModel : QObject`:
  - Q_PROPERTYs: `bool enabled`, `bool movement`, `int preset`, `double sensitivity` (≤ 0: the preset's),
    `bool movementPaused`, `QVariantList tracks` (each {id, slot, colour, box QRectF, centre QPointF, peak, label
    "Max: …", pinned, lost});
  - `Q_INVOKABLE void pin(int id)` (toggles) and `Q_INVOKABLE void dismiss(int id)`;
  - `QStringList presetNames`.
- It runs on `LiveSession::frameProcessed` while enabled. It resets on `pipelineChanged`, and on disable.
- Custom's values go to QSettings `tracking/custom/{warmth,minArea,maxArea,minTemp,maxTemp,movement}`.

- [ ] **Step 1: Write the failing tests** (a synthetic session; see `tests/app/test_measurements.cpp`'s `Rig`):
  - `trackingFindsTheSyntheticHand`: enabled, Human; the synthetic P2's 34 °C disc gives one track whose box
    contains the disc centre within 2 s.
  - `trackingResetsOnANewCamera` (Review Focus 5): close and reopen → tracks empty at once, then found again.
  - `pinAndDismissFromTheModel`.
  - `customPresetIsRemembered`: set Custom values, create a new model, and they are back (QSettings in a temporary
    scope, `QStandardPaths::setTestModeEnabled(true)`).
  - `readingsAreUntouched`: frame temperatures with tracking on and off are identical.
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run; pass.**
- [ ] **Step 5: Commit** `feat(app): TrackingModel — warm targets for the viewfinder`.

### Task 4: Controls: TRACK / MOVE, G, preset and sensitivity

**Files:**
- modify `app/quick/qml/Rail.qml` (TRACK and MOVE toggles under the tool grid, objectNames `rail.track`,
  `rail.move`), `app/quick/hotkey_filter.*` (G), `app/quick/qml/SettingsScreen.qml` (a "TRACKING" section:
  `settings.trackingPreset`, `settings.trackingSensitivity`, Custom's limits);
- `app/quick/qml/TrackingPanel.qml` header (preset combo, slider).

Test: `tests/app/test_viewfinder.cpp`.

- [ ] **Step 1: Write the failing tests:**
  - `gTogglesTracking`;
  - `railTrackAndMoveToggles`;
  - `settingsTrackingControls` (preset change updates the model; the slider sets the sensitivity; Custom fields
    shown only for Custom).
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run; pass.**
- [ ] **Step 5: Commit** `feat(quick): tracking controls — TRACK, MOVE, G, presets, sensitivity`.

### Task 5: The tracking panel, tiles and links

**Files:**
- create `app/quick/qml/TrackingPanel.qml` (tiles in one or two columns, the header), `TrackingTile.qml` (a
  `ThermalImageItem` with `sourceRect` from the gliding framing, border in the slot colour, a peak strip, pin badge,
  "lost" badge, click handling), `TrackingOverlay.qml` (outlines over the live image and links to the tiles,
  `Canvas` or `Shape`);
- modify `app/quick/qml/Viewfinder.qml` (the right-hand panel hosts the zoom window and the tiles; the live area
  narrows; the panel width rule and hysteresis), `CMakeLists.txt`.

Test: `tests/app/test_viewfinder.cpp`.

- [ ] **Step 1: Write the failing tests:**
  - `tilesFollowTheSyntheticHand`: tracking on → a tile `tracking.tile.1` appears. Its `sourceRect` contains the
    disc and is centred on it within 3 px after 500 ms. Its outline `tracking.outline.1` is over the disc in the live
    view.
  - `panelGoesToTwoColumnsAndBack`: drive the model with a test hook (`TrackingModel::setTestTracks`) to 5 tracks →
    two columns; 4 → still two for 3 s, then one.
  - `panelNeverCoversTheImage` (Review Focus 4): 10 tracks, split view on, window 600 × 450 → the panel's left edge
    ≥ the live image rect's right edge, and every tile is ≥ 80 px wide or the panel scrolls.
  - `tileClicksPinAndDismiss`.
  - `linksJoinOutlinesToTiles`: each link's ends lie on its outline and its tile.
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run on Wayland and under Xvfb; pass.**
- [ ] **Step 5: Commit** `feat(quick): the tracking panel — zoomed tiles, outlines and links`.

### Task 6: Docs and owner check

- `PROGRESS.md`; `docs/DECISIONS.md` (ADR-021: tracking design choices, no AI, presets as rules); the
  `HARDWARE_TEST_REQUEST.md` "Tracking" section:
  - the desk with warm components (Electronics);
  - a person walking (Human, then Movement);
  - outdoors if possible (Animal).
- Commit; final review; PR; merge when green.

<!-- SPDX-License-Identifier: MIT -->
# Whole-object tracking, Hottest lock, display defaults — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** These are the owner's fixes after the first camera check:
- one box per warm object;
- a Hottest mode that locks onto one target until it leaves;
- one mode choice instead of TRACK/MOVE;
- Clear view off by default;
- Balanced contrast removed.

**Architecture:**
- The detector changes from neighbourhood contrast to room-referenced hysteresis regions, with splitting and
  merging.
- The tracker gains confirmation, absorbing, IoU matching and box smoothing, plus a single-target lock built on its
  own tracks.
- `TrackingModel.mode` replaces `movement`, and the QML follows.
- Balanced contrast is deleted end to end.

**Tech Stack:** C++20 core (doctest), Qt 6 Quick app (QTest), CMake presets.

**Spec:** `docs/superpowers/specs/2026-12-12-tracking-lock-design.md`

## Global Constraints

- Readings never change: tracking reads `temperatureFieldCelsius()` only, and the display options change pixels
  only.
- No AI and no new dependencies.
- New files carry `SPDX-License-Identifier: MIT` and "Copyright (c) 2026 qewave and contributors".
- **Builds:**
  - `linux-gcc-release` builds with -Werror;
  - core tests pass under `linux-clang-fuzz` (ASan/UBSan);
  - MSVC builds in CI.
- **Viewfinder tests** run under Xvfb:
  `xvfb-run -a -s "-screen 0 1600x1000x24" env QT_QPA_PLATFORM=xcb IRCAM_REQUIRE_GL=1 LIBGL_ALWAYS_SOFTWARE=1`.
- Commits end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

1. **A person close to the camera**, with skin about 31 °C, clothes about 26 °C and the room at 22 °C, gives exactly
   one object.
2. **A person in front of a warm wall:** the wall region is too big, the split keeps the person, and the wall
   gives nothing.
3. **A hotter object appearing while locked:** the lock stays on its target.
4. **The locked target leaving the frame:** the lock releases at once, not after the 25-frame grace, then re-locks
   on the hottest about 0.5 s later.
5. **A blob flickering for 1–2 frames:** it never gets a tile in any mode.

---

### Task 1: Display defaults — Clear view off, Balanced removed

**Files:**
- Modify: `app/quick/viewfinder_app.cpp` (drop `setClearView(true)`)
- Modify: `app/src/live_session.{h,cpp}` (drop `contrast` and `balancedAvailable`)
- Modify: `core/include/ircam/live_pipeline.h` and `core/src/live_pipeline.cpp` (drop `LiveViewSettings::contrast`
  and the equalisation path)
- Delete: `core/{include/ircam,src}/plateau_equalization.*` and `tests/core/test_plateau_equalization.cpp`
- Modify: `app/quick/temperature_tape_item.*` (drop the Balanced relabelling)
- Modify: `app/quick/qml/SettingsScreen.qml` (drop the Contrast combo)
- Modify: `tools/ircam-clearview-bench/main.cpp` and the CMake lists
- Test: `tests/app/test_viewfinder.cpp`

- [ ] Rename `clearViewIsOnByDefaultAndSwitchable` to `clearViewIsOffByDefaultAndSwitchable`. It checks that
  `!app.session().clearView()` holds at start, and that the switch turns Clear view on. Run it and see it fail.
- [ ] Remove the `setClearView(true)` call. The test now passes.
- [ ] Remove the Balanced code and its tests in `test_live_pipeline` and `test_viewfinder`. Add a check that the
  Settings item `settings.contrast` does not exist.
- [ ] Build the release preset. Run core and app tests (viewfinder under Xvfb). Commit
  `feat(viewfinder): original look by default — Clear view off, Balanced contrast removed`.

### Task 2: Detector — whole objects

**Files:** `core/include/ircam/warm_tracking.h`, `core/src/warm_detector.cpp`, `tests/core/test_warm_detector.cpp`.

**Interfaces:**
- Produces `warmPresets()` with 7 entries: Any, Human, Animal, Electronics, Drone, Vehicle, Custom.
  `kCustomPreset = 6`.
- Any is `{"Any", 1.5, 2, 19661, -1000, 1000, false, false}`; 19661 is 40 % of 256×192.
- `detect(...)` keeps its signature.

- [ ] Write the failing tests:
  - **`detector: a person close to the camera is one object`.** The room is 22 °C. Draw:
    - a 26 °C torso rectangle (60×90);
    - 31 °C arms (two 12×70 bars) and legs (two 14×60) that touch it;
    - a 31 °C head disc, r 14.

    Under Any and under Human, there is exactly one object, its box covers all the parts, and its peak is 31.
  - **`detector: a person in front of a warm wall`.** The left half of the frame is a 25 °C wall, the room is
    20 °C, and a 32 °C disc of r 15 sits on the wall. Under Human there is one object, near the disc.
  - **`detector: touching warm parts merge, separate ones stay apart`.** Two 34 °C discs 1 px apart make one
    object; discs 40 px apart make two.
- [ ] Update the existing tests:
  - preset lookups are by name, so they stay valid;
  - "a 30000-px area is too big for Animal" still holds;
  - the ramp test still gives nothing.
- [ ] Implement the design's detector: the masked box mean room map, seeds and outline at 1 and ½ warmth,
  8-connectivity, the split-if-too-big loop (up to 4 levels), and the box-overlap merge.
- [ ] Run `ctest -R core.unit` under linux-gcc-debug and linux-clang-fuzz. Commit
  `feat(tracking): whole objects — room-referenced regions, split and merge, Any preset`.

### Task 3: Tracker — confirmation, absorbing, IoU, steady boxes

**Files:** `core/src/warm_tracker.cpp`, `core/include/ircam/warm_tracking.h`, `tests/core/test_warm_tracker.cpp`.

**Interfaces:**
- Produces `WarmTrack::confirmed` (bool) and `WarmTracker::kConfirmFrames = 3`.
- Only confirmed tracks get slots.

- [ ] Write the failing tests:
  - `tracker: a flicker never gets a tile`: an object seen in 2 frames, then gone. No slot is ever assigned.
  - `tracker: a piece inside a tracked box starts no track`: a big tracked object, then the same object plus a
    small object inside its box. There is still one track.
  - `tracker: a blob that grows keeps its track`: the box grows from 20×20 to 60×60 around the same corner, so the
    centroid jumps past the gate while IoU is at least 0.2. The id is the same.
  - `tracker: boxes move smoothly`: a 10-px jump of the object moves the shown box by 5 px in that frame.
- [ ] Adapt the existing tests to confirmation: advance 3 frames before checking slots.
- [ ] Implement. Run core tests (debug and fuzz). Commit
  `feat(tracking): steadier tracks — confirmation, pieces absorbed, overlap matching, smooth boxes`.

### Task 4: Hottest lock

**Files:** the same core files as Task 3.

**Interfaces:**
- Produces:
  - `void setSingle(bool)`
  - `bool single() const`
  - `bool lockAt(double x, double y)`
  - `int lockedId() const`
  - `std::vector<WarmTrack> candidates() const`
  - `static constexpr int kRelockFrames = 12`
- `dismiss(id)` while single moves the lock at once.

- [ ] Write the failing tests:
  - `lock: picks the hottest and stays when a hotter one appears`;
  - `lock: leaving the frame releases, then the hottest after the wait`. After 12 frames, the remaining object is
    locked.
  - `lock: lockAt moves the lock; a point on nothing changes nothing`;
  - `lock: dismiss moves to the next hottest at once`;
  - `lock: only the locked track has a slot; candidates are the others`.
- [ ] Implement it as a choice over tracks: `assignSlots` in single mode gives slot 0 to `lockedId_`, and the lock
  rules run at the end of `update`.
- [ ] Run core tests (debug and fuzz). Commit `feat(tracking): Hottest lock — one target until it leaves`.

### Task 5: TrackingModel mode, lockAt, candidates

**Files:** `app/src/tracking_model.{h,cpp}`, `tests/app/test_tracking.cpp`.

**Interfaces:**
- `Q_PROPERTY(int mode …)`: 0 Hottest, 1 All, 2 Moving; the default is 0. It replaces `movement`.
- `Q_INVOKABLE bool lockAt(double x, double y)`.
- `Q_PROPERTY(QVariantList candidates …)`: each entry is `{id, box}`.
- `preset` defaults to 0 (Any), and `setPreset` leaves the mode alone.

- [ ] Write the failing tests in `test_tracking.cpp`:
  - `hottestModeShowsOneTile`: the synthetic camera shows a hand plus a hotter test disc. There is one track, and
    `mode() == 0` holds.
  - `modesSwitch`: setting 2 means movement is required.
  - `lockAtFromTheModel`.
- [ ] Implement. Mode 2 maps to `movementRequired`, and mode 0 to `tracker_.setSingle(true)`. Run
  `ircam_tracking_tests`. Commit.

### Task 6: QML — one mode choice, lock chips

**Files:**
- `app/quick/qml/Rail.qml` (remove `rail.move`)
- `TrackingPanel.qml` (mode buttons `trackingPanel.mode.hottest|all|moving`, the "LOCKED" badge)
- `TrackingOverlay.qml` (candidate outlines `tracking.candidate.<id>` with chip `tracking.candidate.<id>.lock`)
- `SettingsScreen.qml` (`settings.trackingMode` combo replaces the Movement switch)
- `tests/app/test_viewfinder.cpp`

- [ ] Write the failing viewfinder tests:
  - `railHasOnlyTrack`: `rail.move` is absent, and `rail.track` toggles.
  - `panelModeButtons`: clicking ALL sets mode 1; MOVING sets 2.
  - `candidateChipLocks`: with test candidates, a click on a chip calls `lockAt` and the lock moves. Use a
    `setTestCandidates` hook next to `setTestTracks`.
  - Update `railTrackAndMoveToggles`, `gTogglesTracking` and `settingsTrackingControls`; preset indices shift by
    one.
- [ ] Implement. Run the full ctest under Xvfb. Commit.

### Task 7: Proof on recordings, docs

**Files:**
- Create: `tools/ircam-tracking-bench/main.cpp`
- Modify: `tools/CMakeLists.txt`
- Docs: ADR-022 in `docs/DECISIONS.md`, `PROGRESS.md`, `HARDWARE_TEST_REQUEST.md`

- [ ] Write the bench tool. It decodes a RAW AVI with the same reader as `ircam-clearview-bench`, runs the
  detector and tracker for each mode and preset, and prints:
  - average and maximum objects per frame;
  - track starts per 100 frames;
  - lock switches.
- [ ] Run it on `hc1/RAWRecording_*.avi`, and on `hc1/person/*.avi` if the owner recorded one. Tune the constants
  only with a test kept green, and ledger each change as a Ruling.
- [ ] Update the docs. Release build, full ctest, then commit.

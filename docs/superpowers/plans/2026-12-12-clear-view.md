<!-- SPDX-License-Identifier: MIT -->
# Clear View Implementation Plan (Part C of the tracking/clarity design)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** a clean, crisp live image in low-contrast scenes ("Clear view", on by default), with a hold-to-compare key
and a Balanced contrast option, without changing a single reading.

**Architecture:**
- **Core:** a stateful filter, `ircam::ClearView`, cleans the 14-bit AGC field in place:
  - noise estimate;
  - motion-adaptive temporal average;
  - edge-preserving spatial filter;
  - cored detail lift.
- **Pipeline:** `LivePipeline::process` runs it after the AGC and before the original sharpening, when
  `LiveViewSettings::clearView` is set. Off in the core by default, so legacy output stays bit-exact.
- **App:** `LiveSession` turns it on by default and folds the display `TemporalDenoise` into it.
- **Balanced:** a plateau-equalised AGC (automatic range only). It relabels the tape's ticks with the temperatures
  that really fall at them.

**Tech Stack:** C++20 (core, no Qt), doctest; Qt 6.10 Quick for the app parts; QTest.

**Spec:** `docs/superpowers/specs/2026-12-12-tracking-clarity-design.md` §4 (Part C), approved by the owner on
2026-12-12.

## Global Constraints

- **Display-only:** `LiveFrame::thermal`, max/min/centre/average and every reading stay identical with Clear view on
  or off.
- **Linear means linear:**
  - in Linear contrast, Clear view never changes the temperature-to-colour mapping;
  - noise goes and fine detail is lifted, but a uniform area's mean level is unchanged (±1 % of the 14-bit range);
  - no base compression.
- **Verify thresholds (spec §4.4):**
  - flat-area noise reduced at least 3×;
  - a temperature step keeps at least 90 % of its edge contrast;
  - a moving disc leaves no trail beyond one frame;
  - Clear view off: identical to today.
- **Order:** AGC → Clear view → sharpening (Y) → palette. With Y on, sharpening works on the cleaned field.
- **Balanced:**
  - automatic range mode only; manual modes show Linear, greyed out;
  - the tape's MAX/MIN tags are hidden while Balanced is on;
  - the tape's ticks stay evenly spaced and are labelled with the temperature that maps to each.
- **Compare:** holding **B** (unused by the original's hotkeys) shows the original processing while held. Releasing
  it returns to Clear view, whose average restarts.
- Earlier constraints apply (Windows MSVC and Linux -O2 -Werror builds, MIT headers, no sudo).

## Review Focus

1. **Camera switch or frame-size change with Clear view on:** the temporal history resets; no ghost of the old scene
   and no out-of-bounds read. Test in Task 1.
2. **Sharpening on with Clear view on:** the noise is not re-amplified; flat-area noise stays at least 2.5× lower
   than with Clear view off (Y on in both). Test in Task 2.
3. **Extreme scenes:** a uniform field (σ = 0), or full-range noise. No NaN, no division by zero, output in
   0..16383. Test in Task 1.
4. **Stopped stream:** pressing B while stopped shows the original on the next processed frame and changes no
   readings. Test in Task 3.
5. **Balanced with very few distinct levels** (a nearly uniform scene): no division by zero; ticks still labelled
   with increasing temperatures. Test in Task 4.

---

### Task 1: `ircam::ClearView` (core)

**Files:**
- Create: `core/include/ircam/clear_view.h`, `core/src/clear_view.cpp` (add to `core/CMakeLists.txt`)
- Test: `tests/core/test_clear_view.cpp` (add to `tests/core/CMakeLists.txt`)

**Interfaces:**
- Produces:
  - `class ClearView { public: void apply(std::span<std::uint16_t> field, std::uint32_t width, std::uint32_t height); void reset(); double noiseSigma() const; };`
  - `field` is 0..16383, processed in place.
  - A size change, or the first call, resets the history.
- **Noise:** Immerkær's estimate (the 3×3 kernel [1 −2 1; −2 4 −2; 1 −2 1], σ = √(π/2) / (6(W−2)(H−2)) · Σ|I∗N|),
  smoothed over frames (α 0.1), floor 1.0.
- **Temporal:**
  - a per-pixel float accumulator;
  - weight on the new frame `a = clamp(|d| / (3σ), 0.1, 1.0)`, where d is new minus the accumulator. Still areas
    average about 10 frames; changes over 3σ replace at once (no trail).
- **Spatial:** a 5×5 bilateral filter (spatial σ 1.2 px, range σ 2σ) on the accumulator.
- **Detail:**
  - base = 5×5 box mean of the filtered field;
  - detail = filtered − base;
  - out = base + detail × (1 + 0.6 × w), where w = smoothstep(1.5σ, 3σ, |detail|) (coring);
  - rounded and clamped to 0..16383.
- **Allocation:** buffers are members, reused between frames (no allocation per frame after the first).

- [ ] **Step 1: Write the failing tests** (doctest; Gaussian noise from `std::mt19937` seeded 20261212):
  - `clear view: flat noisy field` (128×96, level 8000, σ 200, 12 frames):
    - the interior standard deviation after the 12th frame is ≤ 200/3;
    - the mean is within 8000 ± 164 (1 %).
  - `clear view: a temperature step keeps its edge` (left half 6000, right 10000, σ 100, 12 frames):
    - mean(col 66..69) − mean(col 58..61) ≥ 0.9 × 4000;
    - the 10–90 % rise along the middle row spans ≤ 3 px.
  - `clear view: a moving disc leaves no trail` (background 6000, disc r 6 at 12000 moving 5 px per frame, σ 100,
    10 frames):
    - every pixel the disc covered two frames earlier and no longer covers is within 6000 ± 400.
  - `clear view: extremes are safe`:
    - a uniform field (σ 0) stays uniform and finite;
    - full-range uniform noise stays in 0..16383;
    - a 1×1 and a 3×3 field don't crash;
    - a size change resets the history (`noiseSigma()` and output from the new frame only).
- [ ] **Step 2: Run** `ctest --preset linux-gcc-debug -R core.unit`; fail (undefined). **Step 3: Implement.**
  **Step 4: Run; pass.**
- [ ] **Step 5: Commit** `feat(core): ClearView, a motion-adaptive, edge-preserving clean-up of the display field`.

### Task 2: Clear view in the pipeline and the app

**Files:**
- Modify:
  - `core/include/ircam/live_pipeline.h` (`LiveViewSettings::clearView = false`, `contrast = 0`) and
    `core/src/live_pipeline.cpp` (Impl owns a `ClearView`; apply it after the AGC into `agcTarget` when
    `s.clearView`; reset on a size change or `regenerateLookUpTable`);
  - `app/src/live_session.h/.cpp`: `Q_PROPERTY(bool clearView ...)`, default true, writes `settings_.clearView`.
    `noiseReduction` becomes an alias of `clearView` for the existing Settings switch and tests;
  - `app/quick/thermal_image_item.cpp`: drop the display `TemporalDenoise` (folded);
  - `app/quick/qml/SettingsScreen.qml`: the DISPLAY switch reads "Clear view" (objectName `settings.clearView`).
- Test: `tests/core/test_live_pipeline.cpp`, `tests/app/test_viewfinder.cpp`

- [ ] **Step 1: Write the failing tests:**
  - `pipeline: clear view changes the display field only`:
    - the same synthetic frames with `clearView` on and off;
    - `thermal`, max/min/centre/average and positions are identical;
    - `agc` differs;
    - with `clearView` off, `agc` equals the existing golden output.
  - `pipeline: sharpening after clear view does not bring the noise back` (Review Focus 2): a flat noisy synthetic
    field, Y on in both; the AGC field's std with Clear view on ≤ 1/2.5 of with it off.
  - `clearViewIsOnByDefaultAndSwitchable` (viewfinder): `session().clearView()` is true; the Settings switch
    `settings.clearView` toggles it.
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run all (Wayland and Xvfb); pass.**
- [ ] **Step 5: Commit** `feat(app): Clear view on by default, before sharpening`.

### Task 3: Hold B to compare

**Files:**
- Modify:
  - `app/src/live_session.h/.cpp`: `Q_PROPERTY(bool compareOriginal ...)`; while true, the pipeline runs with
    `clearView = false`; on release, `ClearView::reset` (through a pipeline method `resetClearView()`);
  - `app/quick/hotkey_filter.cpp`: a B press (not auto-repeat) sets it, release clears it; live screen only;
  - `app/quick/qml/Viewfinder.qml`: a small "ORIGINAL" badge while held.
- Test: `tests/app/test_viewfinder.cpp`

- [ ] **Step 1: Write the failing tests:**
  - `holdingBShowsTheOriginal`: press B (`QTest::keyPress`); `compareOriginal()` is true and the badge is visible;
    release it; false.
  - `compareWhileStoppedChangesNoReading` (Review Focus 4): stopped stream, readings before and after are
    identical.
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run; pass.**
- [ ] **Step 5: Commit** `feat(quick): hold B to compare with the original processing`.

### Task 4: Balanced contrast

**Files:**
- Create: `core/include/ircam/plateau_equalization.h`, `core/src/plateau_equalization.cpp`
- Modify:
  - `core/src/live_pipeline.cpp`: when `s.contrast == 1` and the range mode is automatic, the AGC is the plateau
    equalisation of the raw frame, and `LiveFrame::balancedLevels` is filled;
  - `core/include/ircam/live_pipeline.h`: `std::vector<double> balancedLevels`, the temperatures (selected unit) at
    palette fractions 0, 1/16 … 1, empty in Linear;
  - `app/src/live_session.*`: `Q_PROPERTY(int contrast ...)` (0 Linear, 1 Balanced) and
    `Q_PROPERTY(bool balancedAvailable ...)` (automatic range);
  - `app/quick/temperature_tape_item.cpp`: with levels present, tick labels come from them and the tags are hidden;
  - `SettingsScreen.qml`: a "Contrast" combo (objectName `settings.contrast`), disabled when unavailable.
- Test: `tests/core/test_plateau_equalization.cpp`, `tests/app/test_viewfinder.cpp`

**Interfaces:**
- `void plateauEqualize(const std::uint16_t* raw, std::uint32_t count, std::uint16_t rawMin, std::uint16_t rawMax, double plateauFraction, std::uint16_t* out14);`
  - histogram over [rawMin, rawMax], with bins clipped at `plateauFraction × count / bins`;
  - CDF scaled to 0..16383;
  - monotonic.
- `plateauFraction = 4.0`; 1024 bins.

- [ ] **Step 1: Write the failing tests:**
  - `plateau: monotonic and full range`: random raw; the output is non-decreasing in raw and spans 0..16383.
  - `plateau: a bimodal scene spreads both modes`: two clusters; each cluster's output range is ≥ 25 % of 14 bits.
  - `plateau: a nearly uniform scene` (Review Focus 5): two levels only; no NaN; output in range.
  - `pipeline: balanced keeps readings and fills levels`: readings identical to Linear; `balancedLevels` has 17
    increasing entries; manual range → empty and Linear AGC.
  - `balancedRelabelsTheTape` (viewfinder): contrast 1; the tape's tags are hidden; its tick labels are increasing.
- [ ] **Step 2: Run; fail.** **Step 3: Implement.** **Step 4: Run; pass.**
- [ ] **Step 5: Commit** `feat: Balanced contrast (plateau equalisation) with a relabelled tape`.

### Task 5: Docs and owner check

- Modify:
  - `PROGRESS.md`;
  - `docs/PARITY.md` (LV-11 note: sharpening after Clear view);
  - `docs/DECISIONS.md` (ADR-020: Clear view on by default; the core default off for bit-exactness; Balanced
    automatic-only).
- Write `HARDWARE_TEST_REQUEST.md` for the owner's visual check: the P2 on a room at a distance, Clear view on/off
  (hold B), Y on/off, Balanced. What to report: grain, detail, any smearing of moving people.
- [ ] **Commit** `docs: Clear view (PROGRESS, PARITY, ADR-020, owner check)`; final review; PR; merge when green.

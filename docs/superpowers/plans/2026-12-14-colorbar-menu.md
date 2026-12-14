<!-- SPDX-License-Identifier: MIT -->
# Colour bar menu, sharpening options and the tools panel — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. Steps use checkbox (`- [ ]`) syntax.

**Goal:** the original's colour bar menu, sharpening options, two value dialogs and tools-panel controls.
**Architecture:** `ViewOptions` (app) holds and applies the options; QML menus and dialogs call it.
**Tech Stack:** C++20, Qt 6 Quick, QTest. **Spec:** `docs/superpowers/specs/2026-12-14-colorbar-menu-design.md`

## Global Constraints

- The original's captions, choices, defaults, ranges and messages (spec). Readings never change unless an option
  that changes them in the original is chosen.
- New files: SPDX MIT + copyright line. Commits end with the Co-Authored-By line.

## Review Focus

1. Switching to a manual mode with no camera: nothing crashes; the mode applies once a camera opens.
2. A unit change in a manual mode: the manual range follows (ToolController already re-reads it).
3. The range dialog with max < min, or values out of range.
4. Reconnecting a camera keeps the wheel step and the deviation.
5. Undocking the tools panel and closing its window: the tools come back to the rail.

---

### Task 1: ViewOptions
**Files:** `app/src/view_options.{h,cpp}`, `tests/app/test_view_options.cpp` (ctest `app.viewoptions`).
**Interfaces:** `ViewOptions(LiveSession*, StatusLog*)`; properties `rangeMode` (RW 0..3), `colorBarTicks` (RW
5/10/15/20), `wheelStep` (RW 10/5/1/0.5/0.2/0.1), `centreTrack`, `fullPaletteAdjust`, `livePaletteRange`,
`dualPaletteRange`, `edgeFocusAssist`, `colorBarVisible`, `toolsVisible`, `toolsUndocked` (RW bools),
`sharpeningStrength` (RW 0..10), `sharpeningDeviation` (RW 0.2..2), `manualMax`, `manualMin` (read);
`Q_INVOKABLE setManualRange(double max, double min)`; constants `tickChoices`, `stepChoices`.
- [ ] Tests: `defaultsAsTheOriginal`, `rangeModesAsTheOriginal` (manual seeds from the frame, offsets reset, auto
  clears), `manualRangeFromTheDialog` (applied, offsets reset), `choicesAndRanges` (invalid ticks/steps ignored,
  strength/deviation clamped), `optionsReachThePipeline` (wheel step on the colour bar model, also after reopening;
  deviation via setSharpeningSigma; palette scaling, full palette, edge focus in the settings).
- [ ] Run: FAIL. Implement. Run: PASS. Commit.

### Task 2: Menus, dialogs, tools panel
**Files:** `ColorBarMenu.qml`, `ValueDialog.qml`, `ColorBarRangeDialog.qml` (new), `LiveContextMenu.qml`,
`Viewfinder.qml`, `Rail.qml`, `Main.qml`, `temperature_tape_item.*` (right click opens the menu), wiring, tests, parity
map, docs (ADR-029, PROGRESS, HARDWARE_TEST_REQUEST).
- [ ] Viewfinder tests: `colorBarMenuEntries` (every `colorBarMenu.*` item exists and acts), `rangeDialogSetsTheRange`,
  `sharpeningDialogs`, `toolsPanelHideAndUndock`.
- [ ] Parity for the 33 LiveViewStream items. Full suite. Commit.

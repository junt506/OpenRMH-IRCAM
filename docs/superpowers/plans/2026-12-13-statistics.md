<!-- SPDX-License-Identifier: MIT -->
# Live View Statistics window — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. Steps use checkbox (`- [ ]`) syntax.

**Goal:** the original's Live View Statistics window, opened by its tool.

**Architecture:** `StatisticsModel` (app) computes the rows per frame while shown; `LiveViewStatistics.qml` shows them;
`ToolController` opens it.

**Tech Stack:** C++20, Qt 6 Quick, QTest. **Spec:** `docs/superpowers/specs/2026-12-13-statistics-design.md`

## Global Constraints

- The original's labels, formats and messages (spec). Readings never change.
- New files: SPDX MIT + "Copyright (c) 2026 qewave and contributors". Commits end with the Co-Authored-By line.

## Review Focus

1. Opening without a camera: the constant rows are empty / zero, nothing crashes.
2. A unit change while shown: peaks reset, values in the new unit.
3. Closing and reopening: computing stops while closed and resumes.
4. A replay (RAW recording) as the source.
5. min == max (a flat frame): Drift Error divides by zero — shown as the original's .NET text ("∞" / "NaN") or a dash.

---

### Task 1: StatisticsModel

**Files:** `app/src/statistics_model.{h,cpp}` (new), `app/src/live_session.{h,cpp}` (framesArrived, calibration
reference), `tests/app/test_statistics.cpp` (new ctest `app.statistics`).

**Interfaces:** `StatisticsModel(LiveSession*, StatusLog*)`; properties `shown` (RW), `rows` (QVariantList of
{label, value} in the original's order), `alwaysInFront` (RW); `Q_INVOKABLE open()` (the tool), `resetMaxPeak()`,
`resetMinPeak()`; `LiveSession::framesArrived()`, `LiveSession::calibrationDetectorTemperature()`.

- [ ] Test `rowsAndFormats`: labels in order; width "256 Pixels", height "192 Pixels"; span = max − min "F3 °C";
  range usage "F2%"; cal values with their decimals.
- [ ] Test `peaksAndResets`: max peak ≥ frame max after frames; resetMaxPeak → 0 then the next frame's max; unit
  change resets both.
- [ ] Test `openTwiceWritesTheMessage` and `computesOnlyWhileShown`.
- [ ] Test `frameRateIsTheMeasuredRate` (D36): about 25 FPS (not 31.25) with the realtime synthetic camera.
- [ ] Run: FAIL. Implement. Run: PASS. Commit.

### Task 2: Window and tool

**Files:** `app/quick/qml/LiveViewStatistics.qml` (new), `Main.qml`, `tool_controller.*`, `viewfinder_app.*`,
`foreign_types.h`, CMake, `tests/app/test_viewfinder.cpp`, parity map, docs (ADR-028, D36, PROGRESS, HARDWARE request).

- [ ] Test `statisticsToolOpensTheWindow`: pressing the tool shows window `statistics.window` titled "Live View
  Statistics:"; `statistics.maxPeak` click resets; `statistics.alwaysInFront` toggles the flag; closing clears `shown`.
- [ ] Parity: ShowLiveViewStatisticsButton, MaxPeakLabel, MinPeakLabel, TopMostCheckBox. Full suite. Commit.

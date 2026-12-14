<!-- SPDX-License-Identifier: MIT -->
# Live view histogram — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. Steps use checkbox (`- [ ]`) syntax.

**Goal:** the original's live view histogram panel, tool, menu and drawing.
**Architecture:** `HistogramModel` (app) bins per frame with the core and paints; `HistogramView` + `HistogramMenu.qml`.
**Tech Stack:** C++20, Qt 6 Quick, QTest. **Spec:** `docs/superpowers/specs/2026-12-14-histogram-design.md`

## Global Constraints

- The original's sources, bins, defaults, captions, range rules and drawing (spec). Readings never change.
- New files: SPDX MIT + copyright line. Commits end with the Co-Authored-By line.

## Review Focus

1. A source element that does not exist (line 3, ROI 7) or is removed while shown.
2. Zoom Window as the source while the split view is off.
3. A flat frame (max == min).
4. Bins larger than the panel's height (512 bins in a small window).
5. A unit change in a manual mode.

---

### Task 1: HistogramModel
**Files:** `app/src/histogram_model.{h,cpp}`, `tests/app/test_histogram.cpp` (ctest `app.histogram`).
**Interfaces:** `HistogramModel(LiveSession*, MeasurementModel*)`; properties `enabled`, `source` (0–6, 10–19), `bins`
(512…4), `ranged`, `dual` (RW); `binChoices`, `sources` ({tag, name}); `counts()`; `paint(QPainter&, QSizeF) const`.
- [ ] Tests: `defaultsAndChoices`; `liveViewAutoCountsTheFrame` (sum of counts ≈ frame pixels in range, highest > 0);
  `manualModesUseTheirRange` (Manual: values outside the manual range not counted); `roiAndLineSources` (an ROI's
  count = its pixel count within range; a missing ROI empty); `paintsTheOriginalLook` (background, the black line at
  width − 12, bars drawn, the top row's colour from the palette's hot end).
- [ ] Run: FAIL. Implement. Run: PASS. Commit.

### Task 2: Panel, menu, tool
**Files:** `app/quick/histogram_view.{h,cpp}`, `HistogramMenu.qml`, `Viewfinder.qml`, `tool_controller.*`, wiring,
tests, parity map, docs (ADR-030, PROGRESS, HARDWARE_TEST_REQUEST).
- [ ] Viewfinder test `histogramToolPanelAndMenu`: the tool shows `histogramPanel` (border lime), hotkey 6 toggles,
  every `histogramMenu.*` item exists and acts.
- [ ] Parity: ShowLineHistButton, the bins (8), sources (17), palette items (4). Full suite. Commit.

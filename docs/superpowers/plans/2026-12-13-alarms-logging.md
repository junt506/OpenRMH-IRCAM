<!-- SPDX-License-Identifier: MIT -->
# Alarms, periodic triggers and data logging — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. Steps use checkbox (`- [ ]`) syntax.

**Goal:** the original's temperature alarms, periodic triggers and data logging, in the viewfinder's Settings, with
indicators on the live screen.

**Architecture:** `ReadingSources` resolves sources. `AlarmsModel`, `PeriodicTriggers` and `DataLogger` (app,
UI-neutral) use the core state machines and perform their actions through `DataLogger` and `CaptureController`. QML
adds three Settings sections, chips in the status pill, the P / M / N hotkeys and the P tool.

**Spec:** `docs/superpowers/specs/2026-12-13-alarms-logging-design.md`

## Global Constraints

- The original's lists, defaults, ranges and messages, exactly (spec).
- File names: `DataLogSession_HHmmssfffddMMyyyy.txt`.
- Readings never change.
- Commits end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

1. An alarm on an element that is removed while triggered.
2. Trigger actions while already in that state (start recording while recording).
3. A logging interval shorter than the frame period (0.04 s at 25 fps): rows repeat the last frame's values, as the
   original's thread did.
4. A logging folder that does not exist.
5. Units: thresholds are in the selected unit, as the original's (values are compared in the unit shown).

---

### Task 1: ReadingSources

**Files:** `app/src/reading_sources.{h,cpp}`, `tests/app/test_alarms_logging.cpp` (new ctest `app.alarmslogging`).

**Interfaces:**
- `static QStringList alarmSourceNames()` (45 entries)
- `static QStringList logSourceNames()` (61 entries)
- `double alarmValue(int source) const`
- `double logValue(int source) const` (NaN when absent)

- [ ] Tests: names as the original; the frame values; a spot, a line and an ROI (max/min/avg); NaN when absent.
- [ ] Implement; commit.

### Task 2: AlarmsModel and PeriodicTriggers

**Files:** `app/src/alarms_model.{h,cpp}`, `app/src/periodic_triggers.{h,cpp}`, the same test file.

- [ ] Tests:
  - status follows the value per type;
  - an action happens once per arming, and reset re-arms it;
  - the trigger-event interval;
  - sound beeps only while triggered (an injected beeper);
  - periodic events fire at their interval;
  - disable-after;
  - the timer cannot start while live view is stopped, and stops when no event is enabled (message);
  - settings are remembered.
- [ ] Implement; commit.

### Task 3: DataLogger

**Files:** `app/src/data_logger.{h,cpp}`, the same test file.

- [ ] Tests:
  - start writes the header and rows at the interval;
  - the duration ends it with "Data Logging Session Has Stopped.";
  - starting twice gives "Data Logging Is Already Running!";
  - stopping when idle gives "No Data Logging Session Is Running...";
  - a missing folder fails with a message;
  - the folder messages;
  - remembered settings.
- [ ] Implement; commit.

### Task 4: Actions, tools, hotkeys, Settings, indicators

**Files:**
- `viewfinder_app.*`, `tool_controller.*` (PeriodicTrigger ported), `hotkey_filter.*` (M, N, P);
- `SettingsScreen.qml`, `Viewfinder.qml` (chips);
- `parity-map.json`.

- [ ] Viewfinder tests:
  - `alarmTriggersAndActs` (synthetic hand → Above alarm → snapshot action);
  - `mAndNStartAndStopLogging`;
  - `pTogglesPeriodicTriggers`;
  - `settingsAlarmsTriggersLogging`.
- [ ] Implement; full ctest; commit.

### Task 5: Docs

ADR-025, PROGRESS, and the HARDWARE_TEST_REQUEST section. Release build; full ctest; commit.

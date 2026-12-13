<!-- SPDX-License-Identifier: MIT -->
# Camera configuration and the Emissivity table — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. Steps use checkbox (`- [ ]`) syntax.

**Goal:** the original's Thermal Camera Configuration (six values, READ / SET / RECOVER DEFAULT) in Settings and the
Emissivity table on the rail's Emissivity screen, applied to the live temperatures.

**Architecture:** `CameraConfigModel` (app) holds the six values and talks to `LiveSession::applyCameraConfig`, which
sets the pipeline camera's settings and regenerates the look-up table. QML: a Settings section and
`EmissivityScreen.qml`.

**Tech Stack:** C++20, Qt 6 Quick, QTest.

**Spec:** `docs/superpowers/specs/2026-12-13-camera-config-design.md`

## Global Constraints

- The original's labels, ranges, decimals, steps, defaults and messages, exactly (spec), including "Sellected".
- Temperature output may change only through the user's configuration (a test shows the emissivity's effect).
- New files: SPDX MIT + "Copyright (c) 2026 qewave and contributors".
- Commits end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

1. Changing the unit with ambient ≠ reflected: each box keeps its own value (D35).
2. SET while live view is stopped: the next frame (and a single trigger) uses the new table.
3. Double-clicking a material without a camera: the box and messages as the original, nothing crashes.
4. A replay (RAW recording): its metadata configuration shows in the boxes; SET applies to the replay.
5. Values typed out of range: clamped to the box's range.

---

### Task 1: LiveSession::applyCameraConfig

**Files:** `app/src/live_session.{h,cpp}`, `tests/app/test_camera_config.cpp` (new ctest `app.cameraconfig`).

**Interfaces:**
- Produces: `struct CameraConfig { float correction, ambientC, reflectedC, humidity, emissivity, distance; }`
  (in `live_session.h`); `CameraConfig LiveSession::cameraConfig() const` (defaults without a camera);
  `bool LiveSession::applyCameraConfig(const CameraConfig&)` (false without a camera); signal `cameraConfigChanged()`.

- [ ] Test `applyChangesTheTemperatures`: synthetic P2 running; the frame maximum with emissivity 0.98, then after
  `applyCameraConfig({..., emissivity 0.5})` and a few frames the maximum is higher (a lower emissivity reads a hotter
  surface); `cameraConfig().emissivity == 0.5f`.
- [ ] Test `applyWhileStoppedUsesTheLastFrame`: stopped; apply; a single trigger's frame uses the new table.
- [ ] Run: FAIL. Implement. Run: PASS. Commit.

### Task 2: CameraConfigModel

**Files:** `app/src/camera_config_model.{h,cpp}` (new), `tests/app/test_camera_config.cpp`.

**Interfaces:**
- `CameraConfigModel(LiveSession*, StatusLog*, QObject* parent = nullptr)`
- Properties: `enabled` (camera open), `correction`, `ambient`, `reflected` (in the unit), `humidity`, `emissivity`,
  `distance` (all RW doubles, clamped to the spec's ranges), `ambientMin/Max`, `unit`, `materials`
  (QVariantList {name, value}).
- `Q_INVOKABLE void set()`, `read()`, `recoverDefaults()`, `loadMaterial(int row)`.

- [ ] Test `defaultsRangesAndLabels`: 0.0 / 25.1 / 25.1 / 0.45 / 0.98 / 1.0; ambient range −20..85 °C, in °F
  −4..185; emissivity clamps to 0.005..1; humidity 0..1; distance 1..100.
- [ ] Test `setAppliesWithTheMessage`: "New Thermal Camera Configuration Has Been Set."; in °F, ambient 77 °F applies
  25 °C (0.55556 × (77 − 32)).
- [ ] Test `unitChangeKeepsEachValue` (D35): ambient 30 °C, reflected 20 °C set; switch to °F: ambient 86, reflected 68.
- [ ] Test `recoverAndRead`: recover sets the boxes to defaults without applying; read shows the camera's (defaults
  for the P2).
- [ ] Test `loadMaterialAsTheOriginal`: row 1's value in the box, applied, the four messages in order.
- [ ] Run: FAIL. Implement. Run: PASS. Commit.

### Task 3: Settings section and the Emissivity screen

**Files:** `SettingsScreen.qml`, `app/quick/qml/EmissivityScreen.qml` (new), `Main.qml`, `viewfinder_app.*`,
`foreign_types.h`, CMake, `tests/app/test_viewfinder.cpp`, `app/parity-map.json`, docs (ADR-027, D35, PROGRESS,
HARDWARE_TEST_REQUEST).

- [ ] Test `settingsCameraConfiguration`: `settings.cameraConfig.{correction,ambient,reflected,humidity,emissivity,
  distance,read,set,recover}` exist, are disabled without a camera, enabled with one; typing 0.95 in emissivity and
  SET applies it.
- [ ] Test `emissivityScreenLoadsAMaterial`: Rail → EMISSIVITY shows `emissivity.table` with 77 rows;
  `emissivity.search` "steel" filters; activating a row loads it; POP OUT opens "Emissivity Material Loop-Up Table".
- [ ] Parity: CameraConfigMenuButton, Read/Set/RecoverDefault, MainGUI Emissivity menu/undock, EmissivityTableGUI
  (shown, closing, double click). Run full suite. Commit.

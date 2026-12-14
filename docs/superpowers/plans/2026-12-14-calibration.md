<!-- SPDX-License-Identifier: MIT -->
# Calibration, temperature range and disconnect — plan

**Spec:** `docs/superpowers/specs/2026-12-14-calibration-design.md`. Executed natively (owner away; continue autonomously).

### Task 1: CalibrationController
- Test `tests/app/test_calibration.cpp` (`app.calibration`): P2 calibrate and range write the warning; a fake pool-1
  backend's calibrate is called, the lines and the busy flag follow 500 ms, the table is regenerated; NotSupported
  writes the warning; auto shutter toggles, period, ticks calibrate; drift set point and tick; internal temperatures
  text; range toggle on a high-range pool-5 fake (yellow, lime, lines, calibrate after); close resets everything.
- Implement `app/src/calibration_controller.{h,cpp}`; LiveSession `cameraIndex()`, `pool()`, `sensorDrift()`,
  `regenerateLookUpTable()`, `setRangeFlag(int)`; reading source 60.

### Task 2: UI
- Tests (viewfinder): Q and T, the tool borders; Settings DISCONNECT, choosing another source disconnects, the wheel
  does not change the source; the CALIBRATION section's controls.
- ToolController `setCalibration`; SettingsScreen; parity entries (13); ADR-034; PROGRESS.

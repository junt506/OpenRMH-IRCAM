<!-- SPDX-License-Identifier: MIT -->
# Calibration, temperature range and disconnect — design

Date: 2026-12-14. The owner asked for development to continue and for every feature of the original to be kept. This
ports the original's calibration controls, the temperature range button and the camera window's Disconnect.

## What the original does

- **CalibrateCameraButton (Q)** → `RMH_IRThermalCamera_CalibrateThermalCamera`, by the camera's pool:
  - pools 2 and 4 (the P2): warning "This Function Is Not Supported For The Camera In This Version Of IRCAM Thermal
    Viewer";
  - pool 1: the camera's NUC command (UVC zoom), border lime, "Thermal Camera Is Calibrating...", 500 ms, "Thermal
    Camera Calibrating Finished." (success), a new look-up table from the next frame, "Generated New Temperature
    Look-Up Tabel.";
  - pool 5 (P3): its shutter calibration, 500 + 850 ms, the same two lines ("P3 triggerShutterCalibration() failed: "
    on failure);
  - pool 3: as pool 1, plus a closed-shutter CMOS baseline for its non-uniformity map.
- **TempRangeButton (T)** → `RMH_IRThermalCamera_ChangeThermalCameraTemperatureRange`: for cameras that support the
  high range, pools 1/3/5 toggle it ("Changing Thermal Camera Temperature Range... Please Wait...", border yellow,
  500 ms (pool 1) or 5000 ms, border lime in high range, "Thermal Camera Temperature Range Was Changed", then
  calibrate); pools 2/4 the warning above.
- **Automatic shutter calibration** (settings): toggle (border lime, "Automatic Shutter Calibration Is Enabled"),
  period 5–600 s (step 0.5, default 10; the timer uses the whole seconds); each tick calibrates.
- **Temperature-drift-based calibration**: toggle ("Temperature Drift Base Calibration Is Enabled"), a 2 s timer;
  calibrates when |drift × unit scale| ≥ the set point (0.05–1000, step 0.5, default 1). Drift =
  CurrentCalDetectorTemperature − temp_fpa.
- **Read Internal Camera Temperatures**: "Camera Detector: x.xxx°C", "Camera Core: …", "Camera Shutter: …" (N/A
  before). Pools 2/4 have no such metadata (zeros).
- **Disconnect** and **changing the camera source** (`RMH_ThermalViewer_HandleSellectedDeviceOrModeChange`): high
  range off, automatic calibration off, the buttons disabled, the stream stopped, "Thermal Camera Has Been
  Disconnected And The Video Stream Has Stopped!" when one was connected.
- Combo boxes ignore the mouse wheel (`ComboBox_MouseWheelDisable`).

## Decided

- `CalibrationController` (app, UI-neutral) with the above; the waits are timers, not `Sleep` (the UI stays live).
- A control the backend does not support (`ControlResult::NotSupported`, e.g. any UVC-zoom camera on V4L2 today)
  writes the same "not supported" warning; the P2's real vendor commands are HC-4.
- Pool 3's non-uniformity map is not ported (no pool-3 camera to verify; the pipeline's map stays zero).
- Disconnect also turns drift calibration off (the original only disabled its button and left its timer running).
- The Thermal Sensor Drift reading (plots, logging, alarms source 60) now reports the drift.
- Settings: DISCONNECT beside CONNECT; a CALIBRATION section.

## Approaches

1. **One controller beside the session (chosen):** like CameraConfigModel; the tools and settings call it.
2. Inside LiveSession: grows a class that is already large, and mixes timers into the frame path.

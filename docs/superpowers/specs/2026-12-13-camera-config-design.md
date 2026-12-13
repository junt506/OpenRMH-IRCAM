<!-- SPDX-License-Identifier: MIT -->
# Camera configuration and the Emissivity table — design

Date: 2026-12-13. Part of step 2 of the viewfinder design (`2026-12-10-viewfinder-ui-design.md` §5.3: Settings gains the
original's camera configuration; the rail's "Emissivity" screen is the original's EmissivityTableGUI; approved
2026-12-10). The owner asked for development to continue while away.

## What the original does (facts from `src/`)

### Thermal Camera Configuration (ThermalCameraGUI, `RMH_Application_ThermalViewer.cpp`)

Six boxes (`CameraConfigNumericUpDowns`), enabled only while a camera is connected
(`RMH_ThermalViewer_EnableCameraConfigurationControls`), with the READ, SET and RECOVER DEFAULT buttons:

| # | Label | Decimals | Step | Range | Default |
|---|-------|----------|------|-------|---------|
| 0 | Temperature Correction [unit]: | 1 | 0.5 | −1000..1000 (not converted) | 0.0 |
| 1 | Ambient Temperature [unit]: | 1 | 0.5 | −20..85 °C, in the unit | 25.1 °C |
| 2 | Reflected Temperature [unit]: | 1 | 0.5 | −20..85 °C, in the unit | 25.1 °C |
| 3 | Surrounding Humidity [%]; | 2 | 0.01 | 0..1 | 0.45 |
| 4 | Object Surface Emissivity: | 2 | 0.01 | 0.005..1 | 0.98 |
| 5 | Surface Distance [Meters]: | — | — | 1..100 | 1.0 |

- **SET** (`SetCameraConfigButton_Click`, `RMH_ThermalViewer_SetCameraConfigParameters`): ambient and reflected are
  converted back to °C from the unit (°F: 0.55556 × (v − 32); K: v − 273.15); all six go into the camera settings,
  `SaveConfigParametersToCamera` (nothing for pools 2 and 4: the P2 is pool 4), the message "New Thermal Camera
  Configuration Has Been Set." (success), then the thermographic look-up table is regenerated.
- **READ** (`RMH_ThermalViewer_ReadAndDisplayCameraConfigParameters`): reads the configuration (pools 2, 4, 5: the
  defaults) into the boxes; a value out of a box's range falls back to the default with "<name> Setting Was Out Of
  Range - Using Default Value." (error).
- **RECOVER DEFAULT** (`RMH_ThermalViewer_RecoverDefaultCameraTempConfiguration`): the boxes take the defaults
  (ambient / reflected in the unit); nothing is applied until SET.
- **Connecting a P2** (`RMH_IRThermalCamera_ThermalCameraInitialConnectionEvents_Pool4`): "Reading The Thermal Camera
  Temperature Configuration...", the defaults, then the boxes.
- **Unit change:** the boxes' ranges and labels follow the unit; ambient and reflected are shown in the unit.
- **Defect D35 (found):** READ and the unit change swap ambient and reflected — the out-of-range messages name the
  other one and reset the other's value; the unit change writes the reflected value into the ambient box and the
  ambient into the reflected box. Invisible with the equal defaults (25.1 / 25.1); visible after setting them apart.
  The port shows each in its own box.

### Emissivity table (EmissivityTableGUI)

- Title "Emissivity Material Loop-Up Table"; two columns "Type Of Material:", "Emissivity Value:", 77 rows from
  `RMH_EmissivityTable_Resources.h` (core `ircam/emissivity.h`); the hint "Double Click On A Emissivity Value,
  Material Or Type, To Load The Selected Value To The Camera."
- A double click (`RMH_ThermalViewer_LoadEmissivisyTableValueToThermalCamera`): the emissivity box takes the row's
  value, SET runs (its message), then "Material Sellected: <name>", "Material Emissivity: <value, 2 decimals>" and
  "New Emissivity Value Has Been Set!" (success).
- Docked from the main menu (EmissivityMenuButton) or in its own window (EmissivityUndockButton).

## Decided

- **`CameraConfigModel` (app, UI-neutral):** the six box values (ambient / reflected held in °C, shown in the unit),
  enabled while a camera is open; `set()`, `read()`, `recoverDefaults()`, `loadMaterial(row)`; the original's texts.
  SET applies through a new `LiveSession::applyCameraConfig(...)`: the camera settings and a look-up table
  regeneration (immediately from the last camera frame when there is one, else with the next frame).
- On connecting a P2 the defaults are read, as the original.
- **Settings → CAMERA CONFIGURATION:** the six boxes (DecimalSpin), READ / SET / RECOVER DEFAULT.
- **Rail → EMISSIVITY:** the table (double click or Enter loads a row), a search field to filter by material (new: the
  table is long), and POP OUT.
- D35 fixed in the port, recorded in DEFECTS.md.

## Not in this step

- Calibration (auto shutter, sensor drift): needs the P2 vendor commands (HC-4).

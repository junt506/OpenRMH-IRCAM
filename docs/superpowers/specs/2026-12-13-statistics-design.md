<!-- SPDX-License-Identifier: MIT -->
# Live View Statistics window — design

Date: 2026-12-13. Part of step 2 of the viewfinder design (`2026-12-10-viewfinder-ui-design.md`: every original tool
keeps working). The owner asked for development to continue while away.

## What the original does (facts from `src/`)

- **Opening:** the tool ShowLiveViewStatisticsButton (`LiveViewTools.h`) opens a small window titled "Live View
  Statistics:"; opening it again writes "Live View Statistics Window Is Already Open!" (normal).
- **Rows** (`StatisticsWindow.h`, header "Live View Statistics And Information:"):
  - Thermal Camera Name: the camera's name;
  - Camera Resolution, Width: / Height: "<n> Pixels" (the frame without its metadata rows; × the Ultra Resolution
    factor when that mode is on — not ported yet, so the sensor size is shown);
  - Sensor Calibration Value 0–5: CalValue0 "F1", CalValue1 "F6", CalValue2 "F6", CalValue3 "F8", CalValue4 "F6",
    CalValue5 "F6";
  - Live View Frame Rate: "<F2> FPS", refreshed every FrameRate frames;
  - Number Of Captured Frames: the frames captured since connecting;
  - Live View Temperature, Span: (max − min), Average:, Max Peak:, Min Peak: — "F3" + " " + unit
    (`TemperaturePrecision`);
  - Range Usage: Tmax_Tmp_Raw / 16383 × 100, "F2%" (over 100% on the P2: D37, kept);
  - Drift: (CurrentCalDetectorTemperature − temp_fpa) × unit scale, "F5" + unit; Drift Error: drift / (min − max) ×
    100, "F5%". CurrentCalDetectorTemperature is the detector temperature at the last calibration.
- **Peaks:** max starts at 0, min at 2000; clicking a peak value resets it (MaxPeakLabel_Click: 0, MinPeakLabel_Click:
  2000); a unit change resets both. Computed only while the window is shown (`RMH_ThermalViewer_CalLiveViewStatisticsData`).
- **"Always In Front"** check box: the window's TopMost.
- **Defect D36 (found):** the frame rate sums FrameRate (25 for the P2) per-frame readings and divides by 20, so it
  shows 1.25× the real rate (31.25 FPS at 25).

## Decided

- **`StatisticsModel` (app, UI-neutral):** `shown` (set by the tool, cleared when the window closes), the rows as
  formatted texts (the original's formats), the peaks and their resets, the unit change reset. The frame rate shows the
  session's measured rate, refreshed every FrameRate frames (D36 fixed). The frames count is the frames arrived since
  opening. The drift reference is the detector temperature at the last look-up table regeneration (the port's
  calibrate sequence).
- **`LiveViewStatistics.qml`:** a small top-level window with the original's rows and "Always In Front"
  (Qt.WindowStaysOnTopHint).
- The tool is ported (ToolController::Statistics).

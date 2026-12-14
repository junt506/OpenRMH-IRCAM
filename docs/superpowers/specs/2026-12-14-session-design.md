<!-- SPDX-License-Identifier: MIT -->
# Last session settings — design

Date: 2026-12-14. The original saves its last session's settings when it closes and sets them again at start-up
(`src/RMH_Application_SaveSession.cpp`). The owner asked for development to continue; settings that come back after a
restart are something the owner will notice at once.

## What the original does

- **At exit** (`MainGUI_FormClosing` → `RMH_Application_SaveLastSessionConfigToFile`): camera index, live palette,
  temperature correction box, fixed aspect, dual palette, enhanced resolution, snapshot / logging / recording paths,
  the 2D plot's set colours, label background, label / label background / max / min / centre crosshair / ROI /
  spot / line colours, full palette range adjustment, the CSV delimiters, the pop-up's "don't show", ultra resolution,
  recording frame rate.
- **At start** (`RMH_Application_SetSavedSessionConfigToApplication`): "Session Configuration File Found.", "Loading
  Last Session Configuration...", the values, "Session Configuration Set."; without a file "No Session Configuration
  File Found!"; a short file "Session Configuration File Is Empty Or Length Error!".

## Decided

- **Already remembered by the port** (QSettings, as each feature was ported): the paths, the CSV delimiters, the
  recording frame rate, the plot set colours.
- **`SessionStore` (app):** the rest — live and dual palette, fixed aspect, enhanced resolution (on / off), full
  palette range adjustment, the label background and every measurement colour (and the port's classic-colours switch)
  — saved at exit and whenever one changes (so a crash keeps them), set at start with the original's messages.
- **The camera choice** (index 1): the last source connected, by key, preselected (else the first real camera).
- **The Windows original's file** (`IRCAMApplicationPreset.txt` in Documents) is imported at the first start (final
  review: HANDOVER Phase 4 "plus import of the legacy session file").
- **Not saved:** the temperature correction (the P2's connect reads the defaults over it, as the original); ultra
  resolution and the pop-up (not ported yet).

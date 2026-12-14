<!-- SPDX-License-Identifier: MIT -->
# Live view and camera window pop-out; the last parity items — design

Date: 2026-12-14. The owner asked for development to continue and for every feature of the original to be kept. These
are the last 16 handler wirings of the parity map: two features (LiveViewUndockButton, ThermalCAMUndockButton) and
the forms' and main window's events, threads and timer, which the port does in its own way.

## What the original does

- **LiveViewUndockButton / ThermalCAMUndockButton** (`HandleFormsOpeningDockingAndUndocking`): the live view form or
  the camera (settings) form leaves the main window and opens on its own; closing it hides it and clears its
  docked/undocked flags (`LiveViewStream_FormClosing`, `ThermalCameraGUI_FormClosing`). Hotkeys work in it
  (`HandleLiveViewButtonsHotKeyFunctions`).
- **MainGUI_Shown** writes "Sellect A Thermal Camera Or Mode, In The Settings Menu, & Press The 'Connect' or 'Open
  File' Button."; **MainGUI_FormClosing** saves the camera form's and the session's settings; **MainGUI_KeyPress**
  passes hotkeys to the live view.
- **VideoStreamThread / SecondaryProcessingThread / MainGUIUpdateTimer**: capture and process, the Ultra Resolution
  image, and draw. **LiveViewStream_Shown / _Resize**, **LiveViewTools_Shown / _FormClosing**,
  **ThermalCameraGUI_Shown** (plot data sets 1–3 on): set-up of the forms.

## Decided

- `ViewOptions::liveUndocked` / `settingsUndocked` (not saved, as the original). The rail's LIVE and SETTINGS rows
  get a pop-out button (`screen.live.undock`, `screen.settings.undock`). The one live view (and the one Settings
  screen) moves into its own window and back: no second copy of their state. While the live view is out, the main
  window's live screen says so with DOCK; closing the window docks it again. Hotkeys work in it; snapshots and
  As-seen recording grab it there. Closing the main window closes it.
- The start-up line is written; closing the main window saves the session.
- The structural items map onto what the port already has (the backend's capture thread and `LiveSession`, the
  scene graph, Ultra Resolution, the tools window, the data sets' defaults), each with an existing or new test.

## Approaches

1. **Move the one item between windows (chosen):** the original moves the form; nothing is duplicated.
2. A second copy in a pop-out window (as Plots / Emissivity / 3D): the live view and Settings hold interaction
   state and hundreds of object names; two copies would disagree.

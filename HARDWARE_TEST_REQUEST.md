<!-- SPDX-License-Identifier: MIT -->
# The deep test on the laptop (≈ 60 min; §15 on the Windows PC is optional)

> HC-0 and HC-1 passed on 2026-12-09 (`docs/port/HC-0.md`, `docs/port/HC-1.md`); the tracking check passed on
> 2026-12-12. Every feature of the original is ported (370 of 370). New on 2026-12-15: the physical temperature
> model (§8), the 3D additions and the tracking aim (§12), the RPM (§14) and the Windows installer (§15).

**Goal (one sentence):** go through the whole program with the real camera before the first release
(`v4.0.0-qewave.1`), and note anything that does not behave as described, or that you would like different.

## 0. Install on the laptop (≈ 5 min, the only steps that need your password)

**The laptop already has the viewer (2026-12-14):** update it to today's version. In the `OpenRMH-IRCAM` folder:
`git pull`, then `scripts/install-linux.sh` (about five minutes, no password). Then start it as below.

A fresh machine: follow [`docs/LINUX.md`](docs/LINUX.md): one `sudo dnf install` line, `git clone` and `scripts/install-linux.sh`, then
the two lines for the camera rule (unplug and replug the camera after them). Start **IRCAM Thermal Viewer** from the
application menu, choose the camera in **SETTINGS** and press **CONNECT**.

(On the desktop instead: `git pull`, then `scripts/install-linux.sh` there too.)

Files go to your Desktop unless you change the folders in Settings → CAPTURES.

## 1. Fit (≈ 1 min)

Turn on the dual palette box (9) and split view, drag the zoom box onto the palette box, and click **Fit**. The zoom
box should now be exactly the palette box. The zoom window shows that area without stretching, with dark bars at
the sides if the box is tall or wide.

## 2. Snapshot and temperatures (≈ 2 min)

1. Press **S**. On the Desktop you should find:
   - `SnapShot_….png`, the live view with the colour bar;
   - `SnapShotRAW_….png`, a raw-looking image, which is normal: it is the sensor data.
2. In the rail's tool grid, click the **Save Full Frame Temperature Data** tool. A `FrameTempData_….txt` file
   appears; it opens in a spreadsheet or text editor with 192 rows of 256 temperatures.

## 3. Recording (≈ 4 min)

1. Click the **Record Live View Data** tool. It turns red, and **REC 0:00** counts up at the top.
2. Move about for 10 seconds, then click the tool again.
3. Open `Recording_….avi` in your video player. You should see the thermal picture only (Clean).
   `RAWRecording_….avi` is the sensor data, for analysis later.
4. In Settings → CAPTURES → **Recorded video**, choose **As seen**. Turn on a few markers and tracking (G), then
   record again with the left rail open. The video should look like your screen, markers and boxes included (without
   the rail), and the rail should no longer flicker while it records.

## 4. Screen recorder (≈ 1 min)

Press **V**: Spectacle should open in "record a region" mode.

## 5. Playback and the Captures screen (≈ 3 min)

1. Open **Captures** in the left rail. Everything you saved is listed, newest first.
2. Click **ANALYSE** on a `RAWRecording_…` file. The live view shows its first frame, paused, with a playback bar at
   the bottom.
3. Try **PLAY / STOP**, **◀|** and **|▶**, and drag the slider. Click ⓘ for the recording's settings. Measurements
   (spots, Max/Min) work on the recorded frames.
4. **OPEN** on a `Recording_…` file plays it in your video player.

## 6. Alarms, periodic triggers and data logging (≈ 4 min)

1. **Alarm:** in Settings → TEMPERATURE ALARMS, enable Alarm 1 on "Maximum Temp", type Above, and set High just below
   your hand's temperature. Hold your hand in view:
   - the status turns "Triggered!";
   - a red ALARM 1 chip shows on the live screen;
   - you hear a two-tone beep at once, then every 2 seconds until it is over. **TEST SOUND** beside the switch plays it
     without an alarm.

   With the action "Save Snapshot" and "Run the alarms' actions" on, one snapshot is saved; RESET allows another.
2. **Periodic trigger:** enable Event 1 with "Save Snapshot" every 5 s and press **P** on the live screen. A snapshot
   is saved every 5 s; press P again to stop.
3. **Data logging:** Data sets 1–3 (Maximum, Minimum, Center Temp) are ticked by default, as in the original. Press
   **M** on the live screen.
   - LOG 0:xx counts up;
   - after the duration (1 min by default), or after **N**, a `DataLogSession_….txt` file is on your Desktop.

## 7. Plots (≈ 2 min)

1. Choose **PLOTS** on the rail. Three lines move from the right: Maximum (red), Minimum (blue), Center (green), with
   the legend below. Hold your hand in view: the red line rises.
2. Left click the plot: "Temperature: …" follows the pointer. Right click: change the X / Y ticks, hide the grid,
   Clear Plot Data.
3. In Settings → DATA SETS AND LOGGING, click a data set's colour box and pick another colour, and set its width to 3:
   the plot follows.
4. **POP OUT** opens the plot in its own window; it keeps moving while you look at the live screen.

## 8. Camera configuration and emissivity: the physics check (≈ 8 min)

New since your question (ADR-045): the viewer now applies emissivity physically by default. A lower emissivity makes a
warm object read **hotter** (it gives off less of its own heat, so the camera underestimates it). The original's
formula did the opposite; it is still there as a switch for comparison.

You need: a mug of hot water (60–80 °C) with a kitchen thermometer in it, a strip of **black electrical tape** on
the mug's side (tape has emissivity ≈ 0.95), and ideally a bare shiny metal spot too (a spoon resting in the water).

1. Wait until the water is steady (stir, read the thermometer). Camera about 0.3 m away, pointing at the tape.
2. Settings → THERMAL CAMERA CONFIGURATION: the boxes are enabled while connected (0.0, 25.1, 25.1, 0.45, 0.98,
   1.0). Set Emissivity to **0.95** and Distance to **0.3**, press **SET**. Put a spot (T) on the tape.
   **Note the tape reading and the thermometer.** Physics says they should be within about 1.5 °C.
3. Under the same title, turn the switch **"Physical temperature model …" off** (the original's formula) and note
   the tape reading again; turn it back on.
4. Rail → EMISSIVITY: search "water", double click it. The status shows the material, and the reading changes.
5. **New: let the app learn from the thermometer.** With the tape in the middle of the picture (Emissivity 0.95 and
   Distance 0.3 still SET), go to Settings → **CHECK AGAINST A THERMOMETER**, type what the thermometer says, and press
   **ADD**. Back on the live view the tape should now read the same as the thermometer. Optional and better still: do it
   again with a glass of cold water with tape on it. CLEAR undoes it. **Note the line it shows** ("Readings corrected by
   about …").
6. Optional, the shiny metal spot: at 0.95 it reads far too cold. Lower Emissivity (try 0.3, then 0.2, **SET**)
   until it matches the thermometer; note the value. With the switch off, lowering it makes the reading colder.

## 9. Statistics (≈ 1 min)

Press the **Statistics** tool (the last one in the grid). A window "Live View Statistics:" shows the camera's name,
512 × 384 pixels (256 × 192 with Ultra Resolution off, U), the frame rate (about 25 FPS), the captured frames counting up, and the temperatures. Hold your hand
in view: Max Peak rises; click it to reset. Tick "Always In Front" and click the main window: it stays on top.

Known: **Range Usage reads over 100% on the P2** (about 120%) — the original's formula assumes a 14-bit sensor (D37); it is
not a port bug. "Always In Front" may do nothing on some Wayland desktops.

## 10. Colour bar menu and sharpening (≈ 2 min)

1. Right click the temperature tape on the right: the "Live View ColorBar:" menu. Choose ColorBar Range Mode → Manual:
   the range stops following the scene; Set ColorBar Temp Range → Max 40, Min 20 → OK: the colours spread over 20–40.
   Back to Auto.
2. Right click the image: Set Image Sharpening Strength → 5 → OK: edges look harder. Edge Focus Assist Mode → Enable:
   only the edges show; Disable.
3. Toggle Tools Panel Visibility hides the tools in the side panel; Undock Tools Panel opens them in their own window.

## 11. Histogram (≈ 1 min)

Press **6** on the live screen: a narrow histogram appears left of the temperature tape, coloured like the palette.
Hold your hand in view: bars grow at the top (warm). Right click it: try Number Of Bins → 32, and Histogram Source →
ROI 1 Area after adding an ROI (7). Press 6 again to hide it.

## 12. 3D Surface (≈ 2 min)

Rail → **3D SURFACE**: the live picture as a landscape, warm areas raised. Left drag rotates it, middle drag moves it,
right drag turns it, the wheel zooms. Right click (without dragging): try Line Mode, Surface Z Height Scale → +60%,
Reset To Default View, Save Snapshot (a SnapShot_….png in your snapshot folder).

- **New:** the surface is smooth and shaded (right click → Smooth Surface off gives the old blocky look back).
  Right click → Polygon Mode → **Point Mode**, then Point Mode Size → Size: 3: you should see the picture as a cloud
  of dots. Tell me if it is empty.
- **New:** move the mouse over the surface: its temperature shows at the bottom left. Right click → Hold Height
  Range: the surface stops rescaling; type a LOW and HIGH in the header.
- **New:** MAX and MIN markers on the surface at the hottest and coldest spots (an arrow at the edge when the spot is
  off the view); right click → Show Max / Min Markers hides them.
- **New:** right click → Steady Surface (calmer heights), and Save Surface As STL (a Surface_….stl in your snapshot
  folder; open it in any 3D viewer).
- **Tracking (halos):** TRACK → ALL with you sitting near something only slightly warm (a cushion you just left, a
  warm wall beside you): only you get a tile, not the faint warm patch next to you.
- **Tracking (new aim):** TRACK, then HOTTEST with you in view: the dot should sit on your face (the hottest part),
  not your shoulder, and the side tile should be clearly zoomed in on it.
- **Tracking with a moving camera (new, 2026-12-16):** HOTTEST, then swing the camera slowly past a person or a warm
  mug: the box should stay on it, not trail behind, and disappear the moment the target is out of view. Then **MOVING**,
  panning slowly over still warm things: they should not count as moving; a person walking should.
- **The right way up (fixed, 2026-12-16):** the 3D surface now stands as the live picture does, and the MAX marker sits
  on the hottest spot. It was upside down.

## 13. About, Ultra Resolution, calibration and pop-outs (≈ 8 min)

- The splash shows for 3 s at start; rail → **ABOUT**: the picture and links; **USER GUIDE** opens the manual, or
  says where to find it.
- **U** switches Ultra Resolution (on by default): the picture smoother at the same frame rate; a recording made
  with it on is 512 x 384.
- **Q** and **T** on the P2 say "This Function Is Not Supported For The Camera In This Version Of IRCAM Thermal
  Viewer" (the original's own answer). **SETTINGS → THERMAL CAMERA CALIBRATION:** auto shutter calibration and drift
  calibration turn on (lime border, a line each); READ INTERNAL CAMERA TEMPERATURES shows 1.000 °C (the P2 sends
  none; the original shows the same).
- **SETTINGS → DISCONNECT** stops the stream with "Thermal Camera Has Been Disconnected…"; choosing the same camera
  again in the list does not disconnect.
- **POP OUT** on the rail's LIVE row: the live view in its own window; hotkeys (H, 1, 2, …) work there; a snapshot
  is of it; **DOCK** or closing the window brings it back, and the rail is still usable. Same for SETTINGS.

## 14. HC-6: the RPM on the laptop (≈ 10 min, needs your password)

The installable package (Phase 8). If you installed with the script before, remove that copy first so only one
appears in the menu: `scripts/install-linux.sh --uninstall`.

1. Get the RPM: on GitHub open **Actions → port**, the latest run on `main`, **Artifacts → rpm**, and unzip it (or
   build it: `docs/LINUX.md`, "The RPM package").
2. Install it: `sudo dnf install ./openrmh-ircam-4.0.0-1.fc42.x86_64.rpm` (it brings everything it needs, and the
   camera rule). Unplug and replug the camera.
3. Start **IRCAM Thermal Viewer** from the menu (or `openrmh-ircam` in a terminal), choose the camera, **CONNECT**.
4. Only if it says **Camera Access** instead of connecting: press **FIX CAMERA ACCESS**, type your password,
   replug the camera and connect again.
5. Run §§1–3 of this list once more on the installed program.

**Pass:** it installs, starts from the menu and connects to the camera without anything else. **Fail:** any error
from `dnf install`, or the camera does not connect; paste the message.

## 15. Windows: the new viewer on your Windows PC (≈ 10 min, optional)

The P2 works on your Windows PC; this checks the new viewer there (nobody has run it on Windows yet).

1. On GitHub open **Actions → port**, the latest run on `main`, **Artifacts → OpenRMH-IRCAM-4-windows-installer**;
   unzip it and run `OpenRMH-IRCAM-…-qt-setup.exe` (Windows may warn that the publisher is unknown: **More info →
   Run anyway**; the installer is not signed).
2. Start **IRCAM Thermal Viewer** from the Start menu. It installs next to the original; the original still works.
3. SETTINGS: choose the camera, **CONNECT**. Then §§1–3 of this list (Fit, snapshot, recording) briefly.

**Pass:** it installs, starts, shows the live picture at about 25 FPS, and the files save. **Fail:** an error on
start (a missing DLL, a black window), no camera in the list, or no picture: tell me the message.

## What to tell me

- Did every file save, and open?
- Does the As seen video look like your screen? Is it smooth enough, or does it stutter?
- Fit: is the zoom box now exactly the palette box?
- Playback: did the recording play, step and pause as expected?
- Alarms, P and M/N: did they trigger and save as described?
- Plots: do the lines move smoothly, and does it look like the original's plot window?
- Emissivity (§8): the thermometer, the tape reading with the switch on and off, and the metal's emissivity if you tried it.
- Statistics: did the window open and update, at about 25 FPS?
- Colour bar menu: did Manual / the range dialog and the sharpening options work as described?
- Histogram: did it show and follow the scene?
- 3D Surface: does it move smoothly, and do the mouse and menu work?
- Laptop: did the install work as described, and does the camera connect there?
- About / Ultra Resolution / calibration / pop-outs: anything that did not behave as described in §13?
- HC-6 (§14): did the RPM install, start and connect? Did the Camera Access notice appear?
- Windows (§15): did the installer run, and did the viewer start and show the camera?

**Pass:** all files save and open, As seen matches the screen, and Fit matches. **Fail:** anything else; tell me
what you see.

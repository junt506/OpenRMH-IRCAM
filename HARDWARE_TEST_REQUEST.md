<!-- SPDX-License-Identifier: MIT -->
# Camera check: snapshots, recording, playback, alarms, logging, plots, emissivity, statistics, colour bar menu, histogram, 3D surface and Fit (≈ 28 min, no sudo)

> The earlier cable check is no longer needed: the owner found a cable that works (2026-12-11). HC-0 and HC-1
> passed on 2026-12-09; their results are in `docs/port/HC-0.md` and `docs/port/HC-1.md`. The tracking check
> passed on 2026-12-12 ("it works much better now").

**Goal (one sentence):** check that snapshots, the temperature file and both kinds of recording save and open
correctly, and that Fit now matches the palette box.

Build and start the viewfinder from the project folder, with the camera plugged in:

```bash
cd /home/qewave/Projects/thermal/OpenRMH-IRCAM
git checkout main && git pull --ff-only
export PATH=/home/qewave/Projects/thermal/.venv-tools/bin:$PATH
cmake --build --preset linux-gcc-release
./build/linux-gcc-release/app/quick/ircam-viewfinder
```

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
   record again. The video should look exactly like your screen, markers and boxes included.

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
   - a red ALARM 1 chip shows on the live screen.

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

## 8. Camera configuration and emissivity (≈ 3 min)

1. Point the camera at something warm with a known temperature (a mug of hot water with a thermometer in it is
   ideal). Note the reading.
2. Settings → THERMAL CAMERA CONFIGURATION: the boxes are enabled while connected (0.0, 25.1, 25.1, 0.45, 0.98, 1).
   Set Emissivity to 0.90 and press **SET**: "New Thermal Camera Configuration Has Been Set." Note the reading again.
3. Rail → EMISSIVITY: search "water", double click it. The status shows the material, and the reading changes.
4. **Tell me which way the reading moved** when the emissivity went down. The original's maths moves it DOWN; real
   physics says an object warmer than the room should read HIGHER (see PROGRESS, open question 3).

## 9. Statistics (≈ 1 min)

Press the **Statistics** tool (the last one in the grid). A window "Live View Statistics:" shows the camera's name,
256 × 192 pixels, the frame rate (about 25 FPS), the captured frames counting up, and the temperatures. Hold your hand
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

## What to tell me

- Did every file save, and open?
- Does the As seen video look like your screen? Is it smooth enough, or does it stutter?
- Fit: is the zoom box now exactly the palette box?
- Playback: did the recording play, step and pause as expected?
- Alarms, P and M/N: did they trigger and save as described?
- Plots: do the lines move smoothly, and does it look like the original's plot window?
- Emissivity: which way did the reading move, and how far from the thermometer was it at 0.98 and at the water value?
- Statistics: did the window open and update, at about 25 FPS?
- Colour bar menu: did Manual / the range dialog and the sharpening options work as described?
- Histogram: did it show and follow the scene?
- 3D Surface: does it move smoothly, and do the mouse and menu work?

**Pass:** all files save and open, As seen matches the screen, and Fit matches. **Fail:** anything else; tell me
what you see.

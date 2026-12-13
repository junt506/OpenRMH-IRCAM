<!-- SPDX-License-Identifier: MIT -->
# Camera check: snapshots, temperature files, recording and Fit (≈ 10 min, no sudo)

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

## What to tell me

- Did every file save, and open?
- Does the As seen video look like your screen? Is it smooth enough, or does it stutter?
- Fit: is the zoom box now exactly the palette box?

**Pass:** all files save and open, As seen matches the screen, and Fit matches. **Fail:** anything else; tell me
what you see.

<!-- SPDX-License-Identifier: MIT -->
# Visual check: Clear view, Balanced contrast and smart tracking on the P2 (≈ 20 min, no sudo)

> The earlier cable check is no longer needed: the owner found a cable that works (2026-12-11). HC-0 and HC-1
> passed on 2026-12-09; their results are in `docs/port/HC-0.md` and `docs/port/HC-1.md`.

**Goal (one sentence):** judge whether the new "Clear view" removes the grain you saw in low-contrast scenes
without losing detail, and whether "Balanced" contrast helps, compared with how it looked before.

Build and start the viewfinder from the project folder (the camera plugged in):

```bash
cd /home/qewave/Projects/thermal/OpenRMH-IRCAM
git checkout main && git pull --ff-only
export PATH=/home/qewave/Projects/thermal/.venv-tools/bin:$PATH
cmake --build --preset linux-gcc-release
./build/linux-gcc-release/app/quick/ircam-viewfinder
```

## 1. Grain (≈ 5 min)

Point the camera at your room or living room from a distance, the scene that looked grainy before.

1. **Clear view is on by default.** Look at the picture for a few seconds.
2. **Hold B.** The picture switches to the original processing and an "ORIGINAL" badge shows. Let go: Clear view
   again. Compare a few times.
3. **Y (sharpening), with Clear view on:** press Y once to switch it off, once more to switch it back on. With Clear
   view, sharpening should now add edges without bringing the grain back.
4. **Walk through the scene, or wave a hand in front of the camera:** a moving person should not leave a smeared
   trail.

## 2. Balanced contrast (≈ 3 min)

Open Settings (left rail) → DISPLAY → Contrast → **Balanced**, then go back to the live view on the same scene.
Flat areas should show more variation. The temperature scale's labels change, because the colours are now spread by
how common each temperature is. Switch back to Linear to compare.

## 3. Smart tracking (≈ 8 min)

Press **G** (or TRACK in the left rail) to turn tracking on. Tiles appear on the right for warm things, each joined
to its target by a coloured line.

1. **Desk:** point the camera at warm components (a charger, a laptop's vents, a powered board). In the panel's
   header choose **Electronics**. Each warm part should get its own tile.
2. **Person:** choose **Human** and walk across the view; your tile should follow you smoothly. Turn **MOVE** on
   in the rail: only moving warm things get new tiles; stand still and yours stays.
3. **Clicks:** left-click a tile to pin it (it keeps its target); right-click to dismiss it.
4. **Sensitivity:** drag the slider in the panel's header if too much or too little is picked up.
5. **Outdoors, if you can:** **Animal**, with the laptop held still.

## What to tell me

- Grain: better / same / worse than before (with B held for comparison).
- Detail: kept / lost (for example, edges of furniture, a doorframe).
- Moving things: any smearing or trails?
- Balanced: helpful, or do you prefer Linear?
- A screenshot of the same scene with B held and released helps a lot.
- Tracking: did it pick up the right things? Too many / too few? Did tiles follow smoothly, swap targets, or flicker?
  Which preset and sensitivity worked best for your desk and for people?

**Pass:** grain clearly less than with B held, edges as sharp or sharper, no trails. **Fail:** anything else; tell
me what you see and I'll tune it.

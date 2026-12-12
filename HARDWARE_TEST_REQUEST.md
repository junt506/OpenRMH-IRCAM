<!-- SPDX-License-Identifier: MIT -->
# Camera check: tracking that sees whole objects, and the Hottest lock (≈ 15 min, no sudo)

> The earlier cable check is no longer needed: the owner found a cable that works (2026-12-11). HC-0 and HC-1
> passed on 2026-12-09; their results are in `docs/port/HC-0.md` and `docs/port/HC-1.md`.
> The owner's first visual check (2026-12-12) found three things:
> - Clear view lost detail, so it is now off by default.
> - Balanced contrast spoiled the picture, so it has been removed.
> - Tracking cut a person into pieces. That is fixed below.

**Goal (one sentence):** check that a person is one target, that HOTTEST stays locked on its target until it
leaves, and that the three modes are easy to tell apart.

Build and start the viewfinder from the project folder, with the camera plugged in:

```bash
cd /home/qewave/Projects/thermal/OpenRMH-IRCAM
git checkout main && git pull --ff-only
export PATH=/home/qewave/Projects/thermal/.venv-tools/bin:$PATH
cmake --build --preset linux-gcc-release
./build/linux-gcc-release/app/quick/ircam-viewfinder
```

## 1. The picture (≈ 1 min)

1. The picture should look like the original: no Clear view.
2. Settings has no Contrast choice any more.

## 2. HOTTEST: one target, locked (≈ 6 min)

Press **G**, or TRACK in the left rail. The panel on the right has **HOTTEST · ALL · MOVING** at the top.
HOTTEST is chosen, and the preset is **Any**.

1. **Stand in front of the camera, as in your screenshot.** You should get **one** box around all of you, and one
   tile marked **LOCKED**.
2. **Put something warm down on a desk, well away from you**, such as a mug, a phone charger or a laptop. Leave at
   least a hand's width of cooler space between you on the screen. Anything you hold or touch counts as part of you,
   by design.
   - The lock stays on you.
   - The warm thing gets a thin grey outline with a small **LOCK** chip.
   - Click the chip: the lock moves to it.
3. **Walk out of the frame.** The tile goes. About half a second later the lock picks the hottest thing left.
4. **Right-click the tile:** it skips to the next hottest thing.

## 3. ALL and MOVING (≈ 4 min)

1. **ALL:** a tile for each warm thing, up to ten. You should be one tile, not many.
2. **MOVING:** hold the camera still.
   - Only things that move get a tile.
   - If you pan the camera, the panel says "Hold the camera still for MOVING".
3. **Presets:** try **Human** while you stand in view, and **Electronics** on a desk.

## 4. A short recording for tuning (≈ 2 min, optional but very useful)

Close the viewfinder first: only one program can use the camera at a time. Then:

```bash
./build/linux-gcc-release/tools/ircam-capture --raw-avi --frames 750 --out hc1/person
```

While it records (about 30 s), stand in view, move your arms, walk out and back in, and hold a warm mug for a few
seconds. The file stays on your computer (`hc1/` is never uploaded). I can then run
`./build/linux-gcc-release/tools/ircam-tracking-bench hc1/person/*.avi` on it to tune the presets.

## What to tell me

- Were you **one** box? If not, roughly how many, and when (standing close, far, moving)?
- Did HOTTEST stay on you while something hotter was in view? Did the LOCK chip move it?
- Standing very close (filling most of the screen), were you still one box?
- Did the lock let go when you left, and pick something else after a moment?
- Can you now tell HOTTEST, ALL and MOVING apart?
- A screenshot of anything odd helps a lot.

**Pass:**
- one box per person;
- the lock holds until the target leaves;
- the modes are clear.

**Fail:** anything else. Tell me what you see and I'll tune it.

<!-- SPDX-License-Identifier: MIT -->
# Cable check: the new ceiling cable on port 7-2, before mounting (≈ 15 min, no sudo)

> HC-0 and HC-1 passed on 2026-12-09; their requests and results are in `docs/port/HC-0.md` and `docs/port/HC-1.md`.

**Goal (one sentence):** before the new cable goes into the ceiling, confirm the P2 connects through it on port 7-2
(the CPU's USB controller) every time, and take a first look at the new viewer with the real camera.

Lay the cable out on the desk. Plug its PC end into the same port 7-2 socket that worked with the passive adapter,
and the P2 into the far end, using the same adapters you will use in the ceiling. (Right now the INIU cable's hub
is in port 7-2; it has to come out of that socket for this test. Use any other port for it.)

Everything runs from the project folder:

```bash
cd /home/qewave/Projects/thermal/OpenRMH-IRCAM
git checkout main && git pull --ff-only
export PATH=/home/qewave/Projects/thermal/.venv-tools/bin:$PATH
cmake --preset linux-gcc-release && cmake --build --preset linux-gcc-release --target ircam-doctor ircam-viewer
mkdir -p cable
```

## 1. Five plug-ins (≈ 5 min)

Start the watcher (3 minutes; it prints a line each time the camera appears or disappears):

```bash
build/linux-gcc-release/tools/ircam-doctor --no-grab --watch 180 2>&1 | tee cable/watch.txt
```

While it runs, **unplug the P2 and plug it back in 5 times**. Wait about 10 s after each plug-in and about 5 s after
each unplug.

- **Pass:** 5 `ADDED` lines for `3474:4281`, each followed by a `REMOVED` line.
- **Fail:** fewer than 5 `ADDED` lines. Then run this, which lists what the kernel saw:

  ```bash
  build/linux-gcc-release/tools/ircam-doctor --no-grab 2>&1 | tee cable/failures.txt
  ```

  It covers the whole boot, so entries from before the test (e.g. Dec 09) are old; only times during the test count.

## 2. Frames through the cable (≈ 1 min)

With the P2 plugged in:

```bash
build/linux-gcc-release/tools/ircam-doctor --frames 250 2>&1 | tee cable/frames.txt
```

**Pass:** the USB path shows port `7-2` on the Raphael (CPU) controller; the grab line says about 25 fps with
`lost 0`; the firmware temperatures look like your room.

## 3. First look at the new viewer (≈ 5 min, optional)

```bash
build/linux-gcc-release/app/ircam-viewer
```

1. **Settings** page: choose the P2 in the list and press **Connect**. The Stream page should open with the live image.
2. Try the keys **H** (stop/run), **O** (one frame), **C**, **F** and **K** (units), **X** (smooth) and **A** (aspect).
   Drag the grey MAX/MIN tags on the colour bar.
3. Close the window when done.

Greyed-out tool buttons are features not ported yet. Tell me anything that looks wrong or feels slow.

## What to send back

- `cable/watch.txt` and `cable/frames.txt` (and `cable/failures.txt` if step 1 failed).
- One line about the viewer: did the image appear, and did anything misbehave?

**Mount the cable only if steps 1 and 2 pass.**

<!-- SPDX-License-Identifier: MIT -->
# HC-1 — first light with the Thermal Master P2 (2026-12-09)

**Result: pass** on the owner's desktop (Fedora 42, kernel 6.19.14), V4L2 backend, release build of `main`
(`f1db182`..`222af10`). Replug check not done on the desktop (see HC-0, enumeration problem).

| Check | Pass condition | Result |
|---|---|---|
| Camera found | `3474:4281`, camera 18, pool 4, access OK | `/dev/video2  3474:4281  Thermal Master P2 (Camera)`, read/write OK |
| Frame rate | 25 ± 0.5 fps over 250 frames | **25.04 fps**, interval 39.94 ± 0.80 ms (doctor); 25.00 fps after the stats fix |
| Dropped frames | 0 | **0** in every run |
| Frame layout | row-193 marker found | **found** in every run |
| Room | 15–35 °C | doctor: 20.0–28.2 °C, mean 22.8 °C; capture: 15.1–20.0 °C, mean 16.6 °C (scene differed) |
| Hand | 30–36 °C | **30.5–31.6 °C** (firmware), core pool 4 decode of the snapshot 30.1–31.1 °C |

## Finding: a 2.8 s pause after the first frame of every stream

From the second stream after plug-in on, the P2 delivers frame 0 immediately, then nothing for **2.796 s**, then a
steady 25 fps. Confirmed with `v4l2-ctl --stream-mmap` (100 frames take 6.8 s of wall time, 2.8 s more than
100/25). The first stream after plug-in had no pause. Probably the shutter calibration at stream start (owner to
confirm whether the shutter clicks). It made `ircam-capture` report 19.58 fps; `CaptureStats` now reports the
start-up delay separately and measures the rate from the second frame (`25.00 fps … start-up 2796 ms`).

The owner confirms the shutter clicks at plug-in, at stream start and at random times while running.

Consequences: the app should show "calibrating…" for the first ~3 s of a stream and must not treat the pause as a
lost camera; frame 0 should not be used for measurements until the pause is understood.

## Files (owner's machine, not committed)

`hc1/doctor.txt`, `hc1/capture.txt`, `hc1/hand.txt`, `hc1/SnapShotRAW_*.png` (room), `hc1/hand/SnapShotRAW_*.png`,
`hc1/RAWRecording_*.avi` (250 frames). Both snapshots decode with the core's pool 4 path (`ircam-raw summary`).
Committing the room snapshot as the first P2 fixture (`tests/fixtures/thermal-master-p2/…`) needs the owner's OK.

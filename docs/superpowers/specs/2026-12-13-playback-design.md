<!-- SPDX-License-Identifier: MIT -->
# Playback of recordings and the Captures screen — design

Date: 2026-12-13. This is plan 3b of the viewfinder design (`2026-12-10-viewfinder-ui-design.md` §5.3:
"VideoPlayBackTools, Snapshot/Recording Analysis → Captures screen (open, play back, analyse)"; approved
2026-12-10). The owner asked for development to continue while away ("continue with development as much as you can
do").

## Why

The original opens a RAW recording in Recording Analysis mode with a **Video Playback Controls** window:
- **Controls:**
  - Play / Stop: a timer at the recording's frame rate;
  - step back and forward: back from the first frame goes to the last, forward past the last goes to the first;
  - a frame slider;
  - "Top most".
- **Labels:**
  - duration, number of frames, current frame;
  - elapsed and remaining time as `HHH:MM:SS.mmm`;
  - frame rate and frame size;
  - the recording's temperature correction, ambient, reflected temperature, humidity, emissivity and distance.

The port opens RAW files, but it plays a recording straight away and loops, with no controls. The viewfinder's
Captures entry is still a placeholder.

## Goals

1. **The original's playback controls and labels** while a RAW recording is the source:
   - It opens paused on the first frame, as the original.
   - Play, Stop, step, and a slider, with the same wrap rules.
   - Elapsed and remaining time in the original's format; the information labels.
   - **"Keep on top"** (the original's Top most): the bar stays shown instead of hiding after a few seconds without
     the mouse.
2. **The Captures screen:**
   - It lists what the app saved in the snapshot and recording folders, newest first: snapshots, RAW snapshots,
     recordings, RAW recordings and temperature files.
   - A RAW file opens for analysis in the live view.
   - Any file can be opened with the desktop's default app, or shown in its folder.

## Non-goals

- Playing the MJPG `Recording_*.avi`: the desktop's video player does that, so the Captures screen opens it there.
- Snapshot / Recording Analysis beyond what opening the file already gives: the measurements, trackers and tools work
  on replayed frames as on live ones.

## Decided

- **`ReplayBackend` gains playback control:**
  - `setPaused`, `seek`, `position`;
  - `Options::startPaused`.
  - Paused, it keeps delivering the current frame at its rate, as the original's stream loop re-read the same frame.
- **`PlaybackModel` (app, UI-neutral)** exposes the controls and labels for the session's replay. Frame indexes run
  0 … N−1. The original's slider allowed N, one past the last frame, which read nothing (logged as a defect).
- **QML:**
  - a playback bar along the bottom of the live view while a recording plays, with an ⓘ panel for the labels;
  - `CapturesScreen.qml` replaces the placeholder.
- **The Captures list** comes from `CaptureController`'s folders (`CapturesModel`), refreshed when the screen opens and
  after each save.

## Left to the builder

The layout, icons, the auto-hide timing (3 s, as the rail) and the test scenes.

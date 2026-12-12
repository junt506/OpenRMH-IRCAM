<!-- SPDX-License-Identifier: MIT -->
# Snapshots, temperature files and recording in the viewfinder — design

Date: 2026-12-12. This is part of plan 3 of the viewfinder design (`2026-12-10-viewfinder-ui-design.md` §10 step 2:
"snapshot and recording"). The owner chose option 3 in chat: "i want to be able to record the clean screen or
exactly what i am seeing with the markers etc." Playback and analysis (the Captures screen) is a separate,
later plan.

## Why

The original app saves snapshots, full-frame temperature files and recordings. The new viewfinder shows these
tools but greys them out. The owner wants all of the original's features, plus videos that show what they see:
the markers and the tracking boxes.

## What the original does (facts from `src/`)

- **Snapshot** (`SnapshotButton`, hotkey S → `RMH_ThermalViewer_SaveLiveViewSnapshot`):
  - It saves a PNG of the live view panel to the snapshot folder as `SnapShot_HHmmssfffddMMyyyy.png`. With
    "Include colour bar" (default on) the PNG includes the colour bar.
  - With "Save RAW sensor snapshot" (default on) it also saves the RAW snapshot PNG (`makeRawSnapshot`, already in
    the core).
  - Status messages:
    - "Snapshot Has Been Saved To Path Location." / "Could Not Save The Snapshot To Path Location!"
    - "RAW Snapshot Has Been Saved To Path Location." / "Could Not Save The RAW Snapshot To Path Location!"
- **Full-frame temperatures** (`SaveTempFrameDataButton` → `RMH_ThermalViewer_SaveFullFrameTemperatureDataToCSVFile`):
  - It takes a single-frame trigger, then writes `FrameTempData_HHmmssfffddMMyyyy.txt` to the snapshot folder.
    The content is `csvMatrix`, already in the core, in the selected unit, with the full-frame delimiter.
  - Message: "Full Frame Temperature Data CSV, Has Been Saved To Path." Then live view restarts.
- **Recording** (`RecordingButton`, a toggle → `RMH_ThermalViewer_StartStopVideoRecording`):
  - **Start** opens `Recording_HHmmssddMMyyyy.avi` (MJPG, the processed image at the sensor resolution, at the
    recording frame rate, 1–25). With "Save RAW analysis recording" (default on) it also opens
    `RAWRecording_HHmmssddMMyyyy.avi` (`RawRecordingWriter`, already in the core).
  - **Each frame:** every (camera fps ÷ recording fps)-th camera frame is written to both files.
  - **While recording:** the button is red, the RAW-recording switch is disabled, and so is Ultra Resolution.
  - **Messages:** "Video Recording Has Started." / "Video Recording Has Stopped."
- **Screen capture tool** (`RecordButton`, hotkey V):
  - It opens the chosen Windows screen recorder (Snipping Tool or Screen Recorder for Windows 11).
  - Messages: "Opening Video Capturing Program..." / "Could Not Open The Selected Capturing Program!"
- **Settings** (ThermalCameraGUI):
  - the snapshot folder and the recording folder (default: the Desktop), with "No New Default … Path Was Choosen!"
    and "New Default … Path Was Choosen." messages;
  - Include colour bar, Save RAW sensor snapshot, and Save RAW analysis recording;
  - the recording frame rate;
  - the full-frame CSV delimiter;
  - the capture-tool choice.

## Goals

1. Every one of the above, with the original's file names, formats, defaults and messages.
2. **Recorded view** (new, the owner's option 3): **Clean** (the original's video, the picture only) or **As seen**
   (the live view exactly as on screen: markers, tracking boxes and, with "Include colour bar", the tape). Clean
   is the default. It applies to the MJPG video only; the RAW recording is unchanged.
3. A recording indicator while recording: a red dot and the elapsed time in the status line.

## Non-goals

- Playback and analysis of recordings: the Captures screen, a later plan.
- Ultra Resolution recording: Ultra Resolution is not ported yet. The clean video is at the sensor resolution.
- The 3D surface snapshot: there is no 3D screen yet.

## Approach (decided)

- **MJPG without new dependencies:** JPEG frames come from Qt's own JPEG writer (`QImage`, the same `qjpeg`
  plugin Qt ships and deploys). The core's AVI writer learns compressed, variable-size frames, padded to even
  sizes and indexed like FFmpeg's MJPG AVIs, so VLC, ffmpeg and Windows players open them.
- **Clean picture:** a core function colours a frame's AGC field with its formatted live palette (and the dual
  palette inside the dual box, inverted as set), as the renderer's exact path does, to 8-bit RGB.
- **As seen picture and panel snapshot:** the viewfinder grabs its live area (image, overlays and, when included,
  the tape) with Qt Quick's item grab. The PNG snapshot is that grab, as the original's panel snapshot was a screen
  copy of the panel.
- **Screen capture tool:**
  - **On Windows:** the original's two Store apps.
  - **On Linux:** the first installed of Kooha, Spectacle (KDE) or OBS Studio. If none is installed, the message
    names the desktop's own shortcut (GNOME: Ctrl+Shift+Alt+R).
- **One UI-neutral controller,** `CaptureController` in `app/src`, holds the settings (remembered with
  `QSettings`), the actions, the recording state and the frame decimation. QML wires the tools, the S and V
  hotkeys, the status-line indicator and Settings → CAPTURES.

## Left to the builder

The layout of the Settings section, the indicator styling, the JPEG quality (90) and the test scenes.

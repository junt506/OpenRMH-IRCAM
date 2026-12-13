<!-- SPDX-License-Identifier: MIT -->
# Temperature alarms, periodic triggers and data logging — design

Date: 2026-12-13. This is part of step 2 of the viewfinder design (`2026-12-10-viewfinder-ui-design.md` §5.3: "the
original's settings windows (camera, configuration, calibration, alarms, triggers, logging) → the Settings screen,
sectioned"; approved 2026-12-10). The owner asked for development to continue while away. The core logic already exists:
`ircam/alarms.h` and `ircam/data_logging.h`.

## What the original does (facts from `src/`)

### Temperature alarms (5)

Each alarm has:
- **enabled;**
- **a data source**, one of 45: Maximum, Minimum, Average, Center, Temp Point 1–10, Line 1–5 Max/Min, ROI 1–10
  Max/Min, Mouse Position;
- **a type:** Above (value ≥ high), Below (value ≤ low) or Window (triggered outside low < value < high);
- **low and high thresholds:** defaults 10 and 60, range −200 to 1000, 2 decimals;
- **an action:** None, Start / Stop Data Logging, Start / Stop Video Recording, Save Snapshot, Save Frame Temp Data;
- **a status label:** "Triggered!" in red, or "Normal".

Alarms are checked on every frame. Shared settings:
- **Sound:** a 2-second timer plays the system alert while any alarm is triggered.
- **Trigger events:**
  - an interval timer: 0.1–7200 s, default 1 s;
  - it performs each triggered alarm's action once;
  - that alarm's Reset button (lit while executed) re-arms it.

### Periodic triggers (5)

Each trigger has:
- enabled;
- a function (the same seven actions);
- an interval of 1–100000 s (default 5);
- "disable after triggering".

The Periodic Trigger Timer tool (hotkey P) toggles a 1-second timer. It cannot be switched on while live view is
stopped, and switches itself off when no event is enabled. Message: "No Periodic Trigger Events Are Enabled...".

### Data logging

- **Up to 10 data sets.** Each has a check box and a source, one of 61:
  - Maximum, Minimum, Average, Center;
  - Temp Point 1–10;
  - Line 1–5 Max/Min/Avg;
  - ROI 1–10 Max/Min/Avg;
  - Mouse Position;
  - Thermal Sensor Drift.

  Each also has a plot colour and a line width, which belong to the Plots screen (later).
- **Timing:** an interval of 0.04–7200 s (default 0.04) and a duration in h/m/s (default 1 min).
- **File:** a folder (default: the Desktop) and a delimiter. The file is `DataLogSession_HHmmssfffddMMyyyy.txt`:
  - a header line "Sample", "Time(ms)" and the active set names;
  - then one row per interval, until the duration plus one interval has passed.
- **Start and stop:** Start (M) and Stop (N).
- **Messages:**
  - "Data Logging Has Started."
  - "Data Logging Is Already Running!"
  - "Data Logging Session Has Stopped."
  - "No Data Logging Session Is Running..."
  - the folder messages.

## Goals

1. All of the above, with the original's lists, defaults, ranges and messages, in three Settings sections: ALARMS,
   PERIODIC TRIGGERS and DATA LOGGING.
2. **Visible state on the live screen (new, small):**
   - a red "ALARM n" chip in the status pill while an alarm is triggered;
   - "LOG m:ss" while logging runs;
   - the Periodic Trigger tool lit while its timer runs.
3. **Settings are remembered.** The original saved them in its session presets.

## Non-goals

- The Plots screen (the live 2D plot, the data sets' colours and line widths): a later plan.
- "Thermal Sensor Drift" needs the camera's drift calibration, which is not ported. Until it is, that source logs
  "NaN".

## Decided

- **`ReadingSources` (app):** the value of an alarm source or a data-log source, read from the last frame
  (max/min/avg/centre) and from `MeasurementModel` (spots, lines, ROIs, the cursor). As the original's arrays (never
  cleared), an element reads 0 before it first exists and its last value after it is removed; the cursor likewise
  (final review, 2026-12-13).
- **`AlarmsModel`:** the five alarms, sound and trigger events, built on the core state machines.
- **`PeriodicTriggers`:** the five events, built on `periodicTriggerTick`.
- **`DataLogger`:** a `QTimer` (`Qt::PreciseTimer`) at the interval runs the core `DataLogSession`; rows are appended to
  the file.
- **Actions** go to `DataLogger` and `CaptureController`:
  - start and stop recording do nothing when already in that state, as the original's flags;
  - snapshot;
  - temperatures.
- **The sound** is `QGuiApplication`'s platform beep (`QApplication::beep`). There is no new dependency.

## Left to the builder

The section layout, the indicator styling and the test scenes.

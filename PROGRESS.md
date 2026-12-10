<!-- SPDX-License-Identifier: MIT -->
# PROGRESS — phase ledger

Read `CLAUDE.md` first. Plan: `docs/port/HANDOVER.md` §13. Update this file after every commit.

## Current
- **Phase:** 2 — Camera backends + replay
- **Step:** 2.3 libusb vendor helper / P3 protocol (needs HC-0 packages), DirectShow wrapper; HC-0 + HC-1 requested (PR #9 merged)
- **Waiting on owner:** HC-0 and HC-1, run on the **laptop** (`HARDWARE_TEST_REQUEST.md` §0).
- **HC-0 status (2026-12-09 19:05):** packages + udev rule installed OK. P2 fails USB enumeration on this PC
  (`error -71`, "device not accepting address"), on chipset root port `1-3` and behind the VIA hub `5-1.1`;
  it enumerated once (18:52:56, `3474:4281`, Mfr "Raysentek Co.,Ltd", Product "Camera", bcdDevice 2.00, UVC 1.10,
  uvcvideo bound). The camera works on the owner's Windows PC. `old_scheme_first=Y` did not help (reverted).
  Lead: PC resumed from suspend at 18:27 with `xHC error in resume, USBSTS 0x401, Reinit` on 13:00.0 and 15:00.0.
  19:10 cold boot: no change (fails at boot on `5-1.1`, then on `1-3`). 19:18 port `3-2` (controller 15:00.0)
  fails; 19:20/19:28 a second cable fails on `1-3`. `5-1` (VIA 2109:2210) is a hub inside the PC. Same camera + same
  cable work on another (Windows) PC's USB-A port, so camera and cables are fine: it is this PC (Linux or its USB).
  No known P2-on-Linux issue found (it is a plain UVC device elsewhere). Next: CPU-controller root port (bus 7, the
  Yeti X port); then kernel 6.17.13 (6.15.9 also installed); then BIOS update / Fedora live USB.
  19:31–19:35: also fails on the CPU controller (bus 7, through the socket cable's VIA hub, which is *in the cable*)
  and on ports `1-3`/`3-1`; `2109:2210:o` (HUB_SLOW_RESET) was set but never applied (hub not replugged).
  **Resolved for the checkpoints:** the P2 connects normally on the owner's **laptop** (same Fedora 42). So Linux and
  the camera are fine; it is this desktop's USB with this camera. Owner declines BIOS/kernel changes. HC-0/HC-1 now
  run on the laptop (`HARDWARE_TEST_REQUEST.md` §0). Desktop fix later, hardware only (powered hub / PCIe USB card).
  Note for the app: a P2 that never enumerates is invisible to software — doctor/docs must point users at the
  kernel log (`error -71`) and suggest another port/hub/computer.

## Phase status

| Phase | Status | Notes |
|---|---|---|
| 0 Bootstrap | ✔ done (HC-0 pending) | see below |
| 1 Core extraction | ✔ done (PR #8) | 1.1–1.7 (skeleton, image processing, formats, live logic, RAW recordings, reference pools 5/6 + fuzzing, status messages); exit check in 1.7 |
| 2 Camera backends + replay | in progress | 2.1 interface, V4L2, synthetic, replay, doctor, capture, hot-plug (PR #9); 2.2 profiles; HC-1 |
| 3 Renderer | — | |
| 4 Qt parity | — | HC-2 |
| 5 Physics | — | HC-3 |
| 6 P2 vendor controls | — | HC-4 |
| 7 Smoothness + zoom | — | HC-5 |
| 8 Packaging | — | HC-6 |
| 9 Extras | — | |
| 10 Replace legacy, release | — | |

## Phase 0 log (2026-12-08)
- `gh auth status`: logged in as `junt506` (scopes repo, workflow). No login needed.
- Forked `Cyclotronic/OpenRMH-IRCAM` → `junt506/OpenRMH-IRCAM`, cloned to `./OpenRMH-IRCAM` at upstream `1557ef9`.
  `upstream` push URL disabled (ADR-004).
- Ledger files: `CLAUDE.md`, `PROGRESS.md`, `docs/PARITY.md`, `docs/DEFECTS.md`, `docs/DECISIONS.md`,
  `docs/port/HANDOVER.md`, generated `docs/port/UI-INVENTORY.md` (202 handlers, `tools/port/ui_inventory.py`).
- DirectShow layer provenance verified against kcwongjoe/directshow_camera `a19fde8` (30 files, 0–77 diff lines each);
  `NOTICE.md` updated, `third_party/directshow_camera/LICENSE` added and shipped by the Windows zip + installer.
- `packaging/linux/70-openrmh-ircam.rules` written (installed by owner at HC-0).
- cmake 4.5.1 + ninja 1.13.2 in `../.venv-tools` (ADR-002).
- **Upstream test baseline (unmodified upstream `1557ef9`):**
  - `python3 tests/static/check_source.py` → **exit 1, 10 errors, 1 warning** (pool 5/6 switch-coverage gaps; decoder
    lacks pools 5/6). Pre-existing upstream; recorded as D13.
  - `python3 -m unittest discover -s tests/tools` → **Ran 18 tests, OK**.
  - `python3 tests/check_fixtures.py` → **0 fixtures, 0 errors** (no captures exist yet).

## Phase 1 log
### 1.1 Core skeleton (2026-12-08, branch `port/1-core-skeleton`)
- Top-level CMake + presets (`linux-gcc-debug`, `linux-gcc-release`, `linux-asan`, `windows-msvc`), warnings as errors
  in CI, doctest (ADR-003), stb PNG (ADR-006).
- `libircam_core`: palettes (52, compiled verbatim from the header, ADR-005), camera table, YUY2 → 14-bit decode,
  thermographic LUT, AGC, ROI read, calibration metadata, atmospheric model — the author's routines with their own names
  in `core/legacy/` (ADR-007); RAW snapshot PNG read/write + `IRCAM.RA` metadata (`ircam/snapshot.h`).
- `tools/ircam-raw summary` matches upstream's Python decoder field for field (ADR-008): pools 1–4, 27 P2 settings.
- Pinned: D1, D2, D14 (new). Checked: D8 (all 7 geometries), D11 (not a defect). New: D15 (Python decoder lacks pools 5/6).
- Local: `ctest --preset linux-gcc-debug` 6/6 pass; doctest 22 cases / 49,711 assertions. ASan runs in CI only
  (libasan not installed locally; added to HC-0).
- CI: new `.github/workflows/port.yml` (Fedora 42 container debug + ASan, Windows MSVC, Python tests, HC-0 package-name check).

### 1.2 Image processing (2026-12-08, branch `port/1-image-processing`)
- PR #2 merged (CI green after `DOCTEST_CONFIG_USE_STD_HEADERS` fixed MSVC string_view printing).
- `core/legacy/RMH_ImageProcessing_Core.{h,cpp}`: every routine of `RMH_ImageProcessing_Library.cpp` except the
  WinForms PictureBox drawer; plus `RMH_Math_Round` / `RMH_Math_absDouble`. Extractors kept in `tools/port/extract/`
  and reproduce the committed files exactly.
- New defects: D16 (median filter reads/writes past its stack array; fixed in core, legacy behaviour characterised),
  D17 (unrolled loops overrun on 640×512; harmless with the legacy buffers).
- `tests/core/test_image_processing.cpp`: independent properties + 23 golden digests (libm-free so they hold on MSVC);
  mutation check (bilinear ceil constant) detected.

### 1.3 Text formats (2026-12-08, branch `port/1-formats`)
- PR #3 merged (MSVC needed `_CRT_SECURE_NO_WARNINGS` for `std::getenv` in tests).
- `ircam/text_format.h` (ADR-009): .NET Framework `F5` rounding, C++ fixed, legacy `stoi`/`stof`/bool parsing,
  timestamps — all locale-independent (tested under `da_DK`, where `printf` really gives "1,5").
- `ircam/csv.h`: header/data/matrix CSV text, delimiters, file names, the legacy line reader (CRLF accepted).
- `ircam/session.h`: the 81-line session file; a hand-built Windows CRLF fixture loads field by field and re-saves
  byte-identically; length and format errors behave as in the legacy app (partial application kept).
- `ircam/emissivity.h`: the 77-entry table from the author's header.
- New defects: D18 (culture-dependent CSV numbers, fixed), D19 (120-line reader overflow, fixed).

### 1.4 Live-view logic (2026-12-08, branch `port/1-live-logic`)
- PR #4 merged.
- `ircam/alarms.h`: alarm evaluation and once-until-reset actions; periodic triggers (1 s ticks, None self-disables,
  disable-after-trigger, timer stops when all are off).
- `ircam/data_logging.h`: the logging session (32-bit ms arithmetic as on Windows, stop rule, rows via `ircam/csv`).
- `ircam/line_analysis.h`: line pixel walk (8 types), line max/min/avg with rotation and unit conversion, histogram
  binning (raw, temperature, line).
- New defects: D20 (interval truncation, pinned), D21 (histogram NaN index, pinned without UB).
- Note for tests: pool 4 temperatures are NaN until `temp_shutter`/`temp_core` are set and the LUT step has run, which
  is the app's order (ReadCalFrameMetaData, then GenerateThermoGrapicLookUpTable).

### 1.5 RAW recordings (2026-12-08, branch `port/1-raw-avi`)
- PR #5 merged.
- Observed with OpenCV 4.9.0 (the legacy app's version): its FFmpeg writer rounds the FrameWidth x (FrameHeight + 1)
  size down to even, so a P2 recording stores 256 x 386 RGBA frames (R,G,B = frame buffer bytes 0,1,2; alpha 255;
  top-down although `biHeight` is positive) and the metadata row (385) survives; the padding row is dropped.
- `ircam/avi.h`: RIFF/AVI 1.0 + OpenDML reader (chunk walk, truncation-tolerant) and writer (FFmpeg's header values,
  `idx1`, `indx`/`ix00`/`dmlh` past the RIFF limit). `ircam/raw_recording.h`: legacy geometry, file name, extension
  rule, `RAWVideoFileInfo`, `_ReadAVIFile_*` status codes, Recording Analysis setup. `openSnapshotAnalysis` now shares
  `openRawAnalysis` with it (snapshot results unchanged: the existing tests pass untouched).
- ADR-010 (no OpenCV in the port). New defects D22 (reader relies on the writer dropping a row; fixed in core), D23
  (frame 1 used for setup; one-frame recordings refused; fixed in core). D9 fixed in core.
- Verified locally with opencv-python-headless 4.9.0.80: OpenCV-written files read byte-exact by the core
  (incl. a 1.1 GB file FFmpeg writes as OpenDML) and core-written files read byte-exact by OpenCV the legacy way
  (incl. core OpenDML files, random seeks). CI repeats this with Fedora's OpenCV and with the Windows app's own DLLs.
- Fixture `tests/core/data/opencv490_raw_8x4.avi` (6 KB) from `tests/tools/make_opencv_avi_fixture.py` (reproducible).
- Not done here: the processed MJPG recording (AN-04) — encoder choice in Phase 4.

### 1.6 Reference decoder pools 5/6, fuzz targets (2026-12-08, branch `port/1-decoder-pools56`)
- PR #7 merged after the CI fixes and D24/D25 listed under 1.7. PR #6 merged (CI logs checked: the Windows job read and wrote through the app's own OpenCV DLLs, incl. the
  1.1 GB OpenDML file; Fedora's cv2 ran in ctest).
- D15 fixed: `tests/tools/ircam_raw.py` decodes pool 5 (3-byte snapshot, de-interleave) and pool 6 (deci-kelvin);
  the C++ core and the Python decoder agree on both (`test_core_vs_reference.py`, mutation-checked).
- `tests/fuzz`: targets `snapshot`, `snapshot_frame`, `recording`, `session`; replay driver in ctest (every build,
  ASan/UBSan in CI); libFuzzer binaries with the new `linux-clang-fuzz` preset, CI job `fuzz` (60 s per target).
  This is also the first clang build of the core and tests (`-Wshadow=local` is now GCC-only).

### 1.7 Status messages, Phase 1 close-out (2026-12-08, branch `port/1-status-log`)
- PR #7 CI fixes: clang flagged libstdc++'s `<ciso646>` `#warning` through doctest (silenced for the doctest
  target only), MSVC C4244 in the fuzz targets, and clang's UBSan found a test that indexed past a palette row.
- First libFuzzer run found D24 (pool 1/3, unlisted width: `MetaData2Index` = `UINT_MAX`, legacy reads wrap to the
  buffer start; the core asked for 8 GiB). Pinned, fixed in the buffer sizing; input kept in `tests/fuzz/regressions/`.
  The next run found D25 (frames narrower than 13 px: the legacy metadata reader reads up to 3 bytes past the
  row, harmless in the legacy buffer, an overflow in the port). Pinned; `readRawMetadata` reads a zero-padded row.
- `ircam/status.h`: `ILogSink`, `StatusType` (the legacy Normal/Success/Warning/Error), `StatusLog` (collects lines).
- `openSnapshotFile` / `openRecordingFile` replay the legacy open actions with the legacy status messages, word
  for word and in order (`RMH_IRThermalCamera_ConnectToThermalCameraOrAnalysisMode`); the error string is the first
  error line. The legacy "Not An .avi File" message is unreachable (a wrong extension gives all-zero info first);
  kept for fidelity, and the test pins what the user actually sees.
- Phase 1 exit check (handover §13 Phase 1):
  - item 2, everything listed moved into `core/` without changing results: palettes (`test_palettes.cpp`, digests
    from the header), camera table (`test_cameras.cpp`), decode/metadata/calibration/LUT/per-pixel temperature
    (`test_camera_core.cpp`, `test_core_vs_reference.py`), AGC and filters (`test_image_processing.cpp`), ROI/line
    statistics, histogram, alarms, triggers, data logging (`test_live_logic.cpp`), CSV and session formats
    (`test_formats.cpp`), RAW PNG and RAW AVI (`test_snapshot.cpp`, `test_raw_recording.cpp`);
  - item 3, plain C++ types and `ILogSink` (this step); the `RMH_IRThermalCamera_…` names are the legacy functions
    themselves (ADR-007);
  - item 4 tests: palettes bit-exact, decode and temperature equal `ircam_raw.py` for pools 1–6, RAW PNG round
    trip byte-identical, session round trip;
  - verify: ctest green on Linux (gcc debug, ASan, clang ASan/UBSan + fuzz), core on Windows CI (MSVC, no `/clr`),
    legacy `windows-release-x64` green.

## Phase 2 log
### 2.1 Camera interface, backends, tools (2026-12-09, branch `port/2-camera-backend`)
- ADR-011: `libircam_camera` (`camera/`), namespace `ircam::cam` (`ircam::camera()` is the camera-table lookup).
  `ICameraBackend`; `TripleBuffer` (lock-free, stress-tested); `SyntheticP2Backend` (documented P2 layout,
  made-up scene, decoded by the core pool 4 path in tests); `ReplayBackend` (RAW .avi/.png as a camera).
- `V4l2Backend`: sysfs enumeration (index 0 node, VID:PID → camera table; tested on a fake sysfs tree), YUYV at
  the pool's documented size, mmap buffers, poll/DQBUF thread, lost frames from V4L2 sequence numbers,
  monotonic timestamps, eventfd stop. Enumeration and format listing checked on this laptop's webcam (no capture:
  that would switch the owner's webcam on). **Capture is untested until HC-1.**
- core `setupLiveCamera`: the legacy connect geometry (metadata size `round(H − W/1.33333333)`, pool offsets,
  constants, default settings).
- `ircam-doctor` (cameras, access, udev rule, autosuspend, formats, grab: fps/jitter/lost, row-193 marker, raw and
  firmware temperature) and `ircam-capture` (RAW snapshot/AVI in the legacy formats; v4l2/synthetic/replay).
  `test_tools.py`: doctor without a camera, synthetic grab, capture files decoded identically by the core and the
  Python reference, replayed recording gives the same snapshot.
- Hot-plug: kernel uevents on a `NETLINK_KOBJECT_UEVENT` socket (no libudev), `video4linux` add/remove →
  re-enumerate → `diffDevices` → Added/Removed; a stream that fails (POLLERR/HUP, DQBUF error) reports Removed.
  Parser unit-tested; the monitor test skips where netlink is unavailable. **Replug is untested until HC-1.**

### 2.2 Camera profiles (2026-12-09, branch `port/2-camera-profiles`)
- ADR-012: `core/cameras/*.json` (25 cameras, strict schema 1) built into the core; nlohmann/json v3.12.0 vendored.
  Test: every value also in the author's header agrees (pool, fps, high range, offsets via `setupLiveCamera`,
  stream sizes, NUC/range commands, controls per pool); firmware assumptions `null` until HC-3.
- `identifyCamera()`: VID:PID, then exact device name (legacy rule). V4L2 enumeration uses it with the USB product
  name; the requested format comes from the profile. THOR001 (pool 6, H264-labelled raw) now fails to open on V4L2
  with a clear message instead of asking for YUYV (it needs the camera to implement).

## Open questions for the owner
1. Tell Cyclotronic about the kcwongjoe/directshow_camera attribution? (HC-0 §5)
2. Release tag naming (default `v4.0.0-qewave.N`). Needed by Phase 8.

## Blocked
- Anything needing Qt/OpenCV/libusb/v4l2 locally (Phases 2–4 builds) until HC-0 packages are installed; CI can build meanwhile.

<!-- SPDX-License-Identifier: MIT -->
# PROGRESS — phase ledger

Read `CLAUDE.md` first. Plan: `docs/port/HANDOVER.md` §13. Update this file after every commit.

## Current
- **Phase:** release (owner's plan, 2026-12-15): the owner runs the deep test (HARDWARE_TEST_REQUEST §§0–14, which
  covers HC-2 and HC-6) while the release work goes on: Windows installer for the new app, manual / README /
  CHANGELOG / NOTICE (Phase 10 docs). Then fixes from the owner's feedback, then the tag `v4.0.0-qewave.1`.
- **Owner decided (2026-12-15):** correct physics for emissivity (ADR-045, done). Version name by default:
  `v4.0.0-qewave.1`. Optional items (Phase 5 physics, Phase 6 P2 controls, Phase 7 polish, AppImage, Phase 9) wait.
- **Deep test so far (2026-12-16):** §§1, 2, 4, 5 good; §3 the rail flickered while recording (fixed, ADR-047); §6 no alarm
  sound (fixed, ADR-048). §§7–15 to come.
- **Accuracy pass (owner, 2026-12-16: "look at everything we have and start making the changes"):** tracking (ADR-049), the
  controls' look, the picture beside the colour bar and the 3D surface upright (ADR-050); an unoptimised local release
  build found and repaired by CMake; the camera checked against a thermometer (ADR-051).
- **Release (owner, 2026-12-16: "i want the full app published now"):** `v4.0.0-qewave.1`, from a tag (port.yml, job release).
  The rest of the deep test (HARDWARE_TEST_REQUEST §§7–15) comes after it; its fixes go into `v4.0.0-qewave.2`.
- **Done 2026-12-15 (owner away):** the physical temperature model (#73), the Windows installer (#74), a 3D marker
  fix (#76), the release docs (README, CHANGELOG, manual chapter 14). Next: fixes from the deep test, then the tag.
- **Done:** parity 370 of 370; HC-0 and HC-1 passed (2026-12-09).

## Phase status

| Phase | Status | Notes |
|---|---|---|
| 0 Bootstrap | ✔ done (HC-0 passed) | see below |
| 1 Core extraction | ✔ done (PR #8) | 1.1–1.7 (skeleton, image processing, formats, live logic, RAW recordings, reference pools 5/6 + fuzzing, status messages); exit check in 1.7 |
| 2 Camera backends + replay | ✔ done (HC-1 passed) | 2.1 interface, V4L2, synthetic, replay, doctor, capture, hot-plug (PR #9); 2.2 profiles; HC-1 |
| 3 Renderer | ✔ done | palette path bit-exact on GPU, upscalers, colour bar / histogram / 2D plot models; zoom window and surface plot are rebuilt in Phase 4 |
| 4 Qt parity | ✔ done (370 of 370), HC-2 pending | owner's deep test |
| 5 Physics | in progress | radiometric model (ADR-045); per-element ε, spot size, drift, uncertainty later; HC-3 |
| 6 P2 vendor controls | — | HC-4 |
| 7 Smoothness + zoom | — | HC-5 |
| 8 Packaging | in progress | RPM, camera access, Windows installer done; AppImage later; HC-6 pending |
| 9 Extras | — | |
| 10 Replace legacy, release | in progress | first release v4.0.0-qewave.1 |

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

### 2.3 HC-0 / HC-1 (2026-12-09, branch `port/2-capture-startup`)
- HC-0 pass (packages, udev rule, `/dev/thermal-p2`, YUYV 256×386@25). The P2 declares no UVC controls and no
  extension unit. HC-1 pass on the desktop: 25.04 fps, 0 lost, marker found, room 22.8 °C, hand 30.5–31.6 °C.
- The desktop's AMD USB controllers fail the P2's SET_ADDRESS most of the time (usbmon: GET_DESCRIPTOR at address 0
  works, Address Device never completes); laptop and a Windows PC are fine. It connected at 19:59 and then worked
  perfectly. Details and open measurements in `docs/port/HC-0.md`.
- The P2 pauses 2.8 s after frame 0 of every stream but the first after plug-in; `CaptureStats` reports it as
  start-up delay and measures the rate from the second frame (unit-tested; real camera: 25.00 fps, start-up 2796 ms).

- First real P2 fixtures: `tests/fixtures/thermal-master-p2/2026-12-09-{room,hand}-hc1` (owner's OK). The Python
  reference (`check_fixtures.py`, CI) and the C++ core (`port.tools`) both match `expected.json`.

- **Desktop P2 connection fixed (21:16):** CPU-controller USB-A port (`7-2`, Raphael 1022:15b7) via a passive
  C-to-A adapter: 5/5 instant plug-ins. Chipset controller ports (1022:43f7) and anything through the hub chip in
  the owner's socket cable fail. `docs/port/HC-0.md`.

### 2.4 ircam-doctor: USB path and failed connections (2026-12-09, branch `port/2-doctor-controller`)
- `camera/usb_path`: port → PCI controller + hubs from sysfs (also for ports with no device), controller names, hints
  from HC-0 facts (AMD 600-series chipset controller, VIA 2109:2210 hub), and failed enumerations parsed from the
  kernel log. `ircam-doctor` prints each camera's USB path and "Failed USB connections this boot" (`journalctl -k`, or
  `--kernel-log FILE`). Tested on fake sysfs trees, real HC-0 log lines and the real desktop. Setup note in
  `docs/SUPPORTED-CAMERAS.md`.

### 2.5 Thermal Master P3 over libusb (2026-12-09, branch `port/2-p3-libusb`)
- ADR-013: `camera/p3_protocol` (transport-independent, byte-for-byte tests against a scripted transport: payload,
  CRC, poll sequence, retries, packet skipping, pool 5 padding) and `P3LibusbBackend` (optional, libusb via
  pkg-config; CI's Fedora job now installs libusb1-devel). `ircam-capture --backend p3`, P3 listing in
  `ircam-doctor`. **Untested on a real P3** (nobody here owns one).

### 2.6 Windows DirectShow backend (2026-12-09, branch `port/2-directshow`)
- `DirectShowBackend` wraps the legacy DirectShow layer (src/ds_*, uvc_camera; kcwongjoe/directshow_camera, MIT),
  compiled natively without /clr into `ircam_directshow_legacy` (src/ untouched; the .vcxproj still builds it).
  Device match: VID:PID from the device path, then the legacy exact friendly name. Per-pool open as
  `RMH_IRThermalCamera_OpenIRCameraDevice` (pools 1/3 raw-mode zoom 0x8004/0x8005, pools 2/4 sensor size, pool 6
  H264-labelled format + forced 98314-byte samples); frames read with getFrame(onlyGetNewFrame = true) when the grabber's per-sample callback fires (the legacy
  C++/CLI hook, replaced natively via its header guard; src/ untouched); NUC/range
  through the profile's zoom commands. Built and smoke-tested on Windows CI only; capture needs a camera on Windows.
- Gap noticed: the V4L2 backend does not yet send the pools 1/3 raw-mode zoom command (0x8004/0x8005) nor their
  NUC/range zoom commands; pools 1/3 on Linux are untested anyway. Phase 6 item.

### 3.1 Renderer: GPU palette path (2026-12-10, branch `port/3-renderer`)
- ADR-014: `render/ThermalRenderer` (Qt OpenGL 3.3): AGC'd frame as `R16UI`, palettes as 128×128 `RGBA16UI`,
  integer `texelFetch`, `renderExact` (16-bit readback) and `draw` (nearest / bilinear on the grayscale field).
- **Bit-exact to `RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData` for all 52 palettes × inversion**, on the
  owner's Radeon RX 6700 XT and on Mesa llvmpipe headless (Xvfb), which CI now uses. The display test caught a
  bilinear edge bug (neighbour taken from the clamped index), fixed.

### 3.2 Upscalers (2026-12-10, branch `port/3-upscalers`)
- Display shader: nearest, bilinear, **bicubic (Catmull-Rom)** and **Lanczos-3**, all on the 14-bit grayscale field
  before the palette (§8.2), normalised weights, result clamped to 0..16383. `renderGray` reads back the
  interpolated index for tests: every mode passes through the samples, flat areas stay flat at non-integer scales,
  bilinear/bicubic reproduce ramps (±1), Lanczos within ±20, ringing never wraps. EASU (FSR1) and the
  unsharp/focus-assist shaders follow.
- Decision (ADR-014 addendum): the live-view unsharp mask stays on the CPU. The legacy sharpening is
  `RMH_ImageProcessing_2DUnsharpMaskKernelImageSharpening` on the AGC'd 14-bit frame before the palette (already in
  `core/legacy`), so the GPU receives the sharpened frame and stays bit-exact. Focus assist is new (Phase 7), not in
  the legacy app; adaptive sharpening after upscaling (RCAS) and EASU are Phase 7 display options.

### 3.3 Colour bar model (2026-12-10, branch `port/3-colorbar-model`)
- `core/colorbar` (`ColorBarModel`): the OpenGLColorBar logic without drawing: range per mode (auto / manual /
  manual high / manual low) with wheel offsets and the max ≥ min rule, the two draggable tags (including the undrawn
  index 0 the legacy loop also tests), tag palette positions, tick/tag labels, arrow positions. GLfloat stays float.
  New `formatDotNetSingleFixed` (7 significant digits first, as .NET Framework's `Single.ToString`). D27 pinned.
  Arrow/outside-indicator visibility rules and drawing go with the Qt widget (Phase 4).

### 3.4 Histogram binning (2026-12-10, branch `port/3-histogram`)
- `core/histogram`: `RMH_OpenGL_FormatHistogramBinData{Raw,Temp,Line}` without drawing (GLfloat width/index, unsigned
  counters, double temperatures stored as float, line coordinates truncated to unsigned short, the fit scale).
  D28 pinned (uniform frame: NaN index → bin 0 on MSVC x64). Note: pool 2/4/5 temperatures need the per-frame
  environment correction (`ObjectEnvirTempCorrectionFactor`), which `setupLiveCamera` leaves at 0 as the legacy
  connect does; the live pipeline (Phase 4) computes it per frame.

### 3.5 2D plot data model (2026-12-10, branch `port/3-plot2d`)
- `core/plot2d` (`Plot2DModel`): 10 data sets × 1000 samples, render offset revealing data from the right, per-set
  max/min skipping the newest sample, the Y range one plot pass behind (legacy call order kept as separate calls),
  axes-to-pixel mapping. D29 (off-by-one index check, broken rendering-order getter) fixed in the port.

### 4.1 Live pipeline (2026-12-10, branch `port/4-live-pipeline`)
- `core/live_pipeline` (`LivePipeline`): the CPU half of `RMH_ThermalViewer_ImageProcessingSequence`: frame → thermal
  data + metadata → max/min/centre/average in the selected unit → colour-bar range per mode → raw AGC (automatic) or
  temperature AGC (manual modes, with the legacy mix of bar ends and frame extremes) → unsharp mask (on by default,
  static 3×3 kernel until the sigma changes) → formatted live/dual palettes from the tag positions. Plus
  `regenerateLookUpTable` (the legacy calibrate sequence, which sets the pool 2/4/5 environment correction) and a
  CPU lookup (`mapCpu`). D30 pinned (dual palette with range scaling off).
- Open: the pool 3 NUC map (`ImageCMOSNonUniformityMapData`) is not passed yet (nullptr, as the snapshot path);
  histogram feeding and label strings come with the window.

### 4.2 Renderer: formatted palettes and the dual box (2026-12-10, branch `port/4-renderer-dual`)
- `ThermalRenderer::setPaletteTable` (any 16384-entry table, e.g. `LivePipeline`'s formatted palette) and the dual
  box (`setDualPalette`, `setDualBox`), on the flattened pixel index as the legacy overlay routine. Bit-exact to
  `RMH_ImageProcessing_ApplyOverlayedPaletteToGrayScaleImageData` for boxes inside, wrapping past the right edge,
  running off the bottom and of zero width, with every inversion combination (Radeon and llvmpipe). D31 pinned.

### 4.3 First Qt window (2026-12-10, branch `port/4-app-skeleton`)
- `app/` (`ircam-viewer`): `LiveView` (QOpenGLWidget; camera thread → TripleBuffer → `LivePipeline` → `ThermalRenderer`;
  Max/Min/Center labels as the legacy "F3" strings) and a first `MainWindow` (source box: synthetic P2, V4L2/DirectShow
  cameras, RAW snapshot/recording files; Run/Stop on R; palette; invert). `V4l2Backend::emit` renamed (Qt macro).
- Qt Test `app.live_view`: the synthetic P2 reaches the screen with the legacy CPU colours (8-bit ±1, nearest), on the
  owner's Radeon (Wayland) and under Xvfb + llvmpipe (CI). QOpenGLWidget needs a window system, not `offscreen`.
- Next: the MainGUI layout and the rest of LiveViewStream (spots, lines, ROIs, colour bar widget, zoom window), then
  the remaining windows, per `docs/PARITY.md`.

### 4.4 MainGUI shell (2026-12-10, branch `port/4-maingui`)
- `MainWindow` rebuilt on MainGUI: left menu with the author's icons and captions (logo; Settings, Stream, 3D Surface,
  Plots, Emissivity, each with an undock button; User Guide, About?), colours (32/35 grey, black), sizes from
  MainGUI.resx, pages in a stack with working undock/re-dock, and the status box (`StatusPanel`: white/lime/yellow/red,
  cleared at 35 lines as `RMH_Winforms_RichTextBox_WriteLine`; also the core's `ILogSink`). Camera selection moved to
  the Settings page; connecting writes the legacy "Thermal Camera Is Connected And Ready." and shows the stream.
  Icons extracted reproducibly with `tools/port/resx_images.py` into `app/resources/`.
- Fixed: `LiveView` drew one pixel short on fractionally scaled displays (Qt's paintGL viewport truncates, its
  framebuffer rounds); the colour test now samples by framebuffer size and passes at 1.15 scale and under Xvfb.

### 4.5 Colour bar (2026-12-10, branch `port/4-colorbar`)
- `ColorBarWidget` draws `ColorBarModel` with the legacy layout of `RMH_OpenGL_RenderColorBar`: the 24 x 272 unit scene
  stretched over the panel, offsets that the original added after scaling kept as fixed pixels, the formatted live
  palette strip (dual palette over its left half; GL_NEAREST over 0..16384/16400, so the top 16 entries never show, as
  in the original), ticks and labels, MAX/MIN arrows in the manual modes, the Center arrow, out-of-range triangles and the
  grey movable tags. Dragging a tag and the mouse wheel drive the live pipeline's model (and so the manual AGC range).
  Docked right of the live view, 171 px as `ColorBarMainPanel`. The context menu (range modes, ticks, centre tracking)
  comes with LiveViewStream's menus.
- Fixed: the author's icons were missing from the window (resources in the static `ircam_app` library were never
  registered; `Q_INIT_RESOURCE`), now tested.

### 4.6 LiveViewTools panel (2026-12-10, branch `port/4-liveviewtools`)
- The tool panel on the stream page's left: the author's 25 icons (`app/resources/liveviewtools/`), designer
  positions and sizes, legacy tooltips, flat grey 40 buttons with a lime border while on (Run/Stop red when stopped,
  yellow after a single trigger), and the three palette boxes. Ported: Run/Stop (H), single trigger (O), sharpening (Y),
  enhanced resolution (X), fixed aspect ratio (A), units C/F/K with the legacy messages and the manual-range restart
  (`LivePipeline::readTemperatures`), live/dual/background palettes. The rest are disabled and say "(not ported yet)";
  their hotkeys are taken so they do nothing else.
- Hotkeys as `MainGUI_KeyPress` with KeyPreview (stream, 3D surface or plots open, docked or not), except that typing
  into a text field is left alone.
- Legacy defaults now apply: enhanced resolution (bilinear) and fixed aspect ratio on; the live view clears to grey 0.1.
  Invert moved to the live view's context menu ("Invert Color Palette"), where the original has it.
- Fixed: `ThermalRenderer::draw` now sets its own GL state; blending left on by the previous paint's QPainter overlay
  mixed the image with the clear colour (invisible while that was black; caught by the colour test under Xvfb).

### 4.7 Max/Min/Center tracking (2026-12-10, branch `port/4-tracking`)
- Buttons and hotkeys 1, 2, 3 draw the crosshairs at the frame's max/min positions (now in `LiveFrame`) and the frame
  centre, with "Max: … °C" labels placed by quadrant as `RMH_OpenGL_RenderCrossHairWithLabel`. Offsets and sizes added
  after scaling stay fixed pixels, as the original's 4x GL window made them. Colours are red, blue (0, 127, 255) and
  white, on a translucent grey label background. The always-on corner labels (a placeholder) are gone.
- Fixed: overlay text came out garbled. The renderer left `GL_UNPACK_ALIGNMENT` at 2 (Qt's glyph uploads assume 4) and
  its VAO, program and textures bound. It now leaves the context as it found it (tested), and the live view wraps its
  GL calls in QPainter native painting.

### Viewfinder plan 1: the shell (2026-12-10, branch `port/viewfinder-shell`)
Design approved by the owner: `docs/superpowers/specs/2026-12-10-viewfinder-ui-design.md`. Plan:
`docs/superpowers/plans/2026-12-10-viewfinder-shell.md`. Decision: ADR-016.
- `ircam-viewfinder` (Qt Quick on OpenGL):
  - the live image full-screen, drawn pixel-exact by `ThermalRenderer` in an FBO, fitted as FixedLiveViewAspectRatio;
  - lime corner brackets and a status line (camera, USB port, rolling fps, lost frames);
  - the temperature tape: the colour bar on `ColorBarModel`, with draggable tags and the wheel;
  - smooth sticky Max/Min/Center crosshairs (sub-pixel, spring, 0.1 °C stickiness, "exact tracking (original)");
  - springy toasts for status messages;
  - the slide-out rail (left edge or Tab, auto-hide 3 s) with the six screens and all 25 tools (drawn icons, legacy
    tooltips, dimmed until ported) and the palette boxes;
  - the Settings screen (connect, refresh, open RAW, status history, tracking option);
  - hotkeys as MainGUI_KeyPress.
- Shared UI-neutral C++ that the Widgets app now uses too: `LiveSession` (with a lost-camera watchdog and the legacy
  "Connection To The Thermal Camera Was Lost!"), `StatusLog`, `SourceCatalog`, `ToolController`.
  `LivePipeline::temperatureAt` and `ircam::subPixelExtreme` are in the core.
- Fixed on the way: opening a RAW file failed in the Widgets app (a replayed file names no camera; the P2 entry is
  used until plan 3 reads it from the file).
- Parity map: `app/parity-map.json` covers all 370 legacy handler wirings, 16 ported, checked in CI.
- Fonts bundled (OFL): Big Shoulders Display, Martian Mono. Next: plan 2 (spots, lines, ROIs, cursor, dual box, zoom,
  rotation).

### Viewfinder plan 2: measurements (2026-12-11, branch `port/viewfinder-measurements`)
Plan: `docs/superpowers/plans/2026-12-11-viewfinder-measurements.md`. Zoom/split view and rotation moved to plan 2b.
- Core: `ircam::spotTemperature` and `ircam::roiStatistics` (`measurements.h`); spot reads clamp to the image (D32).
- `MeasurementModel` (UI-neutral): spots TM1-TM10, lines 1-5, ROIs 1-10 with the original's limits and warnings,
  start positions, minimum ROI size, the selected colour, labels in the
  selected unit, the cursor temperature, label background and colours.
- Tools 4, 5, 7, 8 and 9 (add spot / line / ROI, cursor, dual palette) through `ToolController`, with the legacy
  borders (magenta at the limit) and hotkeys; the dual-palette box in `LiveSession` and the renderer.
- Viewfinder: draggable spots, lines (ends and body) and ROIs (body, edges and corners), Max/Min marks, the cursor
  label "Temp: …: X: … Y: …" (on the image only) and the dual box; elements sit above the temperature tape and their
  labels stay on screen. Within a kind the last grabbed is on top (ADR-017).
- ROI readings round the box's edges like the drawn box (`RMH_Math_Round`), so the pixels read are the pixels outlined.
- A camera of another frame size re-clamps every element and the dual box (`LiveSession::frameSizeChanged`).
- The live view's right-click menu with the original's captions: palette inversion, delete one/all, Delete All, label
  background, element/crosshair/label colours, "Change Drawing Order" (ROI boxes in front by default, as the original).
- Parity map: 70 of 370 wirings ported.

### Viewfinder plan 2b: zoom and rotation (2026-12-11, branch `port/viewfinder-zoom-rotation`)
Plan: `docs/superpowers/plans/2026-12-11-viewfinder-zoom-rotation.md`. Decision: ADR-018 (approved by the owner).
- `ThermalRenderer::setView`: a quarter-turn rotation (the legacy LiveViewRotationDegrees) and a source window; the
  bit-exact path is unchanged.
- Rotation: CW/CCW as the original, R, the context menu, and the mouse wheel when enabled. Spots, lines, ROIs, the
  dual box, the cursor and the trackers turn with the image and keep reading the same pixels; tracker labels remap
  their quadrant.
- Split view: the "Zoom" box (aspect locked) on the live view and the zoom window beside it (interpolated, rotated
  with the view, the region's Max/Min marked), a draggable border, 385 / 200 px minimums.
- Parity map: 75 of 370 wirings ported.

### Viewfinder polish (2026-12-12, branch `port/viewfinder-touchups`)
Design: `docs/superpowers/specs/2026-12-12-tracking-clarity-design.md` (approved by the owner; Part A). Plan:
`docs/superpowers/plans/2026-12-12-viewfinder-polish.md`. Decision: ADR-019.
- The zoom window's Max/Min glide like the main trackers (sticky, sub-pixel, spring); right-click "Show Max/Min".
- Roomy MAX/MIN tags on the temperature tape; tracker labels stay clear of the tape.
- A distinct colour per spot (TM1 lime, TM2 magenta, …) with a highlight ring; "Classic Spot Colors" restores the
  original's.
- Undo / redo (Ctrl+Z, Ctrl+Shift+Z, Ctrl+Y) for spots, lines, ROIs, the palette and zoom boxes and colours.
- "Fit" / "Linked": the zoom box takes the palette box's exact area and follows it (fixed 2026-12-12: it was a
  wider 4:3 box around it); the zoom window shows that area unstretched.
- Next: Part C (a clearer image), then Part B (smart tracking).

### Clear view (2026-12-12, branch `port/clear-view`)
Design: the same document, Part C. Plan: `docs/superpowers/plans/2026-12-12-clear-view.md`. Decision: ADR-020.
- `ircam::ClearView` cleans the display field before sharpening; on by default in the viewfinder (Settings →
  "Clear view"); hold B to see the original processing.
- Contrast "Balanced" (plateau equalisation) in the automatic range mode, with a relabelled tape.
- Owner check pending: `HARDWARE_TEST_REQUEST.md` (visual, ≈ 10 min).

### Smart tracking (2026-12-12, branch `port/smart-tracking`)
Design: the same document, Part B. Plan: `docs/superpowers/plans/2026-12-12-smart-tracking.md`. Decision: ADR-021.
- `ircam::WarmDetector` / `WarmTracker` (core) and `TrackingModel` (app).
- TRACK / MOVE in the rail, G, presets and sensitivity (panel header and Settings → SMART TRACKING), Custom
  remembered.
- Up to ten zoomed tiles in a right-hand panel (one or two columns), outlines and links in each tile's colour;
  left-click pins, right-click dismisses.
- Owner check: the tracking section of `HARDWARE_TEST_REQUEST.md`.

### Tracking lock and display defaults (2026-12-12, branch `port/tracking-lock`)
Design: `docs/superpowers/specs/2026-12-12-tracking-lock-design.md`. Plan:
`docs/superpowers/plans/2026-12-12-tracking-lock.md`. Decision: ADR-022.

This round answers the owner's first camera check.
- **Display:**
  - Clear view is off by default. Its switch stays in Settings.
  - Balanced contrast is removed.
- **Whole objects:** a close person is one object, clothes included. The room is the 30th percentile of the frame,
  oversized regions and regions along the frame's edges are split, and nearby regions merge. A new preset, Any, is
  the default.
- **Steadier tracks:** a track needs 3 frames before it shows, pieces are absorbed, a growing box keeps its track,
  and boxes move smoothly.
- **HOTTEST · ALL · MOVING:**
  - The tracking panel replaces MOVE, so the rail keeps only TRACK.
  - Hottest locks one target until it leaves; the other targets get LOCK chips.
- **`ircam-tracking-bench`:** runs tracking over a RAW recording.
  - On the HC-1 recording, the close person is one object in every frame they're in view.
  - It takes about 0.4 ms per frame.
- **Owner check:** `HARDWARE_TEST_REQUEST.md`.

### Snapshots, temperature files and recording (2026-12-12, branch `port/captures`)
Design: `docs/superpowers/specs/2026-12-12-captures-design.md`. Plan: `docs/superpowers/plans/2026-12-12-captures.md`.
Decision: ADR-023. Also merged before it: the Fit fix (PR #42: the zoom box takes the palette box's exact area).
- **Snapshot (S):**
  - `SnapShot_*.png`, the live view panel, with the colour bar by default;
  - a RAW snapshot `SnapShotRAW_*.png` by default, which opens for analysis.
- **Save temperatures:** `FrameTempData_*.txt`, every pixel in the selected unit, with the chosen separator.
- **Recording:**
  - `Recording_*.avi` (MJPG). Clean: the thermal picture, as the original. As seen: the live screen with markers and
    boxes.
  - `RAWRecording_*.avi` by default.
  - Frame rate 1–25; a REC dot and the elapsed time while recording.
- **Screen recorder (V):** Spectacle, Kooha or OBS on Linux, or the original's Windows apps.
- **Settings → CAPTURES:**
  - folders (default: the Desktop);
  - colour bar;
  - RAW snapshot and RAW recording;
  - frame rate;
  - recorded view;
  - separator;
  - screen recorder.
- **Next:** the Captures screen (play back and analyse recordings, VideoPlayBackTools).

### Playback and the Captures screen (2026-12-13, branch `port/playback`)
Design: `docs/superpowers/specs/2026-12-13-playback-design.md`. Plan: `docs/superpowers/plans/2026-12-13-playback.md`.
Decision: ADR-024.
- **A RAW recording opens paused on frame 0.** The playback bar offers:
  - step back, Play / Stop, step forward and the frame slider;
  - the frame, and elapsed / remaining time;
  - ⓘ for the recording's settings, and PIN (keep it shown).
- **The Captures screen:**
  - lists everything saved, newest first;
  - ANALYSE opens a RAW snapshot or recording live;
  - OPEN uses the desktop's app; FOLDER shows the file in its folder.
- **Next:** the Settings sections still pending (camera configuration, calibration, alarms, triggers, logging,
  sessions), then Plots, Emissivity, Statistics and the dialogs, then 3D Surface.

### Alarms, periodic triggers and data logging (2026-12-13, branch `port/alarms-logging`)
Design: `docs/superpowers/specs/2026-12-13-alarms-logging-design.md`. Plan:
`docs/superpowers/plans/2026-12-13-alarms-logging.md`. Decision: ADR-025.
- **Settings → TEMPERATURE ALARMS:**
  - five alarms, each with a source, a type (Above, Below, Window), low and high thresholds, an action, a status and
    RESET;
  - sound;
  - run the actions every n seconds.
- **Settings → PERIODIC TRIGGERS:** five events, each with a function, an interval and "disable after"; P starts the
  timer.
- **Settings → DATA LOGGING:** folder, interval, duration, separator, ten data sets, and Start (M) / Stop (N).
- **The live screen:** a red ALARM chip and a LOG time chip in the status pill.
- **Next:** the Plots screen (the live 2D plot of the logged data sets), Emissivity, Statistics and the dialogs; the
  camera configuration and calibration (with HC-4).

### Plots screen (2026-12-13, branch `port/plots`)
Design: `docs/superpowers/specs/2026-12-13-plots-design.md`. Plan: `docs/superpowers/plans/2026-12-13-plots.md`.
Decision: ADR-026.
- **Rail → PLOTS:** the original's live 2D temperature plot of the ticked data sets, with its legend, cursor readout
  (left click), logging label and context menu (X / Y ticks, box, grid, Clear Plot Data, Start / Stop logging).
- **POP OUT:** the plot in its own window ("Temperature Measurements Plot"), fed while either is shown.
- **Settings → DATA SETS AND LOGGING:** each set's colour and line width.
- **Next:** Emissivity, Statistics and the dialogs; session presets; the camera configuration and calibration (with
  HC-4); 3D Surface.

### Camera configuration and the Emissivity table (2026-12-13, branch `port/camera-config`)
Design: `docs/superpowers/specs/2026-12-13-camera-config-design.md`. Plan:
`docs/superpowers/plans/2026-12-13-camera-config.md`. Decision: ADR-027; defect D35.
- **Settings → THERMAL CAMERA CONFIGURATION:** temperature correction, ambient and reflected temperature, humidity,
  emissivity, distance; READ / SET / RECOVER DEFAULTS; enabled while a camera is connected.
- **Rail → EMISSIVITY:** the original's 77-material table; a double click (or Enter) loads and applies a material;
  search; POP OUT.
- **Next:** Statistics and the dialogs; session presets; calibration (with HC-4); 3D Surface.

### Live View Statistics (2026-12-13, branch `port/statistics`)
Design: `docs/superpowers/specs/2026-12-13-statistics-design.md`. Plan: `docs/superpowers/plans/2026-12-13-statistics.md`.
Decision: ADR-028; defect D36.
- **The Statistics tool** opens the original's window: camera name, resolution, calibration values, frame rate,
  captured frames, span, average, range usage, drift, drift error, max / min peaks (click to reset), "Always In Front".
- **Next:** the dialogs (colour bar range, input value, pop-up); session presets; calibration (with HC-4); 3D Surface.

### Colour bar menu, sharpening options and the tools panel (2026-12-14, branch `port/colorbar-menu`)
Design: `docs/superpowers/specs/2026-12-14-colorbar-menu-design.md`. Plan:
`docs/superpowers/plans/2026-12-14-colorbar-menu.md`. Decision: ADR-029.
- **Right click on the temperature tape:** the original's colour bar menu — range mode (Auto, Manual, Manual High,
  Manual Low), full palette adjustment, ticks, Set ColorBar Temp Range (dialog), wheel step, centre track, live / dual
  palette range.
- **Live view menu:** Undock / Toggle Tools Panel, Toggle ColorBar Visibility, the sharpening deviation and strength
  (dialog), Edge Focus Assist Mode.
- **Next:** the histogram; session presets; calibration (with HC-4); 3D Surface.

### Live view histogram (2026-12-14, branch `port/histogram`)
Design: `docs/superpowers/specs/2026-12-14-histogram-design.md`. Plan: `docs/superpowers/plans/2026-12-14-histogram.md`.
Decision: ADR-030.
- **The histogram tool (hotkey 6)** shows the original's histogram panel beside the colour bar; right click: source
  (lines, ROIs, zoom window, live view), number of bins, ranged / full palette, live / dual palette.
- **Next:** session presets; calibration (with HC-4); 3D Surface; the remaining window and docking items.

### 3D Surface (2026-12-14, branch `port/surface`)
Design: `docs/superpowers/specs/2026-12-14-surface-design.md`. Plan: `docs/superpowers/plans/2026-12-14-surface.md`.
Decision: ADR-031; defects D38–D40.
- **Rail → 3D SURFACE:** the original's surface plot of the live image over its temperatures: left drag rotates,
  middle drag moves, right drag turns, the wheel zooms; right click: polygon mode, point / line size, reset view,
  save snapshot, Z height scale; POP OUT.
- **Next:** session presets; calibration (with HC-4); the remaining window, welcome and user-guide items.

### Last session settings (2026-12-14, branch `port/session`)
Design: `docs/superpowers/specs/2026-12-14-session-design.md`. Plan: `docs/superpowers/plans/2026-12-14-session.md`.
Decision: ADR-032.
- **Remembered across restarts:** the live and dual palettes, fixed aspect, enhanced resolution, full palette range
  adjustment, the label background and every measurement colour (with the original's start-up messages).
- **Next:** the welcome, about and user-guide windows; calibration (with HC-4).

### About, user guide, splash, driver notice (2026-12-14, branch `port/about`)
Design: `docs/superpowers/specs/2026-12-14-about-design.md`. Plan: `docs/superpowers/plans/2026-12-14-about.md`.
Decision: ADR-033.
- **Rail → ABOUT:** the author's picture, website and Discord links, USER GUIDE (the manual PDF from the program
  folder, built from `docs/manual` by `scripts/build-manual.py`; without it, the online address).
- **The splash** shows for 3 s at start. **The driver notice** opens before Connect on Windows ("Dont Show This
  Message Again" remembered, and imported from the Windows session file).
- Parity map: 340 of 370 wirings ported.
- **Next:** the camera window's remaining items (connect/disconnect wirings, calibration with HC-4); the window and
  docking items.

### Calibration, temperature range, disconnect (2026-12-14, branch `port/calibration`)
Design: `docs/superpowers/specs/2026-12-14-calibration-design.md`. Plan: `docs/superpowers/plans/2026-12-14-calibration.md`.
Decision: ADR-034.
- **Q / T** (Calibrate, Temperature Range) work as the original: on the P2 they say the function is not supported
  (the original's own message); other cameras send their commands where the backend has them (DirectShow UVC zoom,
  the P3's vendor commands), and a camera with the high range is put in the low range at connect, as the original.
  **None of this is hardware-verified** (no such camera here): open item for HC-4.
- **Settings:** DISCONNECT (choosing another source disconnects too); THERMAL CAMERA CALIBRATION: automatic shutter
  calibration with its period, drift-based calibration with its set point, READ INTERNAL CAMERA TEMPERATURES.
- The Thermal Sensor Drift source of plots, logging and alarms now has a value.
- Parity map: 353 of 370 wirings ported.
- **Next:** Ultra Resolution; the window/undock and form-event items.

### Ultra Resolution (2026-12-14, branch `port/ultra-res`)
Design: `docs/superpowers/specs/2026-12-14-ultra-resolution-design.md`. Plan: `docs/superpowers/plans/2026-12-14-ultra-resolution.md`.
Decision: ADR-035.
- **U / the Ultra Resolution tool** (on by default, as the original): the live view and the zoom window show the
  original's 2x interpolated image; recordings are 2x; remembered across restarts. Every live-view tool is ported.
- Parity map: 354 of 370 wirings ported.
- **Next:** the remaining window/undock and form-event items.

### Pop-outs; parity complete (2026-12-14, branch `port/undock`)
Design: `docs/superpowers/specs/2026-12-14-undock-design.md`. Plan: `docs/superpowers/plans/2026-12-14-undock.md`.
Decision: ADR-036.
- **POP OUT** on the rail's LIVE and SETTINGS rows: the live view or the camera settings in a window of their own
  (hotkeys and snapshots work there); DOCK or closing the window brings them back.
- The start-up hint line and saving the session when the main window closes, as the original.
- **Parity map: 370 of 370 wirings ported.** Every button, menu, hotkey and handler of the original has its place.
- **Next:** hardware checkpoints (HARDWARE_TEST_REQUEST §§6–12), the deferred minors, packaging (Phase 8).

### Laptop install and polish (2026-12-14, PRs #56–#60)
- **The owner installed and ran the viewer on the laptop** (`scripts/install-linux.sh`, docs/LINUX.md): the P2 at
  25 FPS, no lost frames. Their report led to: tracking links that start on the target with numbered outlines and a
  panel clear of the window's edge (#59); the installer's build output kept in `build/install-linux.log` (#60).
- Polish (#60): POP OUT raises an open pop-out; Tab in the live pop-out; calibration borders cleared on disconnect
  and a stale wait never ends a new camera's operation; one "not supported" per connection for the automatic
  calibrations; no camera line when a file is closed; the drift set point's 3 decimals; one Ultra Resolution image
  per frame for all views; recordings keep the size they started with.
- **Next:** the owner's answer on the 3D view (what it is for: heights in °C, a fixed range, hover read-out, smooth
  surface, export); HARDWARE_TEST_REQUEST on the laptop.

### Tracking aim, Smooth Surface, Point Mode (2026-12-15, branch `port/tracking-aim`)
- Owner (laptop screenshots): tracking pointed at irrelevant parts and the tile barely zoomed; "make it better".
  Each target now has a hot core (the hottest connected part with the most heat, a face rather than a shoulder); the
  dot, link and tile aim at it and the tile always zooms at least 3x. ADR-037.
- 3D: **Smooth Surface** (on by default; off = the original's quads): blended colours, smoothed heights, lighting.
  Point Mode draws real points sized for HiDPI (it drew nothing on the laptop) - to check on the laptop.
- Later options told to the owner: a trained person/animal detector (licence and size questions), heights in °C with
  a scale, a fixed height range, hover read-out.

### 3D read-out and height range (2026-12-15, branch `port/surface-readout`)
- The 3D view shows the temperature under the mouse (depth-buffer pick, ADR-038), a HEIGHT legend (top, middle,
  bottom temperatures) and **Hold Height Range** with editable low / high; DecimalSpin is its own file now.
- Max / min markers on the 3D surface (ADR-039), pinned to the edge with an arrow when off the view.
- Fixes from earlier reviews (#63): a stale Ultra image after a stopped compare, the detector's marks at the int
  limit, a tracking-tile binding loop, the installer log kept by CI.
- Steady Surface (ADR-040): heights averaged over recent frames, off by default.
- Save Surface As STL (ADR-041): a closed solid of the shown surface in the snapshot folder.
- A seek in a recording starts Steady Surface's average over (LiveSession::jumped).

### Tracking halos (2026-12-15, branch `port/tracking-halo`)
- The owner's recording showed a faint warm band beside the arm tracked as a second target; a much less warm object
  right beside a warmer one is now its halo, not a target (ADR-042).

### Phase 8 step 1: the RPM (2026-12-15, branch `port/8-rpm`)
- `packaging/linux/openrmh-ircam.spec`, `build-rpm.sh`, AppStream metainfo; rpmlint 0 errors 0 warnings; installed in
  a clean fedora:42 and started; CI job `rpm` (artifact). COPR steps for the owner in docs/LINUX.md (ADR-043).
- **Next:** AppImage; first-run camera-permission check; HC-6 (the owner installs the RPM on the laptop).
### Phase 8 step 2: camera access (2026-12-15, branch `port/8-camera-access`)
- A connect refused for lack of permission shows a notice with FIX CAMERA ACCESS (pkexec installs the built-in udev
  rule; ADR-044).

- **HARDWARE CHECKPOINT HC-6 ready** (HARDWARE_TEST_REQUEST §14): the owner installs the RPM on the laptop.

## Open questions for the owner
1. Tell Cyclotronic about the kcwongjoe/directshow_camera attribution? (HC-0 §5)
2. Release tag naming (default `v4.0.0-qewave.N`). Needed by Phase 8.
3. ~~Emissivity on the P2~~ **Decided 2026-12-15: the physics** (ADR-045). The physical model is the default; the
   original's formula is a switch. HARDWARE_TEST_REQUEST §8 checks it against a thermometer.

## Blocked
- Anything needing Qt/OpenCV/libusb/v4l2 locally (Phases 2–4 builds) until HC-0 packages are installed; CI can build meanwhile.

### Phase 5 step 1: the physical temperature model (2026-12-15, branch `port/5-radiometric`)
- The owner chose correct physics. Pools 2/4/5 (the P2): emissivity, reflected and air temperature, humidity and
  distance in the radiance domain (Planck over 8-14 µm, the FLIR atmosphere, the distance in tenths of a metre);
  every reading goes through `ircam::pixelTemperature` and friends. Default on; Settings has the switch for the
  original's formula. D1, D2, D10 fixed in that model. ADR-045. A Python reference cross-checks the C++ (2 mK).
- HARDWARE_TEST_REQUEST §8 is now the physics check (black tape on a mug with a thermometer).

### Phase 8 step 3: the Windows installer (2026-12-15, branch `port/8-windows-installer`)
- `packaging/windows/`: stage.ps1 (windeployqt), openrmh-ircam.iss (Inno Setup, next to the original's installer),
  the icon, Qt's licence texts. CI builds the installer and checks the staged program starts. ADR-046.
- HARDWARE_TEST_REQUEST §15: the owner installs it on the Windows PC.

### Release docs (2026-12-15, branch `port/10-release-docs`)
- README (the cross-platform edition first), CHANGELOG `v4.0.0-qewave.1 - unreleased`, manual chapter 14
  (installing, the layout, the physical temperature model, the new features). The test sheet is now the deep test.
- Also merged: a 3D max/min marker whose point is behind the eye pins to the edge (#76).
- Deferred: RAW files store the distance in whole metres (a tenths field could be appended after the metadata end
  marker); the FLIR transmission at extreme settings; AppImage; Phase 5 steps 2+ (per-element emissivity, spot size,
  drift, uncertainty); Phase 6, 7, 9 (optional, owner's choice).


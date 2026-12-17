<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 qewave and contributors -->
# Decision log (ADR-lite)

Newest at the bottom. Each entry: context, decision, consequences. Reversible engineering choices are made by the
implementer and logged here; anything only the owner can decide is listed as an open question in `PROGRESS.md`.

## ADR-001 — Keep the author's native C++, swap only the platform layers (2026-12-08)
**Context.** The legacy app is one C++/CLI executable (`/clr`) with WinForms UI on .NET Framework 4.7.2, WGL OpenGL,
DirectShow capture. Mono cannot run mixed-mode C++/CLI; Wine is fragile with USB video. The owner wants to build on
Rune Mark Hansen's code, not a rewrite.
**Decision.** Extract the author's maths, palettes, LUTs, analysis and file formats into `core/` (pure C++20, no OS
headers, no `/clr`), keeping his names. New layers: `camera/` (`ICameraBackend`; V4L2/UVC-XU/libusb on Linux,
wrapped DirectShow + WinUSB on Windows, Replay/Synthetic), `render/` (OpenGL 3.3 core shaders), `app/` (Qt 6 Widgets +
`QOpenGLWidget`). CMake + Ninja with presets. Legacy `src/` + `.vcxproj` keep building in CI until Phase 10.
**Why Qt 6.** Native on Fedora (Wayland/X11) and Windows; docking, dialogs, context menus map 1:1 to WinForms; LGPL OK
with dynamic linking. Dear ImGui considered and rejected for a 17-window desktop app.
**Consequences.** Two UIs coexist until parity; the core must stay buildable by MSVC without `/clr`.

## ADR-002 — Bootstrap tooling without root (2026-12-08)
**Context.** cmake, ninja, Qt, OpenCV and libusb are not installed; installing needs `sudo dnf` (owner action, HC-0).
**Decision.** Install cmake and ninja from PyPI into `/home/qewave/Projects/thermal/.venv-tools` (outside the repo) so
the dependency-free core (Phase 1) can be built and tested immediately. Everything that needs Qt/OpenCV/libusb waits for
HC-0 or builds in CI.
**Consequences.** The core must not depend on OpenCV or Qt — which ADR-001 requires anyway.

## ADR-003 — Unit test framework: doctest, vendored (2026-12-08)
**Context.** Handover §11 allows Catch2 or GoogleTest. Neither is installed; network fetches in CMake make builds
non-hermetic.
**Decision.** Vendor the single-header **doctest** (MIT) in `third_party/doctest/`. Same `TEST_CASE`/`CHECK` style as
Catch2, compiles fast, works offline, on MSVC and in the Fedora container. Tests only; never shipped.
**Consequences.** Switching to Catch2 later is a mechanical rename if ever wanted.

## ADR-004 — Disable pushes to `upstream` in the local clone (2026-12-08)
**Decision.** `git remote set-url --push upstream DISABLED-never-push-upstream`, so ground rule 3 is enforced by git,
not memory. Fetching from upstream still works.

## ADR-005 — Compile the author's pure-C++ resource headers verbatim (2026-12-08)
**Context.** Palettes (10k lines of tables), the camera table, emissivity table and other `*_Resources.h` headers in
`src/` are plain ISO C++. Copying or regenerating them creates a second source of truth that can drift.
**Decision.** CMake copies an **allow-list** of these headers (`cmake/IrcamLegacyResources.cmake`) into a private
SYSTEM include directory; the core compiles them as-is, each in one translation unit. The handover's "generate
`core/palettes/*.inc` from the header" goal (header = source of truth) is met without a generated copy. Bit-exactness is
still proven independently: `tests/port/palette_digests.py` parses the header *text* and its SHA-256 per palette must
equal what the compiled core serves (`tests/core/test_palettes.cpp`).
**Consequences.** At Phase 10, when `src/` becomes `legacy/`, the allow-list path changes; nothing else.

## ADR-006 — PNG I/O via vendored stb_image / stb_image_write (2026-12-08)
**Context.** RAW snapshots are PNGs. zlib/libpng exist on Fedora but not on the Windows CI runner without vcpkg.
**Decision.** Vendor `stb_image.h` v2.34 and `stb_image_write.h` v1.19 (public domain / MIT, pinned commit in
`third_party/stb/COMMIT`), PNG only, memory I/O only. The 8-bit-RGB-only rule of the legacy WIC loader is enforced by
parsing IHDR before decoding. Round trip is pixel-exact; the compressed bytes differ from GDI+'s, which no reader uses.
**Consequences.** File loaders get fuzzed (handover §11) since stb is a parser of untrusted input.

## ADR-007 — The author's routines keep their global names in `core/legacy/` (2026-12-08)
**Context.** The owner wants Rune Mark Hansen's code, not a rewrite. Handover §1.1: keep `RMH_` names and
`Module_Action` functions.
**Decision.** Portable routines are moved **verbatim** into `core/legacy/RMH_*_Core.{h,cpp}` with the same names and
signatures, extracted by line range so no transcription errors creep in. Only mechanical edits are allowed (drop
`register`; a global becomes a parameter; a WinForms call moves to the caller), each listed in the file header. New,
idiomatic API lives in `namespace ircam` (`core/include/ircam/`) and calls them. Physics fixes go in new code, never by
editing the legacy routines, so `legacy` stays available for A/B comparison.
**Consequences.** The legacy app and the core define the same symbols; they are never linked together (the legacy app
is retired at Phase 10).

## ADR-008 — Two implementations must agree (2026-12-08)
**Decision.** Every decode/temperature change is checked against upstream's independent Python decoder
(`tests/tools/ircam_raw.py`) through `tools/ircam-raw summary`, which prints the same JSON as `decode_snapshot()`.
`tests/port/test_core_vs_reference.py` compares every field (doubles to 1e-11 relative). A mutation check confirmed the
comparison detects a difference.

## ADR-009 — Text formats are locale-independent and reproduce .NET Framework output (2026-12-08)
**Context.** The legacy app writes numbers three ways: `ToString("F5")` (.NET Framework 4.7.2, current culture) in the
CSV logs, `std::ostringstream << std::fixed` in the session file, and `True`/`False` from `Boolean::ToString`. It reads
them back with `std::stoi`/`std::stof`. A Qt app calls `setlocale(LC_ALL, "")`, which changes `printf`/`strtod`.
**Decision.** `ircam/text_format.h` formats and parses with `std::to_chars`/`std::from_chars` only. `formatDotNetFixed`
transcribes .NET Framework's algorithm (15 significant digits, then `RoundNumber` half away from zero on the decimal
string, no negative zero) with an invariant '.' separator, which also fixes D18. The legacy reader's quirks are kept
(an unterminated last line is dropped; "True" is the only true) and a trailing CR is removed so Windows files load on
Linux. Files are written in text mode, as before, so Windows still gets CRLF.
**Consequences.** A session or CSV written by either app reads in the other. Session loading keeps the legacy partial
application: fields before an unreadable line are applied (`SessionLoadResult::session`), the app reports the error.

## ADR-010 — RAW recordings use a native RIFF/AVI reader/writer, not OpenCV (2026-12-08)
**Context.** The legacy app records and plays RAW recordings through OpenCV's `VideoWriter`/`VideoCapture` (FFmpeg back
end, FOURCC `RGBA`). The bytes are uncompressed: no codec is involved. Linking OpenCV + FFmpeg on Linux only for this
would add a large LGPL dependency stack (handover §1.2 allows LGPL only as dynamic libraries) and a second source of
behaviour (Fedora's FFmpeg differs from the one the Windows app bundles).
**Decision.** `core/avi` reads AVI 1.0 and OpenDML by walking chunks (no index needed; a truncated file keeps its
complete frames) and writes FFmpeg's layout, with the same header values and OpenDML switch at 1 GiB. `core/raw_recording`
adds the legacy semantics: OpenCV's even-size rounding, R,G,B = buffer bytes, alpha 255, the legacy file checks and
status codes. Compatibility is proven, not assumed: CI writes with OpenCV 4.9.0 (pip), with Fedora's OpenCV, and with
the Windows app's own `opencv_world490.dll` + `opencv_videoio_ffmpeg490_64.dll` making the legacy calls; it reads each
file with the core reader, reads core-written files the legacy way, and checks every byte, including >1 GiB files.
**Consequences.** No OpenCV in the port. The processed MJPG recording (AN-04) needs an encoder; it is decided in Phase 4.

## ADR-011 — Camera backends deliver untouched camera bytes; consumers take the newest frame (2026-12-09)
**Context.** Handover §7 and §13 Phase 2: one `ICameraBackend` for V4L2, DirectShow/WinUSB, libusb vendor
controls, replay and a synthetic P2; capture must never block on processing, and the radiometric stream must not
pass through any converter.
**Decision.** `camera/` (`libircam_camera`, links `libircam_core`). `ICameraBackend` enumerates `DeviceInfo`
(backend, id, name, node, VID:PID, matching legacy camera indices), opens one device, and on `start()` calls a
`FrameCallback` on its own capture thread with a `Frame`: the camera's bytes exactly as delivered (YUYV for the P2;
the legacy frame-buffer layout), the format, a sequence number counting the camera's frames, a monotonic timestamp
and the number of frames lost before it. Controls (`calibrate`, `setRange`, `readConfig`, `writeConfig`) return
`ControlResult::NotSupported` unless a backend implements them, never a fake success. Hot-plug events go to an
optional callback. Consumers hand frames across threads with `TripleBuffer<T>` (lock-free, single producer, single
consumer, the reader always gets the newest complete frame, the writer never waits). Synthetic and replay backends
use the same interface, so every consumer is testable without a camera; the synthetic P2 follows the documented
frame layout (handover §2.3) and is never presented as a measurement.
**Consequences.** Decoding stays in the core and is the same for live, replayed and synthetic frames. Frame drops
are visible to the consumer (`lost`), as the §7 dropped-frame counter needs.

## ADR-012 — Camera profiles are JSON in `core/cameras/`, built in, checked against the author's header (2026-12-09)
**Context.** Handover §13 Phase 2 item 3: profiles in `core/cameras/*.json` (pool, geometry, offsets, fps,
supports-range, supports-nuc, firmware radiometric assumptions); identity by VID:PID first, then name. The author's
resource header already defines most of these values and stays the source of truth for the legacy code paths.
**Decision.** One strict schema-1 JSON file per live camera (25), embedded into `libircam_core` at configure time
(`core/cmake_profiles.cmake`, raw string literals), parsed with vendored nlohmann/json v3.12.0 (MIT, header only;
later phases need JSON for fixture metadata and calibration profiles too). Unknown keys and inconsistent
combinations are errors. `tests/core/test_camera_profile.cpp` requires every value the header also defines (pool,
frame rate, high-range flag, pixel offsets via `setupLiveCamera`, stream sizes, NUC/range commands, which pools have
which controls) to agree with it. Firmware assumptions are `null` until measured (HC-3). `identifyCamera()` tries
`camerasForUsbId` first, then the exact device name as the legacy app compares DirectShow friendly names. The V4L2
backend takes its requested format from the profile.
**Consequences.** Adding a camera is a header entry (legacy) plus a profile, and the test fails until both agree.
A profile cannot change legacy behaviour on its own: pool 4 records "no range/NUC control", as the legacy routines
do (D3), until Phase 6 implements P2 vendor controls and updates both.

## ADR-013 — P3 protocol split from its transport; libusb backend optional; pool 5 padding in the consumer (2026-12-09)
**Context.** Handover Phase 2 item 2: port the Thermal Master P3 (pool 5) protocol to libusb on Linux, keep WinUSB on
Windows. Nobody on the project owns a P3, so the port cannot be checked on hardware.
**Decision.** `camera/p3_protocol` holds the protocol (payload, CRC16/XMODEM, command/poll sequence, start-stream with
unlock and retries, shutter, range, frame reads) against a small `Transport` interface; every transfer, length,
timeout and retry follows upstream `src/p3_winusb_camera.cpp`, and a scripted fake transport tests them byte for
byte. `P3LibusbBackend` (Linux) implements the transport with libusb, linked as a shared library through pkg-config
and left out when libusb-1.0 is missing. Following ADR-011 it delivers the camera's 197632 bytes untouched; the
legacy getFrame's 12 repeated bytes for pool 5 are added by the consumer (`p3::appendPool5Padding`, used by
`ircam-capture`), so the pool 5 decode reads what the legacy app read.
**Consequences.** P3 support on Linux is untested on hardware until someone with a P3 runs `ircam-doctor` /
`ircam-capture --backend p3`. Windows keeps the upstream WinUSB code until the Windows backend wraps it.

## ADR-014 — Renderer: Qt OpenGL 3.3, AGC on the CPU, palettes as integer textures (2026-12-10)
**Context.** Handover §7 and Phase 3: GPU palette mapping bit-exact to the CPU path (readback within ±0 LSB at 16
bits, nearest sampling), upscaling of the grayscale field before the palette (§8), golden-image tests offscreen.
The legacy linear AGC (`RMH_ImageProcessing_LinearAutomaticGainControlRaw`) computes in double and truncates;
GLSL 3.3 has no double, so a float shader could round some pixels differently.
**Decision.** `render/` (`libircam_render`, built only when Qt 6 Gui/OpenGL is found) uses Qt's
`QOpenGLFunctions_3_3_Core`. The AGC stays on the CPU (it is 49152 multiply-adds per frame). The AGC'd 14-bit frame
is a `GL_R16UI` texture, each palette a 128×128 `GL_RGBA16UI` texture (16384 entries; GL 3.3 only guarantees 1024-wide
textures), looked up with `texelFetch`, so the lookup is integer-exact; inversion is `16383 − value` as in
`RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData`, and values above 16383 are clamped where the legacy code
would read past its table. `renderExact` draws into a `GL_RGBA16UI` framebuffer and reads it back for verification;
`draw` writes normalised colour for display, nearest or bilinear on the grayscale field. Tests compare all 52
palettes × inversion with the author's CPU routine; CI runs them under Xvfb with Mesa llvmpipe
(`IRCAM_REQUIRE_GL=1` so a missing context fails).
**Consequences.** Display output is identical to the legacy colours before scaling. The legacy display scales the
RGB image (colour interpolation); the new bilinear interpolates temperatures and then maps the palette, as §8
requires — a deliberate, display-only difference. Windows CI builds without the renderer until Phase 4 adds Qt there.
**Addendum (2026-12-10).** The live-view unsharp mask (`RMH_ImageProcessing_2DUnsharpMaskKernelImageSharpening`,
3×3 Gaussian on the AGC'd 14-bit frame) also stays on the CPU: it is already ported in `core/legacy`, and the GPU then
maps the sharpened frame bit-exactly. GPU sharpening is limited to new, display-only options after upscaling
(RCAS/EASU, Phase 7).


## ADR-015 — Live-view hotkeys skip text fields (2026-12-10)

**Context.** The legacy main form sets `KeyPreview` and passes every key press to `HandleLiveViewButtonsHotKeyFunctions`
while the stream, 3D surface or plots form is open, so typing "f" in any box also switches the unit to Fahrenheit.
**Decision.** The Qt window filters key presses the same way (same keys, same pages, docked or undocked), but leaves
them to the focused widget when it is a line edit, spin box or editable text box. Hotkeys of features not ported yet are
consumed, so they never reach another widget either.
**Consequences.** No behaviour change except that typing works; reversible in `MainWindow::eventFilter`.

## ADR-016 — Main UI in Qt Quick on the OpenGL backend (2026-12-10)

**Context.** Handover §3 chose Qt Widgets for a 1:1 replacement of WinForms. After seeing the Widgets port, the owner
asked for a smooth, animated, non-generic interface while keeping every original feature. Their approved design is
`docs/superpowers/specs/2026-12-10-viewfinder-ui-design.md`.
**Decision.** The main interface is a Qt Quick app, `ircam-viewfinder`, running on Qt's OpenGL backend
(`QQuickWindow::setGraphicsApi(OpenGL)`), so the bit-exact `ThermalRenderer` draws the image unchanged through a
`QQuickFramebufferObject`. UI logic lives in UI-neutral C++ (`LiveSession`, `ToolController`, `StatusLog`,
`SourceCatalog`, `TrackerModel`) that the Widgets app shares and its tests guard; QML is presentation. Parity is
enforced by `app/parity-map.json` (`tools/port/parity_map.py --check`, in CI). This supersedes §3's Widgets choice for
the main UI.
**Consequences.** The Widgets `ircam-viewer` stays buildable and tested until the parity map is fully ported, then
retires in the Phase 10 clean-up. Qt Quick (`qt6-qtdeclarative-devel`) joins the build dependencies (already on the
owner's machine); Windows CI installs Qt to compile both apps. No port to Qt's RHI.

## ADR-017 — Live-view elements: edge reach and stacking (2026-12-11)

**Context.** The original keeps measurement elements away from the image border: ROIs 2 px inside
(`ROIRectangleLiveViewBorderPixelPadding`), line ends 3 px (`LineTextureBorderPadding`), spots at least 1 px, and
spot drags past the edge read the wrong pixel (D32). It draws elements by index, and nothing comes to the front when
grabbed.
**Decision.** In the port, spots, line ends and ROIs may reach every pixel of the image, including the edge rows and
columns (readings clamp to the image, D32 fixed). Within a kind, the element last grabbed is drawn on top and selected.
Between kinds, "Change Drawing Order" keeps the original's three settings (ROI boxes in front by default).
**Consequences.** An edge pixel, e.g. a hot component at the frame's border, can be measured. Readings inside the
image are the original's; only the reachable area grew. Overlapping elements of one kind behave like windows (the
last touched on top) instead of by index.

## ADR-018 — Rotation and the zoom window: what the port changes (2026-12-11)

**Context.** The original stores spots, lines, ROIs and the dual box in screen positions (`RMH_OpenGL_Winforms.h`
converts them to image positions when reading), so after a rotation they cover a different part of the scene. Its
zoom window computes the region's Max and Min every frame but never draws them ("ZOOM TEMPERATURE LABELS - NOT
FINISHED !!!", `RMH_Application_ThermalViewer.cpp`). Its cursor label prints screen positions. The owner approved the
three changes below on 2026-12-11.
**Decision.**
1. Elements keep image coordinates and turn with the image: they stay on the object, and their readings are those of
   the same pixels at every rotation.
2. The zoom window marks its region's hottest and coldest pixels with "Max: …" / "Min: …".
3. The cursor label's X/Y are image pixels.
The rotation states, their stepping, the menu entries, the wheel option (off by default), the tracker label quadrant
remap, the zoom box (ROI colours, aspect locked, minimum size) and the split view's 50 % toggle and minimums are the
original's.
**Consequences.** Rotating never moves a measurement off its target. A user who relied on the original's screen-fixed
elements would see them follow the image instead.

## ADR-019 — Distinct spot colours and undo (2026-12-12)

**Context.** The original draws every spot in one passive colour, with the selected spot in the selected colour, and
has no undo. The owner asked for each new spot to have its own colour, always visible, and for Ctrl+Z (design
`docs/superpowers/specs/2026-12-12-tracking-clarity-design.md` Part A, approved 2026-12-12).
**Decision.**
- **Colours:**
  - TM1..TM10 take a fixed set of ten high-visibility colours (lime, magenta, cyan, yellow, orange, white, pink,
    sky blue, mint, violet), dark-outlined, with a colour stripe on the label.
  - The grabbed spot shows a highlight ring.
  - "Classic Spot Colors" in the context menu restores the original's selected/passive colours. The original's
    colour entries keep working and apply in classic mode.
- **Undo** covers what the user places on the live view: spots, lines, ROIs, the dual box, the zoom box, the
  element colours, the label background and the drawing order. Camera, palette, unit and view settings are not part
  of it.
**Consequences.** Spots are told apart at a glance. A user who wants the original's look has a single switch.

## ADR-020 — Clear view and Balanced contrast (2026-12-12)

**Context.** In low-contrast scenes the live view was grainy (the owner compared it with the Android app on the same
camera). The original's sharpening, on by default, amplifies sensor noise; turning it off lost detail the owner
wants (design `docs/superpowers/specs/2026-12-12-tracking-clarity-design.md` Part C).
**Decision.**
- **Clear view** (`ircam::ClearView`) cleans a copy of the raw frame before the AGC, for display only:
  - the noise level is the larger of a robust fine-grain estimate (Immerkær's Laplacian, median form) and a
    frame-to-frame estimate (capped, so a moving camera does not read as noise), never below the values'
    quantisation step (4 raw on the P2);
  - a temporal average averages changes within 1.5 noise levels fully and replaces the pixel from 4 (no trails);
  - a 5×5 bilateral filter;
  - cored detail capped at 3 noise levels.

  In the automatic range, the AGC and the colour bar take the cleaned frame's extremes without its outermost 0.02 %
  of pixels, so one creeping extreme pixel no longer re-stretches a low-contrast picture. It is off in the core, so
  the legacy sequence stays bit-exact. The viewfinder turns it on by default; the Widgets parity viewer keeps the
  original. Holding B shows the original processing (Linear, no Clear view), also on a frozen frame.
- **Measured** on the owner's HC-1 recording (a still stretch of a 1.7 °C room, `ircam-clearview-bench`):
  - Linear with sharpening (the default): fine grain 3.7× lower, flicker 2.4× lower;
  - Linear without sharpening: 2.7× and 1.8× lower;
  - Balanced: 3.4× and 2.9× lower.
- **Balanced** contrast (plateau histogram equalisation) is a choice beside Linear, in the automatic range mode only.
  The tape keeps evenly spaced ticks labelled with the temperatures that fall at them, and hides its MAX/MIN tags.
- Linear contrast never changes which colour a temperature gets. Readings are never touched.
**Consequences.** A clean picture by default, about 1.7 ms per frame. Balanced trades a straight scale for detail
in flat scenes.

**Superseded in part (2026-12-12, after the owner's camera check).**
- The owner prefers the original picture: it has more grain but keeps more detail. Clear view is now **off** by
  default, and its Settings switch stays.
- Balanced "completely messed it up", so it is **removed**: the pipeline path, `plateau_equalization`, the tape
  relabelling and the Settings combo. Linear is the only contrast.

## ADR-021 — Smart tracking (2026-12-12)

**Context.** The owner asked for zoomed tiles that follow warm things automatically, for hunting with a fixed camera
and for components on a desk (design `docs/superpowers/specs/2026-12-12-tracking-clarity-design.md` Part B, approved
2026-12-12). AI is a non-goal.
**Decision.**
- **Detection.** `ircam::WarmDetector` finds regions warmer than their surroundings: a box mean of temperatures,
  clipped above the median; a region is grown to its outline, so the rim of a large warm area is dropped as too
  big. Regions are filtered by a preset's size and temperature (Human, Animal, Electronics, Drone, Vehicle, Custom).
- **Movement.** Movement compares against a still background. While more than 30 % of the frame changes (the
  camera moves), Movement pauses. Movement starts tracks; it is not needed to keep them.
- **Tracking.** `ircam::WarmTracker` keeps identities (prediction, gating, size and overlap costs). Tracks survive a
  short loss; pinned ones wait. Dismissed ones stay hidden until their object leaves. At most ten are shown in
  stable slots.
- **Display.** The viewfinder shows tiles in a right-hand panel, shared with the zoom window, never covering the
  image. Outlines and links are in the tile's colour; motion eases between camera frames.
- The presets tune what counts as a target, not what it is. Readings are never touched.
**Consequences.** Hands-free watching of several warm things at once. Preset values are starting points, to be tuned
with the owner's recordings.

## ADR-022 — Whole objects and a Hottest lock (2026-12-12)

**Context.** On the owner's first camera check, tracking cut a person standing close into pieces: arm, shoulder,
legs and scraps of shirt. Each piece got its own tile, the pieces changed every frame, and the tiles piled up. The
owner asked for one simple mode that tracks only the hottest thing until it leaves. The owner also couldn't tell
TRACK from MOVE. They chose "smarter grouping, no AI" over an AI detector. Design:
`docs/superpowers/specs/2026-12-12-tracking-lock-design.md`.

**Decision.** This supersedes ADR-021's detection, Movement button and presets.
- **Room-referenced regions.**
  - The room is the 30th percentile of the frame, so a person may fill more than half of it.
  - An object is an 8-connected region at least ½·warmth above the room that holds a pixel a full warmth above it,
    so clothes and skin are one person.
- **Splitting.** A region that is too big for the preset, or that lies along two frame edges, is cut at its own
  median temperature, up to 4 times. What happens next depends on the region:
  - **A gradient** (not a full warmth above a ring 2–5 px outside it) always splits.
  - **Hotter parts within 8 px of its outer edge** (a close person's face, arms and legs) mean it stays whole, up to
    1.5× the preset's largest size (90 % of the frame at most).
  - **Hotter parts deep inside it** (a person in front of a warm wall) mean it splits into those parts.
  - **No hotter parts at all:** it stays whole only if it fits the preset.
  - **Known limit:** a person filling more than about 70 % of the frame can still split, because the 30th-percentile
    "room" then falls on their clothes. A lower percentile pulled an uneven room into the body on the HC-1
    recording.
- **Merging.** Regions whose boxes overlap or nearly touch merge into one object.
- **Preset temperature checks.** The minimum applies to the hottest point (a person shows some skin). The maximum
  applies to the 90th-percentile temperature, so a person holding a hot mug still counts.
- **Presets.** A new first preset, **Any**, is the default.
- **Rejected: a per-pixel edge-step test.** Real P2 edges spread over about a dozen pixels, at 0.15–0.4 °C per pixel
  (measured with `ircam-tracking-bench` on the HC-1 recording). The test threw real bodies away.
- **Tracker.**
  - A track is shown only after 3 frames in a row.
  - A piece inside a tracked box starts no track of its own.
  - A box that grows or shrinks keeps its track: the smaller box is at least half inside the other.
  - Boxes move half way to the object each frame.
  - An object smaller than a fifth of a track never takes that track, so a seat left where a person stood does not
    steal the lock.
  - A track whose object last touched one frame edge, or an edge it was moving towards, ends after 2 missed frames:
    it left.
- **Hottest lock** (`WarmTracker::setSingle`):
  - It locks the hottest confirmed track and keeps it, whatever turns up hotter, until its track ends: the target
    leaves the frame or is unseen for 25 frames.
  - 12 frames later it locks the hottest again.
  - A LOCK chip on any other target seen in this frame moves the lock there (`lock(id)`). Chips are kept by id
    across frames, so a click survives the 25-a-second updates.
  - Right-clicking the tile skips to the next hottest.
- **One mode choice:** HOTTEST (the default), ALL or MOVING, in the tracking panel and in Settings. The rail keeps
  TRACK only. Presets no longer change the mode, and the per-preset Movement setting is gone.

**Consequences.**
- One box per person, and a lock that stays put.
- The trade-offs:
  - two people touching become one object;
  - a large warm region in the middle of the frame, within the preset's size, is one object;
  - nothing here knows what a thing is: presets tune size and temperature.
- **Cost:** about 0.3–0.45 ms per frame on the bench.


## ADR-023 — Snapshots, temperature files and recording in the viewfinder (2026-12-12)

**Context.** The original saves snapshots (S), full-frame temperature files, recordings and opens a screen recorder
(V); the viewfinder showed these tools greyed out. The owner chose to record "the clean screen or exactly what I am
seeing with the markers". Design: `docs/superpowers/specs/2026-12-12-captures-design.md`.

**Decision.**
- **One controller.** `CaptureController` (app, UI-neutral) holds the settings (remembered), the actions, the
  recording and its frame counter, and the original's file names, defaults and messages.
- **Video without new dependencies.** The MJPG video uses Qt's own JPEG writer and the core AVI writer, which now
  takes compressed frames of any size. ffprobe and ffmpeg read and decode it.
- **Clean video:** the original's own CPU palette lookup (`mapCpu`, its ProcessedThermalImage), converted to 8 bits as
  its video writer did (`toEightBit`, cvRound), at the sensor size.
- **As seen video:** the whole live screen (live view, zoom window or tracking panel) as shown. The snapshot PNG is the
  live view panel, as the original's panel snapshot. Both come from `QQuickWindow::grabWindow` with toasts and the
  rail (and, for the panel, the status pill) hidden for the grab only, so nothing flickers.
- **RAW files** come from the existing core writers, stamped with the camera metadata as the original does.
- **Screen recorder (V):** the original's Windows Store apps on Windows; Kooha, Spectacle or OBS on Linux. With none
  installed, a message names the desktop's shortcut.
- **New messages,** only where the original was silent or wrong:
  - a failed temperature file;
  - a recording that cannot start (the original reported "started" regardless);
  - no screen recorder found.

**Consequences.** All four tools and 14 legacy handlers are ported. A recording ends cleanly on stop, on camera loss
or change, and on close. As seen grabs cost a few ms per recorded frame; frames are dropped rather than queued.

## ADR-024 — Playback of recordings and the Captures screen (2026-12-13)

**Context.** The original opens a RAW recording with a Video Playback Controls window. The viewfinder design maps that
window to the Captures screen ("open, play back, analyse"). Design: `docs/superpowers/specs/2026-12-13-playback-design.md`.

**Decision.**
- **`ReplayBackend` pause, seek and position.** Paused, the current frame keeps being delivered, as the original's
  stream loop re-read it. The viewfinder opens recordings paused on frame 0; the Widgets viewer, which has no
  controls, still plays them.
- **`PlaybackModel`:**
  - the original's Play / Stop and steps, wrapping as the original, and the slider;
  - elapsed and remaining time as `HHH:MM:SS:mmm`;
  - the information labels, from the recording's metadata row;
  - "Keep on top" becomes PIN: the playback bar stays shown while playing.
  - Positions run 0..N−1 (D33).
- **The playback bar** sits along the bottom of the live view while a RAW recording is the source. It is left out of
  snapshots and As seen recordings.
- **The Captures screen** (`CapturesModel`) lists the snapshot and recording folders, newest first, and refreshes
  after each save. A RAW file opens as the source; other files open in the desktop's app or their folder.

**Consequences.** Recordings can be played back, stepped and measured frame by frame, as in the original. 8 more legacy
handlers are ported (97 of 370).

## ADR-025 — Temperature alarms, periodic triggers and data logging (2026-12-13)

**Context.** The original's settings window has five temperature alarms, five periodic trigger events and data
logging (up to ten data sets). The core already held their state machines (`ircam/alarms.h`,
`ircam/data_logging.h`). Design: `docs/superpowers/specs/2026-12-13-alarms-logging-design.md`.

**Decision.**
- **`ReadingSources`** gives the value of each of the original's sources: 45 for alarms, 61 for data logging, in the
  selected unit. As the original's arrays, which removing an element never cleared, an element reads 0 before it
  first exists and its last value after it is removed (the cursor too). "Average Temp" logs the average (D34).
  "Thermal Sensor Drift" is NaN until the drift calibration is ported.
- **`AlarmsModel`:**
  - checks every frame (Above, Below, Window);
  - a trigger-event timer performs each triggered alarm's action once until its RESET;
  - a 2-second sound timer uses the platform beep.
- **`PeriodicTriggers`:** a 1-second timer, the P tool. An event's controls are locked while it is enabled. The timer
  cannot start while live view is stopped, and stops when no event is left.
- **`DataLogger`:** a precise timer at the interval appends a row to `DataLogSession_HHmmssfffddMMyyyy.txt` until the
  duration (plus one interval) has passed, then ends silently, as the original. M starts it and N stops it.
- **Actions:** start / stop logging, start / stop recording (nothing when already in that state), snapshot and the
  temperature file.
- **Remembered** in QSettings (the original used session presets). The original's lists, defaults, ranges and messages
  are kept. New messages appear only where the original was silent (a folder that cannot be written).
- **The live screen:** a red ALARM n chip and a LOG m:ss chip in the status pill.
- **Snapshots off the live screen:** an alarm or a periodic trigger that fires while another screen is open saves the
  clean picture (256×192), since there is no panel to grab.
- **Typed values:** the Settings number boxes take decimals ("36.5", or "36,5") and commit on Enter or when the focus
  leaves; KDE's control style, which this app follows on KDE, otherwise applied every keystroke.

**Consequences.** 75 more legacy handlers are ported (172 of 370). The data sets' plot colours and line widths wait for
the Plots screen.

## ADR-026 — The Plots screen (2026-12-13)

**Context.** The original's "Temperature Measurements Plot" window (TempMeasGUI, `RMH_OpenGL_2DPlot.h`) plots up to ten
data sets live; the same ten rows (tick box, source, colour, width) drive data logging. The core already held the data
handling (`core/plot2d`). Design: `docs/superpowers/specs/2026-12-13-plots-design.md`.

**Decision.**
- **`PlotModel`** (app) feeds `Plot2DModel` from `ReadingSources` on each processed frame while the Plots screen or
  its window is shown, then reads the Y range and runs one plot pass (one sample revealed per frame).
- **`PlotModel::paint`** draws with QPainter as the original's OpenGL: background (35,35,35), paddings 75/30/40/10,
  title, axes, box, grid, Y labels in the unit, the logging label and the cursor readout. A segment with a non-finite
  end (a flat range, a NaN source) is skipped; the original divided by zero there.
- **`PlotView`** (QQuickPaintedItem) shows it; `PlotPanel.qml` adds the legend and the original's context menu;
  `PlotsScreen.qml` docks it on the rail and opens it in its own window ("POP OUT", TempMeasUndockButton).
- **Data set colours and widths** join `DataLogger`'s sets (one row per set, as the original); Settings shows a colour
  swatch (colour dialog) and a width box (1-5) per set.
- Ticks, box and grid are remembered in QSettings.

**Consequences.** 41 more legacy handlers are ported (213 of 370). The original's session presets (which also held the
colours) are still to come.

## ADR-027 — Camera configuration and the Emissivity table (2026-12-13)

**Context.** The original's Thermal Camera Configuration (six values; READ, SET, RECOVER DEFAULT) and its Emissivity
table set the values its temperature calculation uses. For the P2 (pool 4) nothing is written to the camera: SET only
regenerates the thermographic table (`RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable`). Design:
`docs/superpowers/specs/2026-12-13-camera-config-design.md`.

**Decision.**
- **`LiveSession::applyCameraConfig`** writes the six settings into the camera and regenerates the table with the next
  frame (its calibration metadata), so a single trigger while stopped already uses it.
- **`CameraConfigModel`** holds the boxes as the user sees them (ambient / reflected in the unit, the original's
  conversions back, 0.55556 for °F), with the original's ranges, defaults and messages; enabled while a camera is open.
  READ shows what the camera reports (the P2: the defaults) and applies nothing until SET. D35 fixed.
- **Settings → THERMAL CAMERA CONFIGURATION** and **Rail → EMISSIVITY** (77 materials, a search field, POP OUT).
- The P2's emissivity correction stays the original's (linear in °C); its direction is an open question for the owner
  (PROGRESS, open question 3).

**Consequences.** 9 more legacy handlers are ported (222 of 370). Calibration (auto shutter, sensor drift) waits for
the P2 vendor commands (HC-4).

## ADR-028 — The Live View Statistics window (2026-12-13)

**Context.** The original's Statistics tool opens a small window of camera constants and live figures
(`StatisticsWindow.h`), computed only while it is shown. Design: `docs/superpowers/specs/2026-12-13-statistics-design.md`.

**Decision.**
- **`StatisticsModel`** (app) holds the window's rows with the original's labels and formats ("F3" temperatures, "F2"
  rate and range usage, "F5" drift), the peaks (0 / 2000, reset by a click or a unit change) and the "Already Open"
  message. The frame rate is the session's measured rate (D36). The drift reference is the detector temperature at
  the last table regeneration (the port's calibrate sequence) until calibration is ported (HC-4).
- **`LiveViewStatistics.qml`**: a top-level window, "Always In Front" as Qt.WindowStaysOnTopHint.

**Consequences.** 4 more legacy handlers are ported (226 of 370).

## ADR-029 — The colour bar menu, sharpening options and the tools panel (2026-12-14)

**Context.** The original's colour bar has its own right-click menu (range mode, full palette adjustment, ticks, the
range dialog, wheel step, centre track, live / dual palette range), and its live view menu holds the tools panel and
colour bar visibility, the two sharpening dialogs and Edge Focus Assist. Design:
`docs/superpowers/specs/2026-12-14-colorbar-menu-design.md`.

**Decision.**
- **`ViewOptions`** (app) holds and applies these options with the original's choices, defaults and side effects (a
  manual mode starts from the frame's max / min and resets the wheel offsets); the wheel step and the unsharp
  deviation reach each camera opened. In memory, as the original without its session presets.
- **QML:** `ColorBarMenu.qml` on the tape's right click; the live menu's new entries; `ValueDialog.qml`
  (InputValueDialog) and `ColorBarRangeDialog.qml`; the rail's tools hide or move to a "Live View Tools" window.
- Closing the undocked tools window brings the tools back to the rail (the original left the docked panel hidden
  until toggled).
- "20 Ticks" draws 18 minor ticks: the tape keeps the original's 20-label arrays (the original's own 20-tick choice
  overran them).
- A manual mode chosen before a camera opens starts its range from the first frame; closing the main window closes
  the independent windows (undocked tools, statistics) so the program ends.

**Consequences.** 34 more legacy handlers are ported (260 of 370).

## ADR-030 — The live view histogram (2026-12-14)

**Context.** The original's histogram tool (hotkey 6) shows a 100 px panel beside the colour bar, binned every frame
from a line, the whole image, the zoom box or an ROI over the colour bar's range, with its own right-click menu.
Design: `docs/superpowers/specs/2026-12-14-histogram-design.md`.

**Decision.**
- **`HistogramModel`** (app) bins with the core's histogramRaw / histogramTemperature / histogramLine, the range per
  colour bar mode as the original (raw in Auto; the bar's manual ends; the frame's max / min for the other end in
  Manual High / Low), and paints as the original (bars from the right, the highest bin on top, the palette's hot end
  on top unless inverted). The zoom box counts only with the split view on, as the original's zoom pixels.
- **`HistogramView`** in a panel left of the temperature tape; `HistogramMenu.qml` with the original's items.
- While stopped, it re-bins the frozen frame on every change (source, bins, elements, unit), as the original's loop.
- A missing element, the zoom box with the split view off, or an element deleted while shown gives an empty panel
  (the original binned stale buffers); "Use Dual Palette" with the dual palette off uses the full dual palette (the
  original's formatted dual table was stale, all black at start-up). With Clear View on (port-only), the Auto bins
  span the raw extremes while the bar uses the robust ones, as the original's range.

**Consequences.** 30 more legacy handlers are ported (290 of 370).

## ADR-031 — The 3D Surface screen (2026-12-14)

**Context.** The original's SurfacePlotGUI draws the processed image as a 3D surface over the raw values with legacy
OpenGL (gluPerspective, gluLookAt, immediate-mode quads), rotated, moved and zoomed with the mouse, with a menu of
polygon modes, sizes, a Z height scale, a view reset and a snapshot. Design:
`docs/superpowers/specs/2026-12-14-surface-design.md`.

**Decision.**
- **Core `surface_plot`:** the mesh (one flat-coloured quad per pixel, the original's corner heights and Z scale) and
  the original's matrices, without GL; D38–D40 fixed; a flat frame draws flat (the original divided by zero).
- **`SurfaceModel`** (app): the original's mouse steps, the menu options, the frame's colours and raw values while
  shown. **`SurfaceView`**: a GL 3.3 core framebuffer object with depth; line widths above what the driver allows are
  clamped (core-profile drivers often allow only 1).
- **`SurfaceScreen.qml`:** the rail's 3D Surface, a right click (without a drag) opens the menu, POP OUT; Save
  Snapshot saves the view as "SnapShot_….png" (`CaptureController::saveSnapshotImage`).

**Consequences.** 40 more legacy handlers are ported (330 of 370).

## ADR-032 — The last session's settings (2026-12-14)

**Context.** The original saves its last session's settings at exit and sets them again at start
(`RMH_Application_SaveSession.cpp`). The port already remembers the paths, CSV delimiters, recording frame rate and
plot set colours with their features. Design: `docs/superpowers/specs/2026-12-14-session-design.md`.

**Decision.** `SessionStore` (app) remembers the rest in QSettings (`session/*`): the live and dual palettes, fixed
aspect, enhanced resolution, full palette range adjustment, the label background and every measurement colour (and
the classic-colours switch). Saved at exit and whenever one changes (only when a value differs), set at start with
the original's messages. The smoothing method is saved too. The last camera connected is remembered by its key and
preselected in Settings (else the first real camera, never the made-up one). At the first start, the Windows
original's `Documents/IRCAMApplicationPreset.txt` is imported (core `loadSession`) into all these settings and the
folders, delimiters, recording frame rate and plot colours, with its messages (HANDOVER Phase 4). Not saved: the
temperature correction (the P2's connect reads the defaults over it, as the original); ultra resolution and the
pop-up's "don't show" come with those features.

**Consequences.** Choices survive a restart.

## ADR-033 — About, user guide, splash and driver notice (2026-12-14)

**Context.** The original's information windows: the WelcomeScreen (About), the user guide (a PDF from the program
folder), the splash screen and the pop-up shown before Connect. Design: `docs/superpowers/specs/2026-12-14-about-design.md`.

**Decision.** `HelpController` (app) opens the manual and links with the desktop's handlers (as the original) and
keeps the pop-up's "don't show" in QSettings (`help/driverNoticeDismissed`, imported from the Windows session file's
index 76). Rail → ABOUT shows the author's splash picture, website, Discord link and USER GUIDE. The splash is an
overlay in the main window for 3 s after it shows (main() only; inside the window because Wayland places separate
windows itself). The driver notice (TOPDON TCView drivers) opens before Connect on Windows only: those drivers do not
exist on Linux. The manual (`docs/manual`, built by `scripts/build-manual.py`) is copied beside the program when built;
without it the original's error line and the online address are written and shown on the About screen.

**Consequences.** Every information window of the original is reachable. Packaging (Phase 8) must ship the manual
PDF where `HelpController::manualFolder()` looks (the program folder today).

## ADR-034 — Calibration, temperature range and disconnect (2026-12-14)

**Context.** The original's CalibrateCameraButton (Q), TempRangeButton (T), the camera window's automatic shutter and
temperature-drift-based calibration, its internal camera temperatures and its Disconnect. Design:
`docs/superpowers/specs/2026-12-14-calibration-design.md`.

**Decision.** `CalibrationController` (app) follows the original by pool: the P2 (pool 4) and pool 2 write "This
Function Is Not Supported For The Camera In This Version Of IRCAM Thermal Viewer" for both buttons (the original's
own behaviour); pool 1/3 send the NUC command and rebuild the look-up table from the next frame; pool 5 triggers the
P3 shutter. The original's `Sleep()` waits are timers (the window stays live; a second press while busy is ignored).
A backend without the command (`NotSupported`, e.g. UVC zoom on V4L2 today) writes the same warning; a failed
command writes an error and changes nothing. A camera with the high range gets the low-range command at connect (the
original's InitIRCamera; its silent NUC there is not sent). Calibration waits for a range switch to finish. Pool 3's
closed-shutter non-uniformity map is not ported. Disconnect, and choosing another source, close the camera with the
original's line and turn both automatic calibrations and the high range off. The Thermal Sensor Drift reading
(source 60) reports `CurrentCalDetectorTemperature − temp_fpa` (0 on the P2, whose detector temperature is the
original's placeholder 1).

**Consequences.** All the camera window's controls are present. The P2's real calibration and range commands remain
HC-4 (vendor controls).

## ADR-035 — Ultra Resolution (2026-12-14)

**Context.** The original's UltraResolutionButton (U), on by default and saved in the session (index 78): the AGC
frame interpolated to 2x with `RMH_ImageProcessing_2DBilinearInterpolation`, then the palette, shown in the live view
and the zoom window and written by the live-view recording. Design:
`docs/superpowers/specs/2026-12-14-ultra-resolution-design.md`.

**Decision.** Core `ultraResolutionGray()` wraps the original's routine; `LivePipeline::mapCpu(..., ultra)` gives the
2x picture (the dual box x2). `LiveSession::ultraResolution` (default on, `session/ultraResolution`, imported from
index 78). The view uploads the 2x image and the renderer's upscale applies on top (as the original's GL_LINEAR on
its 2x texture with Enhanced Resolution). Recordings are 2x while on; the button and U are disabled while any
recording runs (a deliberate deviation: the original disabled the button only when Ultra was on at the start, and
its U hotkey bypassed that, writing frames of the other size into the open file);
Statistics shows the resolution x2, as the original. The snapshot's clean-picture fallback stays at the sensor size
(the original's snapshot is a screen grab). Display only: no temperature reading changes.

**Consequences.** Every live-view tool of the original is ported. Recordings are 512 x 384 by default (the original's
size), not 256 x 192.

## ADR-036 — Live view and camera window pop-out; the last parity items (2026-12-14)

**Context.** The last 16 wirings of the parity map: LiveViewUndockButton and ThermalCAMUndockButton (the live view or
the camera window in its own window), and the forms', main window's, threads' and timer's events. Design:
`docs/superpowers/specs/2026-12-14-undock-design.md`.

**Decision.** `ViewOptions::liveUndocked` / `settingsUndocked` (not saved) move the one live view or Settings screen
into a window of its own and back; the rail's LIVE and SETTINGS rows have POP OUT; the main window says where they
went, with DOCK; closing the pop-out docks it (as the original's FormClosing hides the form and clears its flags);
hotkeys work in the live view's window; snapshots and As-seen recording grab the live view where it is. The main
window writes the original's start-up line (MainGUI_Shown) and saves the session when closed (MainGUI_FormClosing).
The threads, the update timer and the forms' Shown/Resize events map onto the port's own structure (the backend's
capture thread and `LiveSession`, the scene graph, Ultra Resolution, the tools window, the data sets' defaults).

**Consequences.** The parity map is complete: 370 of 370 wirings ported, none dropped.


## ADR-037 — Tracking aims at the hot core; Smooth Surface; points drawn as points (2026-12-15)

**Context.** Owner, on the laptop (2026-12-15): the tracking modes "want to point to things that are irrelevant", the
side tile "barely zooms in at all", the 3D surface could be "more useful and accurate", and the 3D Point Mode "simply
doesnt work". A close person is one warm object whose box is the whole frame: the dot sat at its centroid (a shoulder)
and the tile, framing twice the box, showed the whole frame. The surface is the original's flat-coloured quad per pixel,
so it looks blocky and noisy. Point Mode used glPolygonMode(GL_POINT), which some drivers ignore. The owner chose to
improve the classic tracking now; a trained detector (people / animals) stays a later option (a large dependency, and
the well-known thermal models' licences or training needs do not fit yet).

**Decision.** (1) The detector reports each object's hot core: the connected part at least 70 % of the way from the room
to its peak that holds the most heat above that level (a face rather than a lone hot speck), and an aim point at its
middle; the tracker keeps them steady like the box. The dot and the link go to the aim; the tile is centred on it and
frames twice the object or 2.5 times its core (at least 24 pixels wide), never more than a third of the frame (at least
3x zoom). (2) Smooth Surface (an addition, on by default, not saved, in the 3D menu): one vertex per pixel at its
centre in its colour, heights smoothed 1 2 1 / 4 each way, and lighting from a light fixed to the surface (0.5 + 0.5
|n.l|); off gives the original's quads unchanged. (3) Point Mode draws the vertices as GL_POINTS with gl_PointSize at
the chosen size times the screen's pixel ratio.

**Consequences.** No temperature reading changes. Point Mode on the owner's laptop is not verifiable here (the test
renderer drew polygon-mode points too): a check for the laptop. Of an object's up to three hot cores the aim keeps the
one nearest it unless another holds 1.3 times its heat, and then jumps (two equally hot faces never pull it into the gap).
A core bigger than a third of the frame is shown whole (1.2 times it). Smooth Surface trades exactness for looks: a
lone hot pixel stands a quarter as high, and the surface sits half a pixel inside the classic one at each side; heights
read off it (a later °C scale) must come from the raw values, not the smoothed mesh.

## ADR-038 — 3D read-out, height legend and Hold Height Range (2026-12-15)

**Context.** The owner asked whether the 3D view could be "more useful and accurate" and then to keep developing. Its
heights are the frame's raw values stretched between the frame's own min and max each frame, with no scale, so a
height means nothing by itself and the surface rescales as the scene changes.

**Decision.** (1) The temperature under the mouse: after each draw the view reads the depth buffer at the mouse and
takes it back through the matrices to the image pixel (`surfacePickPixel`); the model keeps each shown frame's
temperatures (display unit) so the read-out ("23.41 °C at 120, 88") matches the frame on screen, paused or not.
(2) A legend at the top right: the temperatures at the top, middle and bottom of the heights. (3) Hold Height Range (in
the 3D menu, not saved): held, the heights follow the temperature linearly between a low and a high (the frame's when
held, then editable in the header), clamped; not held, the original's raw mapping is unchanged. A unit change
releases the hold (its numbers were in the old unit). DecimalSpin moves to its own file and its `scale` becomes
`factor` (it hid Item.scale).

**Consequences.** No temperature reading changes. Point Mode picks only on its dots (the gaps are background). For the
P2 the temperature is linear in the raw value, so held and not held give the same shape for the same range.

## ADR-039 — Max / min markers on the 3D surface (2026-12-15)

**Context.** The owner's 3D request ("more useful"): where is the heat at a glance, and how hot. The live view marks
the frame's hottest and coldest points; the 3D view did not.

**Decision.** Two markers (on by default; "Show Max / Min Markers" in the 3D menu, not saved) at the frame's hottest and
coldest pixels (LiveFrame maxX/Y, minX/Y), at the height the surface draws there (`surfacePixelHeight`: the classic
quad's corner or the smooth surface's smoothed value), projected with the view's matrices (`surfacePixelOnScreen`),
labelled "MAX 34.08 °C" / "MIN …" in the display unit. A marker whose point falls outside the view (the default view's
surface reaches past the panel in perspective) is pinned to the nearest edge with an arrow towards it. Markers are
drawn over the surface (not hidden behind hills).

**Consequences.** No temperature reading changes. The test hovers the MAX marker and checks the read-out picks the
hottest pixel (±2), tying the markers, the pick and the read-out together.
## ADR-040 — Steady Surface (2026-12-15)

**Context.** The owner's 3D screenshots shimmer: the P2's frame-to-frame sensor noise moves every height a little,
which the eye reads as an "orange peel" surface even where the scene is still.

**Decision.** Steady Surface (3D menu, off by default, not saved): each pixel's height value is averaged over recent
frames (state += 0.25 x (value - state), about 0.15 s at 25 fps; `SurfaceSteadyState`), and so is their range (the
raw min / max that scale them, and its temperatures for the legend), so the averaged heights always lie inside the
averaged range and the surface stops rescaling with each frame's noisy extremes. Frames are identified (the camera's
session and frame count): the same frame shown again does not advance the average, a frame that does not follow the
last, reopening the 3D view, switching it on, the hold changing and another camera start it over. The read-out and the
markers stay the frame's own temperatures.

**Consequences.** No temperature reading changes. Moving things lag a little and leave a short trail on the surface
while it is on, which is why it is off by default.

## ADR-041 — Save Surface As STL (2026-12-15)

**Context.** The 3D view is only on screen; a model of it can be opened in Blender, a CAD tool or a slicer (a printed
heat relief), which the "export" option offered to the owner covers.

**Decision.** "Save Surface As STL" in the 3D menu writes `Surface_<time>.stl` to the snapshot folder (the snapshot's
status lines): a binary STL closed solid (`surfaceStl`: top surface two triangles a cell, walls, bottom; every edge
shared by two triangles, faces outward) of the surface as shown (smooth or not, held, steady, the Z scale), 0.5 mm a
pixel between pixel centres (127.5 x 95.5 mm for the P2) on a 2 mm base, the image's first row at the back; each cell
split as the drawn meshes split it; heights below 0 or not a number sit on the base.

**Consequences.** About 10 MB for a 256 x 192 frame. No temperature reading changes.

## ADR-042 — Halos are not targets (2026-12-15)

**Context.** Owner: tracking "wants to point to things that are irrelevant". On the owner's own recording (hc1, an arm
at the frame's edge) All mode showed two targets: the arm (27.0 °C) and the faintly warm band beside it (21.4 °C, about
2 °C over the room), a halo: warmed air, a warmed cushion or a reflection next to a warm thing. Thermal scenes have them
around every person.

**Decision.** The detector flags an object as a halo when its warmth (its peak over the room) is under 35 % of a
neighbour's and its box lies within half that neighbour's box diagonal of it, but at most 16 pixels (at 256 x 192).
A halo starts no track; a track already following an object keeps it while it is a halo (a person walking past a hot
stove is not lost, nor is a pin), as the tracker's rule for pieces of a followed object. A faint object on its own, or
two of similar warmth side by side (two people), are not halos. Not for the Electronics preset (a cool chip beside a
hot regulator is what is inspected).

**Consequences.** On the recording, one target (the arm). A cool person appearing right beside a much warmer one
(under 35 % of its warmth) starts no track until they move apart. No temperature reading changes.

## ADR-043 — The RPM (Phase 8, step 1) (2026-12-15)

**Context.** Handover §12 / Phase 8: an RPM (published via COPR), rpmlint clean, installable in a clean `fedora:42`.
Until now the laptop used `scripts/install-linux.sh` (a per-user build).

**Decision.** `packaging/linux/openrmh-ircam.spec`: the viewer built with `%cmake` (no tests, no tools, no -Werror:
Fedora's own flags), installed as `/usr/bin/openrmh-ircam` with the desktop file (from the same template as the
script), the 256 px icon, the udev rule in `%{_udevrulesdir}` (no scriptlet: systemd-udev's file trigger reloads
rules) and AppStream metainfo `io.github.junt506.openrmh_ircam` (launchable: `openrmh-ircam.desktop`). Runtime
`Requires` for what the library scan misses (qt6-qtdeclarative's QML modules, qt6-qtsvg). Bundled stb and
nlohmann/json are declared (`Provides: bundled(...)`) and their licences shipped. `packaging/linux/build-rpm.sh`
builds the RPM and source RPM of HEAD into `build/rpm/` without root and runs rpmlint (one filter, with its reason: no
man page for a desktop application). The CI job `rpm` builds it in `fedora:42`, requires rpmlint's "0 errors,
0 warnings", installs it in that clean container, starts it under xvfb and keeps the packages as an artifact. The
user manual PDF is not built by CMake, so it is not packaged (the About screen links to the online manual).

**Consequences.** Locally: rpmlint 0 errors, 0 warnings; installed in a clean `fedora:42` (podman) and started for
10 s without errors. COPR needs the owner's Fedora account (steps in docs/LINUX.md). Next: the AppImage, the
first-run camera-permission check.
## ADR-044 — Camera access: the first-run permission check (Phase 8) (2026-12-15)

**Context.** Handover §12: a first-run "Fix camera permissions" action that runs `pkexec`, for installs without the
RPM (the script, an AppImage). The P2's video node is usually open to the seat user already; the libusb-controlled
cameras (P3 family) need the udev rule, and a denied open only said "Permission denied" in the status line.

**Decision.** `CameraAccess` (app): a connect that fails with a permission error ("Permission denied",
"LIBUSB_ERROR_ACCESS", "Operation not permitted"; SourceCatalog::connectFailed) raises a notice. Its FIX CAMERA ACCESS
(Linux) runs `/usr/bin/pkexec /bin/sh -c '<script>'` that writes the rule built into the program (a resource copy of
packaging/linux/70-openrmh-ircam.rules) from a here-document in the command itself (not from a temporary file another
program of the user's could change before root reads it): with `umask 022`, into a temporary dot file in
/etc/udev/rules.d (udev ignores it; it gets the folder's SELinux type), chmod 0644, moved into place whole; then it
reloads the rules and replays the USB and video devices. The button waits (disabled) while the password is asked;
success or a cancel is a status line. Only a camera's failed connect is checked (not a file's). With the rule already installed (/etc or the RPM's /usr/lib), the
notice only says to replug the camera.

**Consequences.** The test runs the generated script as the user against a temporary path (udevadm stubbed) and
compares the written file with the shipped rule byte for byte; pkexec itself never runs in tests.
## ADR-045 — The physical temperature model for the P2 (Phase 5 core) (2026-12-15)

**Context.** The owner asked for correct physics (2026-12-15, PROGRESS open question 3). On pools 2, 4 and 5 (the P2
is pool 4) the original corrects the firmware's temperature linearly in °C: the factor is 1/τ (ε cancels), and ε only
shifts an offset, so a lower emissivity reads a warm object COLDER (D1); the distance is truncated to whole metres
(D2) and the atmosphere constants are rounded (D10).

**Decision.** `core/src/radiometry.*`: handover §6.1-6.5. In-band radiance W(T) is Planck's law integrated over
8-14 µm (Simpson, tabulated every 0.05 K from 100 K to 1600 K, linear interpolation; the inverse interpolates the
same table). The firmware value raw/64 K is taken as an apparent temperature for ε = 1, τ = 1 (§6.3, to check at
HC-3; Scene has firmwareEmissivity / firmwareReflectedC for when it is not). The FLIR atmosphere with exact constants
and the distance as a float. `core/src/temperature.*`: `ircam::pixelTemperature`, `framePixelTemperature`,
`roiAreaPixelInfo` and `temperatureAgc` replace the direct calls to the author's routines everywhere in core and the
app; with the Radiometric model and a pool 2/4/5 camera they read a 65,536-entry raw -> °C table built when the
camera's settings change (cached per thread, the four most recent kept), with the temperature correction added after.
Other pools, and the Original model, call the author's routines unchanged (core/legacy stays verbatim; its PIN tests
still pin it). The model is process-wide: the library starts with Original, the viewer selects Radiometric
(LiveSession), and Settings → THERMAL CAMERA CONFIGURATION has the switch (remembered; a stopped frame is read again
at once). The distance box takes tenths of a metre (0.1 to 100 m; the original 1 to 100 whole metres).

The owner asked for the physics, so it is the default now rather than after HC-3 (handover §13 Phase 5 step 2); the
switch keeps the original for comparison, and HARDWARE_TEST_REQUEST §8 checks it against a thermometer.

**Consequences.** Readings change (test diff: test_camera_config "applyChangesTheTemperaturesPhysically"; the
original's expectation stays in "applyChangesTheTemperatures" under the Original model). At the defaults (ε 0.98,
25.1 °C, RH 0.45, 1 m) a 36.6 °C firmware reading becomes 36.9 °C and 85 °C becomes 86.3 °C; at ε 0.5 they become
47.2 °C and 129.2 °C (the original: 36.2 °C and 84.9 °C at the defaults, 11.4 °C and 60.1 °C at ε 0.5). A second implementation (tests/tools/radiometry_ref.py:
the series form of Planck's integral and bisection) agrees with the C++ to 2 mK (port.radiometry_reference).
Per-element emissivity, the window term, spot size, drift and uncertainty (§6.6-6.10) are later steps.

Review (2026-12-15): the default is set by the viewfinder's `SessionStore::load` (not by every LiveSession: the
Widgets viewer keeps the original's formula); table keys compare bit for bit, so a NaN setting from a damaged RAW
file builds its table once; in the automatic range a physical-model camera is coloured linearly in temperature
between the bar's ends (`ircam::temperatureAgc`), since raw values are not linear in temperature there; distances
below 1 m are accepted only when the physical model reads the camera. Known limits: RAW files store the distance in
whole metres (the original's metadata), so a file recorded at 0.5 m plays back at 0 m (about 0.2-0.4 °C at 85 °C);
the FLIR transmission formula leaves its range at extreme settings (85 °C air, RH 1, 100 m) and is clamped.

## ADR-046 — The Windows installer of the Qt viewer (Phase 8) (2026-12-15)

**Context.** Handover §13 Phase 8.2: "Windows: new app installer next to the legacy one". CI built the Qt viewer on
Windows (windows-msvc) but nothing packaged it, and the exe was a console program.

**Decision.** `packaging/windows/stage.ps1` copies `ircam-viewfinder.exe` into `dist-qt\` and runs `windeployqt
--release --qmldir app/quick/qml --compiler-runtime --no-translations` (the Qt DLLs, the QML modules the viewer
imports, the plugins, `vc_redist.x64.exe`), then the manual (when built), LICENSE, NOTICE and the licences (Qt's
LGPL-3.0 and GPL-3.0 texts from `packaging/windows/licenses/`, directshow_camera, stb, nlohmann/json).
`packaging/windows/openrmh-ircam.iss` (Inno Setup 6): its own AppId, `Program Files\OpenRMH-IRCAM 4`, Start-menu
"IRCAM Thermal Viewer", runs the redistributable quietly; the original's `installer/setup.iss` is unchanged. On
Windows the viewer is a windowed program (WIN32_EXECUTABLE) with the author's icon. CI (windows-msvc): stage, start
the staged program for 10 s (offscreen; a missing DLL or QML module fails the job), build the installer, keep it as
the artifact `OpenRMH-IRCAM-4-windows-installer`.

**Consequences.** Nobody has run the viewer on a real Windows PC with a camera yet: HARDWARE_TEST_REQUEST §15 asks
the owner to. GitHub's Windows runners have no OpenGL 3.3, so the CI start check proves the files are complete,
not that the picture draws. Releases attach the installer once Phase 10 tags one.


## ADR-047 — Captures are rendered off screen (2026-12-16)

**Context.** Owner's deep test, §3: "the rail on the left side kinda glitches when recording (looks like it flickers)".
Reproduced in a nested KDE Wayland session filmed at 60 fps: during an As seen recording the rail was missing from one
frame in about ten. Each recorded frame was a `QQuickWindow::grabWindow` with the rail, the messages and the playback
bar made transparent for the grab; on Wayland those frames reached the screen (on X11 they do not, so no test saw it).

**Decision.** The live screen is rendered off screen by the scene graph (`QQuickItem::grabToImage`), and nothing shown is
changed. The messages and the playback bar live in an overlay outside the items captured; the colour bar moves there
while a capture leaves it out. A capture that does not come within a second (minimised) counts as none. The RAW snapshot
is of the frame on screen when S was pressed.

**Consequences.** No flicker, the app does not wait for each recorded frame, and menus or tooltips open over the image
are no longer in the video. Video frames are JPEG quality 98 rather than 90 (about three times the size, no visible
loss), compressed on two background threads and written in order. `app.viewfinder_scaled` runs the capture tests at 150 % display scaling.

## ADR-048 — The alarms' own sound, on by default (2026-12-16)

**Context.** Owner's deep test, §6: no sound at a trigger. Two causes: the switch was off (the original's default), and
`QApplication::beep()` is silent on KDE Wayland.

**Decision.** The app plays its own two-tone alert (made in code, `alert_sound.h`) with pw-play, paplay or aplay, else the
desktop's bell; on Windows the system's sound as the original. It sounds at the trigger, then every 2 s while any alarm is
triggered, never more often. On by default (a new settings key: the old one held the silent default); TEST SOUND plays it.

**Consequences.** A departure from the original's default, for an alarm that can be heard.

## ADR-049 — Tracking a moving camera, and each thing at its own outline (2026-12-16)

**Context.** The owner's standing complaint (2026-12-15) was that tracking is not accurate and points at irrelevant things.
Measured on the owner's own recording with `ircam-tracking-bench` (new columns): a handheld camera moves the picture 20-40
pixels a frame, while the tracker assumed at most 12; targets were shown with nothing there 23 % of the time; Moving
found almost the same targets as All; and a body cut off by the frame's edges was split or dropped.

**Decision.**
- **Camera motion compensation** (`camera_motion.h`, as in multi-object trackers such as BoT-SORT): the shift of the whole
  picture since the last frame, by block matching on reduced pictures with capped differences. Every track moves along
  first. The still background of Moving moves along when the shift is seen all over the picture; in a swing of more than
  10 pixels a frame, and three frames after, Moving waits.
- **Outlines** (`warm_regions.h`): a component tree (the linear MSER construction) replaces one threshold over the room's
  temperature with repeated splitting (ADR-022). A thing is the outermost region whose outline is sharp at its own level.
  Kept from ADR-022: a person is one object, clothes included; a person before a warm wall is the person. New: the room
  itself, with something cold in it, is not an object.
- **No lag:** a move of 6 pixels or more is followed at once, smaller ones (jitter) half way; the 80 ms easing of the
  outline and the dot is gone. **No ghosts:** after 3 frames unseen nothing is drawn on the image; the tile waits, dimmed.

**Consequences.** On that recording (Any, Hottest): box fit (IoU) 0.80 -> 0.94, aim 5.8 -> 3.6 pixels from the hot core,
ghosts 23 % -> 2 %, targets started 19 -> 13; Moving's share of tiles 0.78 -> 0.24 a frame. About 4 ms a frame, 10 at worst. One
recording is a small sample: the presets still need the owner's scenes. No temperature reading changes.

## ADR-050 — One dark look; the picture beside the colour bar; the 3D surface upright (2026-12-16)

**Context.** Pictures of every screen on the owner's recording showed three faults. The controls took the desktop's style
and colours, so on a light theme the switches' texts were dark on dark. The colour bar covered the picture's right side
while the margins stood empty. The 3D surface was drawn upside down, while its markers, read-out and mouse were upright:
they pointed at the wrong place (the test compared them with each other, not with the pixels drawn).

**Decision.** Qt's Fusion style with the app's palette (`Theme.controls`) on every window. With the fixed aspect ratio
the picture moves left, as far as its margins allow, to clear the colour bar; it is never made smaller. `SurfaceView`
mirrors its picture as `ThermalImageItem` does, and a test compares the MAX marker with the pixels on the screen.

**Consequences.** The app looks the same on every desktop. The picture is not exactly centred while the bar shows.

## ADR-051 — Checked against a thermometer (2026-12-16)

**Context.** The owner asked for better accuracy. On their recording the P2's data is clean: no stuck pixels, no stripes,
0.05 °C of noise a pixel. What is left is the camera's own absolute error (typically a degree or two for such cameras),
which only a reference can show. The original's Temperature Correction is a number added to every reading at the end.

**Decision.** Settings → CHECK AGAINST A THERMOMETER. The user aims the middle of the picture at something whose
temperature they know and types it. The app averages 5 x 5 pixels over a second, and works out what the camera should
have said of it under the emissivity, distance and air set now (`firmwareKelvin`). The difference corrects the camera's
own (apparent) temperature before the emissivity and the air are applied (`ApparentCorrection`), so a check on a taped
mug also holds for a wall of another emissivity. One point, or several within 15 °C: an offset; further apart: the
least-squares line. More than 15 °C off, or a slope more than 10 % from 1, is refused: that is the emissivity or the aim.
Remembered; a switch and CLEAR undo it. The physical model only (pools 2, 4 and 5).

**Consequences.** Readings change only after a check. The correction also applies to recordings played back, as made by
the same camera: switch it off for another camera's files. It is as good as the thermometer, the emissivity typed, and
a target that fills more than the middle of the picture. The owner's mug test (HARDWARE_TEST_REQUEST §8) is its first use.
The settings page is wider (1000) and a test checks that its rows fit it.

Found by this feature's test on Windows: the viewer named no organisation, and without one Qt keeps no settings there at
all. `SessionStore::nameApplication` names one on Windows; on Linux the settings file stays where it was.

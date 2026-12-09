# HANDOVER: OpenRMH-IRCAM → cross-platform (Fedora 42 + Windows) thermal viewer for the Thermal Master P2

**For:** Claude Code (Opus 5.5), running in VS Code on Fedora 42.
**Owner:** qewave (GitHub `junt506`).
**Working folder:** `/home/qewave/Projects/thermal` (this file lives there).
**Written:** 2026-12-09, from a full read of the upstream source plus research into the camera, Linux USB video and thermography.

You are taking over a long-running engineering project. Read this whole file before you do anything. Then follow §13 (the phased plan) from the top. Keep going phase after phase without waiting for the owner. Stop only at a **HARDWARE CHECKPOINT** (§14), or when a step needs `sudo` or a decision only the owner can make.

---

## 0. The owner's goals, in their words, turned into requirements

The owner's friend, Rune Mark Hansen, released his program *IRCAM Thermal Viewer* as open source so that people could "make something better out of it that he never could". The owner wants to build on **that exact code**, not start a new program from scratch.

| # | Requirement | What it means for you |
|---|---|---|
| R1 | Keep every existing feature | Use the parity checklist in §4 as a contract. Nothing is removed. A feature can only be replaced by something that does strictly more. |
| R2 | Works flawlessly on **Fedora 42** (the owner's only OS) | You will run it natively on Linux. Wine is not the answer (see §3). |
| R3 | Keep **Windows** working | The current Windows build and release must keep building in CI at every commit, until the new cross-platform app reaches parity and replaces it on Windows too. |
| R4 | Live view as smooth as possible | See §7: a capture thread, a lock-free hand-off, GPU colour mapping, frames paced to vsync, and measured latency. |
| R5 | Temperature measurement as accurate as possible | See §6: radiometric maths done properly (band radiance, emissivity, reflected temperature, atmosphere), stability features, and verification against a reference thermometer. |
| R6 | Keep all colour palettes and filters | All 52 palettes, inversion, the dual palette, sharpening, Enhanced and ULTRA resolution, and focus assist (§4). |
| R7 | Zoom in with great quality | See §8: high-quality GPU upscaling for display, with measurements always taken from native sensor data. |
| R8 | Installable on a laptop (both OSes) | See §12: RPM and AppImage for Linux, the installer and portable zip for Windows. |
| R9 | Continuous, non-stop project | See §14: a progress ledger, small verified commits, and stopping only for physical tests. |
| R10 | Later: electronics work, research, maybe AI | Design a clean core library with a C API and Python bindings, plus data export (§13 Phase 9). |

---

## 1. Ground rules (read twice)

1. **Respect authorship.** Rune Mark Hansen's code keeps his headers, his `RMH_` naming style and his `Module_Action` function names. Upstream `NOTICE.md` explains attribution, so keep it accurate and add a section for this fork. New files get `SPDX-License-Identifier: MIT` plus your copyright line ("Copyright (c) 2026 qewave and contributors").
2. **Licence:** upstream applies **MIT** with Rune Mark Hansen as copyright holder. He announced a free-for-all release but named no licence; the community repo chose MIT. Keep MIT. The third-party licences that matter:
   - OpenCV: Apache-2.0. Its bundled FFmpeg DLL on Windows is LGPL and must stay a separate DLL.
   - GLFW: zlib. GLEW: BSD/MIT.
   - **Qt 6: LGPLv3.** Link it dynamically, ship the licence text, and don't statically link Qt into release binaries.
   - libusb: LGPL-2.1, also dynamic.
   - **The DirectShow camera layer is third-party MIT code.** `src/ds_camera*`, `abstract_ds_camera.*`, `camera_device.*`, `uvc_camera*`, `ds_grabber_callback.*`, `ds_video_format.*`, `ds_libs_setting.h` and `cv_mat_convertor.*` come from **kcwongjoe/directshow_camera** (<https://github.com/kcwongjoe/directshow_camera>, MIT, "Copyright (c) 2020 Ka Chun Wong"). Upstream `NOTICE.md` lists these files as "origin not stated". I checked: `uvc_camera.cpp` differs from that repo's commit `a19fde8` (2024-02-23) by about 28 diff lines, all of them upstream's additions (`forceExpectedFrameBufferSize`, the `maxBytes` bounds check). MIT requires keeping that copyright and permission notice. In Phase 0, add a `NOTICE.md` entry for it and a `third_party/directshow_camera/LICENSE`. Ship the licence text with Windows builds. Telling the upstream maintainers is the owner's call, so ask at HC-0.
   - **Do not copy code** from repositories with no licence. `ErikAllanKincaid/ThermalCamera` has none, so you may use the *facts* it documents (frame layout, USB IDs) but not its code.
   - MIT or Apache-2.0 prior art may be read and, with attribution, adapted: `LeoDJ/P2Pro-Viewer` (MIT), `bigtimer-dev/ircam-linux` (MIT), `ferrolho/thermal-master-viewer` (Apache-2.0).
3. **Never push to, or open PRs against, `Cyclotronic/OpenRMH-IRCAM`** unless the owner explicitly asks. Work only on the owner's fork.
4. **Behaviour-preserving first, improvements second.** Every change to temperature output must be visible in a test diff. Upstream's rule: "a refactor that moves results is a bug".
5. **Never fake hardware results.** If something can only be confirmed with the camera, write it as an open item for a hardware checkpoint. Don't claim it works.
6. **No sudo on your own.** Gather every command that needs root into one block for the owner (Phase 0 checkpoint).
7. **Small, verified commits** on feature branches, merged to `main` only when CI is green. Use Conventional Commit messages.

---

## 2. What you are starting from (verified facts)

### 2.1 The upstream repository

- URL: <https://github.com/Cyclotronic/OpenRMH-IRCAM>. Latest release `v3.0.0-community.5` (2026-09-30), plus PR #4 (P3/THOR001 RAW fixes).
- **Language and stack:** one **C++/CLI** executable. Every file is compiled with `/clr`. The UI is **WinForms** on .NET Framework 4.7.2. Rendering is **OpenGL through WGL** inside WinForms panels. Camera access is **DirectShow** (`ds_camera*`, `uvc_camera*`, `camera_device*`), plus **WinUSB** for the Thermal Master P3 (`p3_winusb_camera.*`). Image processing uses OpenCV 4.9.0 plus the author's own routines.
- **Build:** Visual Studio 2022 (`src/IRCAM Thermal Viewer.sln/.vcxproj`). `scripts/fetch-deps.ps1` downloads OpenCV, GLFW, GLEW and C++/WinRT, `scripts/build.ps1` builds, and `installer/setup.iss` is the Inno Setup installer. CI is `.github/workflows/build.yml` on `windows-2022`, which also builds the manual PDF (pandoc + Typst).
- **Tests (Python, standard library only):**
  - `tests/static/check_source.py`: pool/camera switch coverage, encoding damage, SPDX headers.
  - `tests/tools/ircam_raw.py`: a **second implementation of the decode path**, pools 1–4, which reads RAW snapshot PNGs.
  - `tests/check_fixtures.py`: replays hardware captures.
  - `docs/HARDWARE-VALIDATION.md`: how to capture fixtures. Reuse it.
- **Docs worth reading first:** `docs/DEVELOPER-GUIDE.md` (frame path, threads, adding a camera), `docs/ARCHITECTURE.md`, `docs/SUPPORTED-CAMERAS.md`, `docs/manual/manual.md` (the user manual, which is the best feature spec).
- Big files: `RMH_Application_ThermalViewer.cpp` (~4.9k lines), `RMH_ThermalCameraSupport_Library.cpp` (~4k), `RMH_OpenGL_Winforms.h` (~3.9k), `MainGUI.h`, and `RMH_CustomColorPalette_Resources.h`, which holds the 52 palettes as `unsigned short [3][16384]` tables.

### 2.2 Runtime design (from `docs/DEVELOPER-GUIDE.md` and the source)

- Three loops, defined in `MainGUI.h`:
  - `VideoStreamThread_DoWork` (BackgroundWorker) runs `RMH_ThermalViewer_ImageProcessingSequence()` and then sleeps 1 ms.
  - `SecondaryProcessingThread_DoWork` does the ULTRA-resolution bilinear upscale.
  - `MainGUIUpdateTimer_Tick` is a **5 ms WinForms timer** that draws everything.
- Threads coordinate through plain `bool` flags (`ThreadDataReadyFlag`, …) with **no locks or atomics**. That is a data race and a source of stutter.
- Frame path: `ReadFrameRaw` → `ConvertYUY2To14BitThermalDataArray` (bytes → uint16, plus appended max/min/centre) → `ReadCalFrameMetaData` → AGC to grayscale (`LinearAutomaticGainControlTemp/Raw`) → optional unsharp mask → palette mapping on the **CPU** → OpenGL texture upload → draw overlays → `SwapBuffers`.
- Cameras are picked **by DirectShow friendly name**, not by USB ID. The user must choose the exact model.

### 2.3 The camera: Thermal Master P2

Product page: <https://thermalmaster.com/products/thermal-master-p2>.

| Property | Value | Source / confidence |
|---|---|---|
| Sensor | 256×192 VOx microbolometer, 12 µm pitch, NETD ≤40 mK @25 °C, F/1.0 | Product page (high) |
| Marketed "512×384 X³IR" | Vendor **software** super-resolution, not optical resolution | Product page and reviews (high) |
| Range / accuracy | −20…600 °C advertised, ±1.5 °C (or %) | Product page (medium; the page contradicts itself) |
| USB ID | **`3474:4281`** (Raysentek / Thermal Master) | ErikAllanKincaid/ThermalCamera README and udev rule (high; confirm with `lsusb`) |
| Linux driver | Standard UVC, so in-kernel `uvcvideo`. **Two V4L2 nodes**: index 0 is capture, index 1 is metadata | Same (high) |
| Video format | **YUYV 4:2:2, 256×386, 25 fps** | Same, and matches upstream Pool 4 `256×386` (high) |
| Frame layout | Rows 0–191: 8-bit firmware image. Rows 192–193: sync/info (row 193 is a fixed `FF 00 FF 00…` marker). **Rows 194–385: 256×192 little-endian uint16 raw values** | Same, and matches upstream `FrameHeightPixelOffset = 194` (high) |
| Raw → temperature | `T[°C] = raw / 64 − 273.15`, so the firmware outputs temperature in 1/64 K. **NUC is done by firmware** | Upstream Pool 4 (`raw*0.015625−273.15`) and ErikAllan (high) |
| Upstream list entry | **"Thermal Master P2"**, index 18, **Pool 4**, Windows name `"Camera"` | `RMH_SupportedIRCameras_Resources.h` |
| Shutter/NUC trigger on Pool 4 | **Not implemented upstream** ("Not Supported"). The firmware auto-shutters | Source (high) |
| High/low range switch on Pool 4 | **Not implemented upstream** (empty `case`). The advertised 600 °C implies a high-gain mode exists, but the command is unknown | Source (high); command unknown |
| Vendor command channel | Unknown for 3474:4281. Candidates: (a) a UVC Extension Unit (XU) that carries InfiRay "IRCMD"-style commands, like the P2 Pro (`0BDA:5830`, vendor requests `0x41/0x45`, `wIndex 0x78`, registers `0x9d00/0x1d08/0x1d10`, shutter, `prop_tpd_params` gain select); (b) a P3-style 18-byte CRC16 command (`0x012F/0x0041` gain, `0x0136/0x0043` shutter) | Hypotheses. Investigate in Phase 6 **read-only first** |
| Not the same camera | P2 **Pro** (`0BDA:5830`, 256×384, Pool 2); P2 **Max** (`3474:42b2`); P3 (`3474:45A2`, vendor bulk, Pool 5) | Make sure the code never confuses them |

**Physics consequence:** the P2's raw value is already a temperature that the firmware computed with its *own* emissivity and ambient assumptions (probably ε = 1 or a firmware default; **unverified**). Every host-side correction must first turn that value back into **apparent radiance** and correct in radiance space (§6). Verifying what the firmware assumes is hardware checkpoint HC-3.

### 2.4 Prior Linux work you should study (don't merge it blindly)

- `bigtimer-dev/ircam-linux` (MIT, last updated 2026-12-01): a **Python + GTK4/libadwaita rewrite** of this app, using V4L2 and libusb. It covers pools 1–6, 52 palettes and a feature map, and has udev rules. It is **not** the friend's C++ code, and its P2 support is not stated as hardware-tested. Use it to cross-check feature behaviour and Linux quirks, not as the base.
- `bigtimer-dev/openrmh-ircam-linux`: runs the Windows exe under a **patched Wine**. It proves interest but isn't a path to a smooth native app.
- `ErikAllanKincaid/ThermalCamera`: P2 on Linux facts (above). **No licence, so don't copy code.** It also reports that **ffmpeg 7.x breaks this camera**, which is another reason to read V4L2 directly.
- `LeoDJ/P2Pro-Viewer` (MIT): the P2 Pro vendor command protocol.
- `ferrolho/thermal-master-viewer` (Apache-2.0): the P3/P1 vendor protocol over WebUSB.

---

## 3. Architecture decision (already made; carry it out)

**C++/CLI and WinForms cannot run natively on Linux.** Mono does not support mixed-mode C++/CLI assemblies, and Wine is fragile with USB video. So:

**Decision: keep the author's native C++ and make it portable. Swap only the platform layers.**

```
┌───────────────────────────────────────────────────────────────┐
│ app/ (Qt 6 Widgets + QOpenGLWidget) – new cross-platform UI   │  replaces WinForms 1:1, then improves
├───────────────────────────────────────────────────────────────┤
│ render/ (OpenGL 3.3 core / GLES-compatible shaders)           │  ports RMH_OpenGL_* drawing logic
├───────────────────────────────────────────────────────────────┤
│ core/ libircam_core (pure C++20, no OS headers, no /clr)      │  the author's maths, palettes, LUTs,
│   decode • radiometry • AGC • filters • palettes • ROI/line   │  analysis, recording and session formats,
│   stats • alarms • triggers • logging • RAW snapshot/AVI I/O  │  extracted from RMH_*.cpp with names kept
├───────────────────────────────────────────────────────────────┤
│ camera/ ICameraBackend                                        │
│   Linux: V4L2 (mmap, ioctl) + UVC XU ioctl + libusb (vendor)  │
│   Windows: existing DirectShow layer (wrapped) + WinUSB (P3)  │
│   Replay: RAW snapshot PNG / RAW AVI / synthetic generator    │
└───────────────────────────────────────────────────────────────┘
```

- **Why Qt 6:** native on Fedora 42 (Wayland and X11) and Windows. It has docking, context menus, dialogs, and settings widgets that map one-to-one onto WinForms concepts, plus a mature OpenGL widget, high-DPI support and a good packaging story. The LGPL is fine with dynamic linking. Dear ImGui + GLFW was considered: it is faster to prototype but poorer for a desktop app with 17 windows and many dialogs.
- **Why not a rewrite:** the owner wants the friend's code. The core keeps his routines, names, tables and file formats, and only replaces `System::*` and WinForms types with standard C++.
- **Build system:** CMake + Ninja, with presets for `linux-gcc-debug`, `linux-gcc-release`, `windows-msvc-release` and `linux-asan`. Keep the old `.vcxproj` building untouched (legacy target) until Phase 10.
- **Repo layout (new):** `core/`, `camera/`, `render/`, `app/`, `tools/`, `tests/` (keep upstream's), `packaging/{linux,windows}/`, `docs/`. Leave the legacy `src/` in place until the parity sign-off.

---

## 4. Feature parity contract (every item must exist in the new app)

Build this as `docs/PARITY.md`, a checklist with a column per OS and "verified by" notes. Source references are given so you can find the code.

**Cameras and connection**
- [ ] Camera list with all 27 entries: Snapshot Analysis, Recording Analysis, and every model in `SupportedCamerasModelNames`, sorted alphabetically but keeping **fixed indices**, because saved sessions store them.
- [ ] Pools 1–6 (`RMH_ThermalCameraSupport_Library.cpp`): YUY2 decode, metadata, LUT (pools 1/3), per-pixel formula (2/4/5), deci-Kelvin (6), the NUC map for pool 3, setZoom vendor commands for pools 1/3, P3 WinUSB (5), and the THOR001 forced frame size (6).
- [ ] Connect / disconnect / disconnection detection, FPS readout, and the status/info message panel.
- [ ] Temperature range switch (where supported) and **Calibrate (NUC)**, plus auto-calibration on a timer and on temperature drift (`AutoShutterCalTimerCallbackHandler`, `TempDriftBasedCalTimerCallbackHandler`).
- [ ] Camera configuration panel: temperature correction, ambient, reflected, humidity, emissivity, distance. Read, set, write to camera and save to camera where the pool supports it (`Read/Write/SaveConfigParametersToCamera`).
- [ ] Calibration settings: read detector, core and shutter temperatures, and calibration values 0–5.

**Live view (manual §4)**
- [ ] Run/Stop and single trigger.
- [ ] Max, min and centre labels.
- [ ] Up to **10 spot points** (TM1–TM10), **5 lines** (max/min/avg along the line), **10 ROIs** (max/min/avg). All movable and resizable.
- [ ] Mouse-cursor temperature with X/Y.
- [ ] **Dual-palette box** (movable, resizable overlay palette).
- [ ] **Split view with zoom window** (`RMH_LiveView_ZoomWindow.h`) and a draggable border.
- [ ] **ULTRA resolution** (bilinear upscale, secondary thread), **Enhanced resolution** (in the source this only switches the live texture from `GL_NEAREST` to `GL_LINEAR`, via `RMH_OpenGL_EnableTextureLinearInterpolation`), **sharpening** (Gaussian unsharp: strength and deviation), **focus assist**, plus the median, Gaussian 3×3 and Laplacian filters in `RMH_ImageProcessing_Library`.
- [ ] Fixed-aspect-ratio mode.
- [ ] Rotate CW/CCW, including rotation by mouse wheel.
- [ ] Palette inversion.
- [ ] Label backgrounds on/off, element colours, element rendering order, undockable tools panel, show/hide colour bar and tools.
- [ ] Context menus, including delete one or all elements, "Bring To Front" / drawing order, crosshair colours (passive, selected, max, min, centre), and label colours and backgrounds.
- [ ] Camera configuration: "Recover default camera temperature settings" button.
- [ ] Units: °C, °F, K.
- [ ] Every hotkey from manual §4.1.3: `1–9`, `A C F H K M N O P Q R S T U V X Y`.
- [ ] Statistics window: name, size, FPS, frame count, max/min/avg/span, range usage, drift and drift error, cal values, "always in front".

**Palettes (manual §4.7)**
- [ ] All **52** palettes, in this order: Parula, Turbo, Jet, HSV, Hot, Cool, Spring, Summer, Autumn, Winter, Gray, Bone, Copper, Pink, DarkHot, ColdSpot, ColdHotSpot, BlackRed, Inferno, Magma, Plasma, Lava, LavaHT, InfiRay, BowHC, RainHC, RainHT, Iron, Viridis, Tesla, Helix, Grey10, GreyRed, Iron10, Medical1, Medical2, MidGrey, Prism, Rain, Rain10, DarkRed, Lambda, InfernoEX, IsoRainBow1, IsoRainBow2, IsoTropic, UAVFlying, SpectrumHot, Epsilon, EmissivityMap, AllWhite, AllBlack.
- [ ] Each must be **bit-identical** to the 14-bit tables, verified by a test.
- [ ] Three palette roles: Live, Dual, and ColorBar-background.
- [ ] **Custom Palette Creator.** Note: in the released source, `ColorPaletteCreator.h` is an **empty 100-line form that nothing opens**. The README and manual mention a creator, but it was never built. Treat it as a **new feature** (Phase 9): a gradient-stop editor that saves 16384-entry palettes in the same format as the built-ins, plus import/export. Don't report it as a lost feature.

**Colour bar and histogram (manual §5, §6)**
- [ ] Auto, manual, manual-high and manual-low range.
- [ ] Set-range dialog, mouse-wheel range with a step size of 0.1–10.
- [ ] Max/min palette range sliders (arrows) and "full palette range adjustment".
- [ ] Centre-temperature arrow, out-of-range indicators, tick count.
- [ ] Histogram: source (frame, zoom window, ROI n, line n, "Live View Spectrum" / "Line n Spectrum" / "ROI n Area"), show full palette vs ranged palette, bin count, palette follows live or dual, palette-range permission.

**Plots and analysis (manual §7, §8, §10, §11)**
- [ ] **3D surface plot**: polygons, points or lines; point/line size; Z scale; reset view; snapshot; mouse and touch manipulation.
- [ ] **2D measurement plot**: 10 data sets (sources: max, min, avg, centre, TM1–10, line 1–5 max/min/avg, ROI 1–10 max/min/avg, cursor, camera drift), line width and colour, ticks, grid, border, cursor label, clear.
- [ ] **Emissivity table** (`RMH_EmissivityTable_Resources.h`): double-click applies the value.
- [ ] **Snapshot** (PNG of the panel, optional whole panel) plus a **RAW snapshot PNG** (`SnapShotRAW_*.png` with the `IRCAM.RA` metadata row). This format must stay **byte-compatible** in both directions.
- [ ] **Recording** (processed AVI) plus a **RAW recording** (`RAWRecording_*` AVI with a metadata row), and the recording frame rate.
- [ ] **Recording Analysis** with playback controls (`VideoPlayBackTools`).
- [ ] **Snapshot Analysis.**
- [ ] **Full-frame temperature CSV** with the delimiter choice; the MATLAB examples must still read it.
- [ ] **Data logging** sessions (interval, duration, delimiter, start/stop, hotkeys M/N).
- [ ] **Temperature alarms**: 5 alarms with source, Above/Below/Window, thresholds, trigger events, interval, per-alarm "Trigger Event Reset" buttons, trigger sound (Windows `SystemSounds::Hand`; on Linux use `QSoundEffect` or libcanberra), and status.
- [ ] **General/periodic triggers**: 5 triggers. Events: none, start/stop logging, start/stop recording, snapshot, frame CSV; option to disable after the first trigger.
- [ ] **Save/restore session** (`RMH_Application_SaveSession`), including camera index, colours and settings. It must **load sessions saved by the Windows app**. The format is a plain CSV text file of 81 lines (`_SavedSessionCSVFileLineLength`), stored in the Windows **My Documents** folder. On Linux, store it under `$XDG_CONFIG_HOME/OpenRMH-IRCAM/` and offer "Import Windows session".
- [ ] Screen-capture tool button. Windows: launches a Microsoft Store app by package family name (`_MicrosoftStore_SnippingTool`) as today. Linux: the `xdg-desktop-portal` Screenshot/ScreenCast portal, which works on GNOME Wayland.
- [ ] User Guide button (opens the PDF manual), Welcome and Splash screens, About information.

Anything you find in the code that is missing from this list, **add to the list**. Grep every `ToolStripMenuItem`, `Button`, `CheckBox` and `KeyDown` handler in the `*GUI.h` files and `MainGUI.h` and reconcile them.

---

## 5. Defects found during review (fix with tests; each fix must be visible in a test diff)

1. **Emissivity is not applied to the measured signal for Pools 2/4/5** (`RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable`, pool 2/4/5/6 branch). Work it through: `ObjectEnvirTempCorrectionFactor = (1/(ε·τ·σ))·(σ·ε) = 1/τ`, so the measured term is **not divided by ε**. Reflected and ambient terms are subtracted **linearly in °C**, without the T⁴ / radiance relationship. The result is that changing emissivity only shifts an offset, which is physically wrong. → Replace with the radiance-domain model in §6. Keep the old function available as `legacy` for A/B comparison.
2. **Distance is truncated to whole metres.** `DistanceSetting` is a `float`, but `CalAtmosphericWaterVaporAttenuation(double, unsigned short)` takes `unsigned short`, and the RAW recording metadata stores `unsigned int CameraDistanceSetting`. So 0.3 m becomes 0 m. → Use `double` everywhere. Keep the file format readable and add a versioned float field.
3. **Pool 6 is missing from `ReadPixelTemperature`'s 2/4/5 case comments, and pool 4's range/NUC cases are empty.** Implement them after Phase 6 discovery, or show a clear "camera does this automatically" message.
4. **Unsynchronised cross-thread flags** (`ThreadDataReadyFlag`, `IRCamera.ConnectedFlag`, the UltraResolution flags). → Use `std::atomic` and a triple buffer (§7).
5. **Polling loops with `Sleep(1)` and a 5 ms UI timer.** These burn CPU and add jitter. → Use a blocking V4L2 `DQBUF` / `poll()` and vsync-driven rendering.
6. **The ULTRA/Enhanced upscale runs on 8/16-bit AGC grayscale on the CPU** (bilinear). That is low quality and slow. → GPU shader (§8).
7. **The camera is matched by friendly name only** ("Camera" and "USB Camera" are ambiguous). → Match by USB VID:PID on both OSes (Windows: the device path contains `VID_3474&PID_4281`; Linux: sysfs). Fall back to names.
8. Check for integer overflow in the centre-pixel index and similar maths for every sensor size (one such bug was already fixed for 640-wide sensors).
9. **RAW recordings are uncompressed AVI written by OpenCV with FOURCC `RGBA`** (`RMH_AnalysisMode_Routines.cpp:215`), with one extra metadata row. Processed recordings use `MJPG`. OpenCV/FFmpeg on Fedora may not write or read raw `RGBA` AVI identically. → Implement a small **native RIFF/AVI reader and writer** for RAW recordings in `core/`, byte-compatible with files from the Windows build (test with a Windows-made file from CI). Keep OpenCV only for the processed MJPG video. The metadata row also stores **distance as a 16-bit integer** (bytes 36–37), which confirms defect 2. Add a versioned float field after byte 38.
10. `RMH_IRThermalCamera_CalAtmosphericWaterVaporAttenuation`: the constants are rounded versions of the FLIR model (α1 = 0.006569, α2 = 0.01262, β1 = −0.002276, β2 = −0.00667, X = 1.9). Use the full constants and validate τ against published values. This is minor at short range.

Add any further defects you find to `docs/DEFECTS.md`, with file, line, impact and the test that pins them.

---

## 6. Temperature accuracy: the physics to implement

### 6.1 Measurement equation (radiance domain)

The total radiance the camera receives in its band is

```
W_tot = ε·τ·W(T_obj) + (1−ε)·τ·W(T_refl) + (1−τ)·W(T_atm)
⇒ W(T_obj) = [ W_tot − (1−ε)·τ·W(T_refl) − (1−τ)·W(T_atm) ] / (ε·τ)
⇒ T_obj = W⁻¹( … )
```

This is the standard thermography measurement formula; see the FLIR "measurement formula" reference. Here `W(T)` is **in-band radiance**, not σT⁴. Stefan–Boltzmann (whole spectrum) is only an approximation for a camera that sees about 8–14 µm.

### 6.2 Band radiance model

Use the Planck/Sakuma–Hattori form, as FLIR uses it:

```
W(T) = R / (exp(B / T) − F)      (T in kelvin; O offset applies to raw counts only)
T(W) = B / ln(R / W + F)
```

For the P2 there is no factory R/B/F. Compute `W(T)` by **numerically integrating Planck's law over 8–14 µm** (default band; make the band a setting), with an optional spectral response curve, into a 1-D table over −40…700 °C at 0.01 K steps. Invert it by monotone interpolation. Unit-test the inversion round trip to under 1 mK.

### 6.3 Turning P2 raw values into W_tot

P2 raw values are firmware temperatures: `T_app = raw/64 − 273.15`. Assume (and verify at HC-3) that they are *apparent* temperatures for ε = 1 and τ = 1. Then `W_tot = W(T_app + 273.15)`, the correction above is applied, and the result is `T_obj`.

If HC-3 shows the firmware applies its own ε₀ ≠ 1, first undo it: `W_tot = ε₀·W(T_fw) + (1−ε₀)·W(T_refl0)`. Make the firmware assumptions (ε₀, T_refl0) configurable constants in the camera profile.

### 6.4 Speed

Build a **65,536-entry LUT `raw → T_obj`** whenever ε, T_refl, T_atm, RH or distance changes. The sensor only produces 16-bit codes, so per-pixel maths is a table lookup. Rebuild it on a worker thread and swap it in atomically.

### 6.5 Atmosphere

Use the FLIR two-term model:

```
H₂O = RH · exp(1.5587 + 0.06939·T − 0.00027816·T² + 0.00000068455·T³)    (T in °C, RH 0–1)
τ   = X·exp(−√d·(α1 + β1·√H₂O)) + (1−X)·exp(−√d·(α2 + β2·√H₂O))
```

X = 1.9, α1 = 0.006569, α2 = 0.01262, β1 = −0.002276, β2 = −0.00667, d in metres as a **float**. Clamp τ to (0, 1].

Add an optional **external window/lens** term (IR window or macro lens): emissivity/transmission τ_win and temperature T_win.

### 6.6 Per-measurement emissivity

Every spot, line and ROI can override the global ε and T_refl, for example black tape = 0.95 next to bare copper. The emissivity table click applies to the selected element or to the global value.

Store the per-element ε in sessions and in the RAW metadata (versioned).

### 6.7 Spot size: what the camera can actually resolve

- Compute IFOV = pixel pitch / focal length. Read the FOV and focal length from the device or a profile; **measure the FOV at HC-2**.
- Show the **measurement spot size at the set distance**.
- Warn when an ROI or spot target is smaller than **3×3 pixels**. Guidance: a target should cover at least 3×3 pixels for a valid reading and about 10×10 for full accuracy (slit-response function).
- For electronics at close range, show "minimum resolvable feature ≈ N mm at d".

### 6.8 Stability and drift

- **Warm-up indicator:** track frame-mean drift. Flag readings as "settling" for the first ~5–10 minutes or until drift is below a threshold.
- Show the time since the last NUC/shutter event. Detect shutter events from frozen frames or a sudden offset in metadata.
- Keep the existing auto-calibration (on a timer or on drift) wherever a trigger command exists.
- Optional **reference-target offset correction:** the user marks a region of known temperature (black tape on a thermocouple, or an ice-water/boiling-water bath) and the app solves a per-session offset and gain. This is two-point calibration.
- Store calibration profiles per camera serial, in `~/.config/OpenRMH-IRCAM/` (Linux) or `%APPDATA%` (Windows).

### 6.9 Noise

Measure NETD-like temporal noise per pixel: the standard deviation over N frames of a static scene. Show it in Statistics. For noise reduction:

- **Temporal:** a motion-adaptive recursive average (EMA whose weight drops where |Δ| exceeds k·σ). It is applied to **both** the display and, if enabled, the measurement data. Measurement smoothing is **off by default** and is shown in the UI when on.
- **Spatial:** bilateral, guided or non-local-means filtering for **display only**.
- **ROI stats:** report mean, max, min, **σ**, and the 95th/5th percentiles. Max is noise-biased, so offer "max of 3×3 mean".

### 6.10 Uncertainty readout

Optionally show ± uncertainty per measurement, propagated from ε uncertainty (user-supplied, default ±0.02), T_refl uncertainty, sensor noise and the vendor accuracy (±1.5 °C or ±1.5 %). For example: "84.2 °C ± 2.1".

### 6.11 Verification (automated)

- Synthetic radiometric scenes with known T_obj, ε, T_refl and τ go through the LUT; recover T_obj to within 0.01 K.
- Regression fixtures replay upstream `tests/fixtures` and new P2 captures.
- Extend `tests/tools/ircam_raw.py` to pools 5/6 and to the new physics, so a second implementation keeps checking the C++.

---

## 7. Live view smoothness

- **Capture thread (Linux):** open `/dev/videoN` for the node whose sysfs `index == 0` and whose VID:PID matches. `VIDIOC_S_FMT` YUYV 256×386 @ 25 fps, `VIDIOC_REQBUFS` 4–6 **mmap** buffers, `STREAMON`, then `poll()` and `DQBUF` → copy or convert → `QBUF`.
  - Never use OpenCV `VideoCapture` or FFmpeg for the radiometric stream. They convert YUYV to BGR and destroy the 16-bit data, and ffmpeg 7 is reported to break this camera.
  - Use V4L2 buffer timestamps (`CLOCK_MONOTONIC`) to measure true frame intervals and dropped frames.
- **Hand-off:** a lock-free **triple buffer** of decoded `uint16` frames plus metadata (sequence number and timestamp). Processing never blocks capture, and rendering always takes the newest frame.
- **Processing thread:** decode → LUT temperatures (float32 frame) → stats, ROIs and alarms. Use SIMD (`-O3 -march=x86-64-v3` with a runtime dispatch fallback, or Highway/xsimd). Budget: under 2 ms per 256×192 frame on a laptop CPU.
- **GPU:**
  - Upload raw `uint16` as `GL_R16` (or `GL_R32F` temperatures) with persistent mapped PBOs.
  - AGC, palette mapping, inversion, dual-palette box, sharpening and upscaling all happen **in fragment shaders**. The palettes are 16384×1 RGB16 textures, so all 52 are kept bit-exact.
  - Overlays (labels, ROIs, lines) are drawn with Qt's QPainter on top, or as instanced GL primitives.
- **Pacing:** render on vsync (`QOpenGLWidget` update driven by the frame arrival, coalesced). The camera is 25 fps and the display is 60–144 Hz: show each new frame immediately, and never duplicate work.
  - Optional *display-only* motion-compensated frame interpolation can come later. It is off by default and is never used for measurement.
- **Targets:** glass-to-glass latency under 60 ms, with a **dropped-frame counter at 0** in a 10-minute run. The UI stays responsive (input-to-photon under 16 ms at 60 Hz) and CPU use is under 10 % of one core.
  - Ship `--bench` and an on-screen perf HUD (capture interval jitter, processing ms, render ms, dropped frames).
- **Windows:** keep the DirectShow path first, then evaluate Media Foundation (`IMFSourceReader`, which delivers YUY2 untouched) if DirectShow jitter is measurable.

---

## 8. Zoom quality

1. **Two kinds of data, never mixed.**
   - **Measurement data:** native 256×192 temperatures. A spot reads a single pixel or a bilinear sub-pixel interpolation *of temperatures*. ROI and line statistics come from native pixels.
   - **Display data:** can be upscaled any amount.
2. **GPU upscalers**, selectable, for the main view, the split-view zoom window and the ULTRA/Enhanced modes:
   - nearest (for pixel-peeping);
   - bilinear (what the code does today);
   - **bicubic (Catmull-Rom)**;
   - **Lanczos-3**;
   - an **edge-directed** upscaler (e.g. a NEDI/EASU-style pass, i.e. AMD FSR1 EASU+RCAS, which is MIT-licensed) followed by a mild sharpen.
   - Upscale the **temperature/grayscale field before palette mapping**, then map the palette. That avoids colour fringes.
3. **Multi-frame super-resolution** (optional, "SR+" mode, a later phase): register 8–16 consecutive frames with sub-pixel phase correlation (natural hand jitter gives sub-pixel shifts), then shift-and-add / robust fusion onto a 2× grid. Use it on static scenes, which suits electronics on a bench. Label it clearly as display-only.
4. **Learned SR** (optional, Phase 9): an ONNX Runtime model (an ESPCN/FSRCNN-class model, small and real-time) trained on thermal data. It runs on the CPU, or on the GPU if available. Display only, with a provenance label in exported images.
5. **Image clarity pipeline (display only; each stage toggleable, with sensible defaults, and benchmarked):**
   - **Fixed-pattern / stripe noise removal:** column and row offset estimation from a temporal median of the high-pass signal, the classic microbolometer "rain" fix.
   - **Digital Detail Enhancement (DDE):** split the 16-bit field into base and detail layers with a guided or bilateral filter. Compress the base with a histogram-based mapping (plateau histogram equalisation) and boost the detail layer adaptively, gated by noise σ. This is how commercial cameras make 256×192 look crisp. Replaces nothing: AGC linear stays available.
   - **CLAHE** on 16-bit data as an alternative tone mapper (OpenCV `createCLAHE` on 16-bit, or a GPU version).
   - **Adaptive sharpening** (RCAS/contrast-adaptive) after upscaling instead of a fixed unsharp kernel, with a noise floor so it doesn't sharpen noise.
   - **Isotherm / threshold highlight** (colour pixels above or below or between temperatures), useful for spotting hot parts on PCBs.
   - **Edge overlay fusion (optional, later):** if a USB webcam is aligned next to the P2, overlay its edges onto the thermal image (MSX-style). Calibrate the alignment with a heated checkerboard.
   - Provide an A/B split slider (original vs enhanced) and keep all of it out of the measurement path.
6. Zoom UX: mouse-wheel zoom around the cursor, pan by dragging, a magnifier loupe, a pixel-grid overlay above 8×, and showing the native pixel coordinates and temperature under the cursor at any zoom.
7. **Export:** snapshots record which upscaler was used. RAW data is never upscaled.

---

## 9. Linux platform details (Fedora 42)

- **Packages** (verify names with `dnf search`; the owner runs these at the Phase 0 checkpoint):
  ```bash
  sudo dnf install -y git gh cmake ninja-build gcc-c++ clang clang-tools-extra ccache \
    qt6-qtbase-devel qt6-qttools-devel qt6-qtsvg-devel qt6-qtmultimedia-devel \
    opencv-devel libusb1-devel libv4l-devel v4l-utils \
    mesa-libGL-devel mesa-libEGL-devel glfw-devel glew-devel \
    python3-pip python3-numpy python3-pytest \
    rpm-build rpmdevtools appstream desktop-file-utils \
    usbutils
  ```
  `ffmpeg-free-devel` is optional, for writing processed video. Use OpenCV's VideoWriter as upstream does, or GStreamer.
- **Device access:**
  - On Fedora, `/dev/video*` nodes are already accessible to the logged-in seat user through systemd `uaccess` (`70-uaccess.rules` covers `video4linux`). Check with `getfacl /dev/video0`.
  - Vendor control transfers through **libusb** need access to the raw USB node. Install `packaging/linux/70-openrmh-ircam.rules`:
    ```
    # Thermal Master P2 (Raysentek) – UVC + vendor controls
    SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="3474", ATTR{idProduct}=="4281", TAG+="uaccess"
    SUBSYSTEM=="video4linux", ATTRS{idVendor}=="3474", ATTRS{idProduct}=="4281", ATTR{index}=="0", SYMLINK+="thermal-p2"
    # Thermal Master P3 / P1 / P2 Max, InfiRay P2 Pro family
    SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="3474", ATTR{idProduct}=="45a2", TAG+="uaccess"
    SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="3474", ATTR{idProduct}=="45c2", TAG+="uaccess"
    SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="3474", ATTR{idProduct}=="42b2", TAG+="uaccess"
    SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="0bda", ATTR{idProduct}=="5830", TAG+="uaccess"
    ```
    The rule number must be **below 73** so `uaccess` is applied. Apply it with `sudo udevadm control --reload-rules && sudo udevadm trigger`, then replug. Prefer `uaccess` over `MODE="0666"`.
- **Vendor commands while `uvcvideo` is bound:**
  - **Prefer the V4L2 UVC XU ioctl** `UVCIOC_CTRL_QUERY` (`linux/uvcvideo.h`) for Extension Unit controls. It doesn't need the driver detached.
  - Device-recipient vendor requests (`bmRequestType 0x41/0xC1`, as on the P2 Pro) can go through libusb **without claiming an interface**, so streaming continues.
  - Never call `libusb_detach_kernel_driver` on the video interfaces while streaming.
- **Enumerate** with sysfs or libudev: find the `video4linux` node with `index==0` whose parent USB device matches VID:PID. Handle hot-plug through a udev monitor (auto-reconnect, without crashing on unplug).
- **Wayland (GNOME on Fedora 42):** Qt 6 runs natively (`QT_QPA_PLATFORM=wayland`). Test on XWayland too. No global hotkeys (in-window hotkeys only, as today). Screenshots go through the xdg-desktop-portal.
- **Power:** USB autosuspend can drop the camera on laptops. Detect it and document `usbcore.autosuspend` or a per-device udev `power/control=on` rule as an optional fix.
- **Diagnostics tool** `tools/ircam-doctor` (CLI): lists cameras (VID:PID, nodes, formats via `VIDIOC_ENUM_FMT`), checks permissions and udev, grabs 100 frames, and reports FPS, jitter and the raw min/max/mean. This is the first thing the owner runs at each hardware checkpoint.

---

## 10. Keeping Windows working

- CI job `windows-legacy` = the upstream job, unchanged, kept green at every commit until Phase 10.
- New CI jobs:
  - `linux-fedora` (container `fedora:42`): build, unit tests, ASan/UBSan, clang-tidy.
  - `windows-msvc` (new CMake app with Qt via `jurplel/install-qt-action` or vcpkg): build and unit tests.
  - `python-tests` (upstream checks plus the extended decoder).
- The Windows camera backend for the new app wraps the existing DirectShow classes, with `/clr` **removed** from those files (they are native already). P3 keeps WinUSB.
- The owner has no Windows machine of their own. Windows correctness is covered by CI plus the replay tests. Mark Windows hardware testing as "community / optional" in `docs/PARITY.md`.

---

## 11. Code quality bar

- C++20, `-Wall -Wextra -Werror` on new code (legacy code exempt until touched), clang-format (keep the author's brace style in moved files), clang-tidy.
- **Unit tests** (Catch2 or GoogleTest): decode for each pool, palettes bit-exact against the original tables, LUT physics, RAW snapshot read/write round trip **byte-identical** with Windows-produced files, session load/save, CSV formats.
- **Golden-image tests** for the renderer, using offscreen EGL/OSMesa in CI with a tolerance.
- **Replay-first development:** the camera abstraction includes `ReplayBackend`, which reads RAW PNG/AVI and a synthetic P2 generator producing correct 256×386 YUYV with gradients, hot spots and noise. You can develop almost everything without the camera.
- Fuzz the file loaders (libFuzzer) on RAW PNG/AVI and session files.

---

## 12. Installing on the owner's laptop

- **Linux:**
  1. **RPM** (`packaging/linux/openrmh-ircam.spec`), built locally with `rpmbuild` and then published via **Fedora COPR** so the laptop can `dnf copr enable junt506/openrmh-ircam && dnf install openrmh-ircam`. It installs the binary, `.desktop` file, AppStream metainfo, icon, udev rule (reloads on install) and manual PDF.
  2. **AppImage** (linuxdeploy + the Qt plugin) as a portable alternative. The udev rule is offered via a first-run "Fix camera permissions" button that runs `pkexec`.
  3. Flatpak later (it needs `--device=all` for USB). Document the trade-offs.
- **Windows:** keep the Inno Setup installer and portable zip. For the new app, use `windeployqt` and the VC++ redist, as today.
- **Releases:** tags `v4.0.0-qewave.N` (or similar; ask the owner at a checkpoint). GitHub Actions attaches the RPM, AppImage, Windows installer, zip, SHA-256 sums and the manual PDF.

---

## 13. Phased plan (run in order; each phase ends with green verification)

> Mark each phase in `PROGRESS.md` as you go. A phase is done only when its **Verify** list passes and is committed.

### Phase 0: Bootstrap (no camera needed)
1. In `/home/qewave/Projects/thermal`: `gh auth status`. If not logged in, add it to the checkpoint.
2. `gh repo fork Cyclotronic/OpenRMH-IRCAM --clone --remote` (creates `junt506/OpenRMH-IRCAM`, with `upstream` = Cyclotronic). The clone lands in `./OpenRMH-IRCAM`.
3. Copy this file to `OpenRMH-IRCAM/docs/port/HANDOVER.md`. Create `CLAUDE.md` at the repo root that summarises §1, §3, §13 and §14 and points to the handover. Create `/home/qewave/Projects/thermal/CLAUDE.md` saying "the project is in ./OpenRMH-IRCAM; read its CLAUDE.md".
4. Create `PROGRESS.md` (the phase ledger), `docs/PARITY.md` (§4), `docs/DEFECTS.md` (§5) and `docs/DECISIONS.md` (ADR log; the first entry is §3).
5. Run the upstream Python tests (`python3 tests/static/check_source.py`, `python3 -m unittest discover -s tests/tools`, `python3 tests/check_fixtures.py`) and record the results.
6. **CHECKPOINT HC-0 (owner action, no camera):** one block of `sudo dnf install …` (§9), the udev rule install, `gh auth login` if needed, and "plug in the P2 and paste the output of: `lsusb -d 3474: -v | head -150; v4l2-ctl --list-devices; v4l2-ctl -d /dev/thermal-p2 --list-formats-ext; v4l2-ctl -d /dev/thermal-p2 --list-ctrls-menus`". The rest of Phase 1 does not depend on this, so continue while waiting.
- **Verify:** fork exists; ledger files committed on branch `port/bootstrap`; upstream tests run.

### Phase 1: Core library extraction (behaviour-preserving)
1. Create the CMake skeleton and `core/` (`libircam_core`).
2. Move or port, without changing results: the palettes (generate `core/palettes/*.inc` from `RMH_CustomColorPalette_Resources.h` with a script, and keep that header as the source of truth), emissivity table, supported-camera table, YUY2 decode for pools 1–6, metadata, calibration/config parsing, LUT and per-pixel temperature (**legacy maths as-is**), AGC, filters (unsharp, median, Gaussian, Laplacian, bilinear), ROI/line statistics, histogram binning, alarms, triggers, data logging, CSV writers, RAW snapshot PNG and RAW AVI metadata I/O, and the session format.
3. Replace `System::String^`, `GlobalVariables::*` and WinForms calls with plain C++ types and a small `ILogSink` / `IStatus` interface. Keep function names (`RMH_IRThermalCamera_…`) as thin wrappers around the new classes so the legacy app can call into the core later.
4. Tests:
   - palettes bit-exact;
   - decode and temperature match `tests/tools/ircam_raw.py` on synthetic and fixture snapshots for pools 1–4 (extend the Python tool to 5/6);
   - RAW PNG round trip is byte-identical;
   - session round trip.
- **Verify:** `ctest` green on Linux; core builds on Windows CI (MSVC, no `/clr`); legacy Windows job still green.

### Phase 2: Camera backends + replay
1. Define `ICameraBackend`: enumerate, open, start, stop, frames via callback or ring, controls (`calibrate()`, `setRange()`, `readConfig()`/`writeConfig()`), and hot-plug events.
2. `V4L2Backend` (§7, §9), `LibusbVendor` helper, `ReplayBackend`, `SyntheticP2Backend`. Port the P3 protocol to libusb (Linux) and keep WinUSB on Windows. Wrap DirectShow for Windows.
3. Camera identity by VID:PID first, then name; profiles in `core/cameras/*.json` (pool, geometry, offsets, fps, supports-range, supports-nuc, firmware radiometric assumptions).
4. Build `tools/ircam-doctor` and `tools/ircam-capture` (a CLI that writes RAW snapshots and RAW AVI without the GUI).
- **Verify:** unit tests with the synthetic backend; doctor runs on a machine without a camera and reports "no camera" cleanly.
- **HARDWARE CHECKPOINT HC-1 (first light):**
  1. The owner runs `ircam-doctor`, then `ircam-capture --frames 250 --raw-snapshot`.
  2. Pass: 25 ± 0.5 fps over 10 s, 0 dropped frames, the row-193 marker found, raw/64−273.15 gives a plausible room temperature (15–35 °C), and a hand in view reads 30–36 °C.
  3. The owner sends back the doctor output and the snapshot (it becomes a test fixture under `tests/fixtures/thermal-master-p2/…` with `capture.json`; follow `docs/HARDWARE-VALIDATION.md`).

### Phase 3: Renderer
1. `render/`: GL 3.3 core. Live texture, palette LUT textures, AGC and palette shaders (bit-exact to the CPU path, verified by readback within ±0 LSB at 16-bit for nearest sampling), dual-palette region, unsharp and focus-assist shaders, upscalers (§8), overlay primitives.
2. Port the drawing logic of `RMH_OpenGL_Winforms.h`, `_ColorBar`, `_Histogram`, `_2DPlot`, `_SurfacePlot` and `RMH_LiveView_ZoomWindow.h` (WGL calls replaced by the Qt context).
- **Verify:** golden-image tests offscreen; the perf benchmark meets §7 on CI hardware for processing and on the owner's laptop for rendering.

### Phase 4: Qt application, parity
1. Recreate every window: MainGUI (left menu: Settings, Stream, …), LiveViewStream, LiveViewTools, ThermalCameraGUI, TempMeasGUI, TempAlarmsGUI, SurfacePlotGUI, StatisticsWindow, EmissivityTableGUI, ColorPaletteCreator, ColorBarRangeDialog, InputValueDialog, PopUpDialog, VideoPlayBackTools, UserGuideViewer (system PDF viewer), WelcomeScreen, SplashScreen.
2. Same layouts, labels, hotkeys, context menus and defaults as the WinForms version, which are readable from the `.h` designer code. Settings in `QSettings`, plus import of the legacy session file.
3. Work through `docs/PARITY.md` item by item. Each item ticks only with a test or a scripted UI check (Qt Test with `QTest::mouseClick` / keys on the replay backend).
- **Verify:** every parity item checked for Linux; Windows CI builds the app; screenshots of each window committed to `docs/port/screens/`.
- **HARDWARE CHECKPOINT HC-2 (parity on the real camera):** a scripted checklist for the owner, about 20 minutes:
  - connect, run/stop, all labels, 2 spots, 1 line, 1 ROI, dual box, split view, palettes cycled (keys);
  - snapshot plus RAW snapshot, a 30 s recording plus a RAW recording, reopening both in the analysis modes, frame CSV, a 1-minute data log, an alarm firing, a trigger firing, session save/restore, unplug and replug while live;
  - **measure the FOV**: tape two marks a known distance apart on a warm surface at a known range and read their pixel distance.
  - Results go in `docs/port/HC-2.md`.

### Phase 5: Physics upgrade (§6)
1. Band-radiance model, radiance-domain correction, atmosphere with float distance, per-element ε and T_refl, window term, spot-size indicator, warm-up and drift monitor, uncertainty readout, noise stats, two-point reference calibration, and camera calibration profiles.
2. Keep a "Legacy (v3) temperature model" toggle for A/B comparison. Make the new model the default only after HC-3.
3. Versioned RAW metadata. Old files still load, and new fields are ignored by the old app (append-only, as upstream's metadata row allows; check the byte budget in `RMH_AnalysisMode_Routines.h`).
- **Verify:** synthetic-scene tests to 0.01 K; fixture diffs reviewed and explained in the commit message.
- **HARDWARE CHECKPOINT HC-3 (accuracy):** the owner prepares the following (give exact steps in the request file):
  - (a) a mug of water with a kitchen or thermocouple thermometer, plus a strip of black electrical tape (ε ≈ 0.95) on the mug and on a bare metal object;
  - (b) an ice-water bath (0 °C) and, if safe, a hot-water bath around 60–80 °C;
  - (c) room temperature and humidity.
  - Readings are taken at 0.3 m and 1 m after a 10-minute warm-up.
  - From these you determine the firmware's built-in ε₀/T_refl0 assumption (§6.3), check that emissivity changes now behave physically (tape vs metal), and fit an optional per-unit offset/gain.
  - Pass: black tape reads within ±1.5 °C (or ±1.5 %) of the reference at both distances, before any per-unit fit.

### Phase 6: P2 vendor controls (NUC trigger, high range)
1. **Read-only discovery first.**
   - Parse the full `lsusb -v` from HC-0: Extension Unit GUIDs, `bmControls`, and the interfaces.
   - Query XU controls with `UVCIOC_CTRL_QUERY` `GET_INFO` / `GET_LEN` / `GET_CUR` / `GET_MIN` / `GET_MAX` only.
   - Compare with the P2 Pro IRCMD protocol and the P3 command set (§2.3).
   - If the owner can, capture the vendor Android/PC app's USB traffic: usbmon + Wireshark on Linux with the PC app under Wine, or USBPcap on any Windows PC. This is how P3 support was built upstream.
2. Only after you have a strong hypothesis, send a **single harmless command** (read device info or serial) at a checkpoint with the owner present. Then shutter, then gain.
   - **Never write to flash/SPI regions, firmware-update or "reset to ROM" commands.** Hard-block any command code in the `0x08xx` system or `spi_*` families in code.
- **Verify:** discovery report `docs/port/P2-PROTOCOL.md`.
- **HARDWARE CHECKPOINT HC-4:** the owner hears or sees the shutter click on "Calibrate". After switching to high range, a soldering iron reads above 150 °C plausibly. If the commands can't be found safely, the UI says "the P2 calibrates automatically" and the range button explains that the camera picks the range itself. That is acceptable, and documented.

### Phase 7: Smoothness and zoom polish (§7, §8)
1. Perf HUD, `--bench`, frame pacing, PBOs, SIMD.
2. Upscalers: Catmull-Rom, Lanczos, EASU+RCAS. SR+ multi-frame mode. Temporal denoise. Magnifier and pixel grid.
- **Verify:** benchmarks meet §7 targets; a quality comparison page `docs/port/zoom.md` with images from the fixtures.
- **HARDWARE CHECKPOINT HC-5:** a 10-minute live run with the HUD visible. Pass: 0 dropped frames, no visible stutter when moving the camera, and the zoom-quality comparison judged on a PCB (resistor/IC detail visible at 4×).

### Phase 8: Packaging and laptop install (§12)
1. RPM spec, COPR setup instructions, AppImage, desktop file, metainfo, udev install, first-run permissions check.
2. Windows: new app installer next to the legacy one.
- **Verify:** `rpmlint` clean; install in a clean `fedora:42` container; AppImage launches under `xvfb-run` and finds no camera gracefully.
- **HARDWARE CHECKPOINT HC-6:** the owner installs the RPM on the **laptop**, plugs in the camera and runs the HC-1 checks.

### Phase 9: Extras for electronics, research and AI
- **Electronics:** a "PCB mode" (close-focus profile, per-component ε presets for FR-4, solder mask, tinned copper, IC packages, aluminium heatsink, and black tape), a hotspot finder with delta-T against an idle baseline frame (background subtraction), power-on transient capture (trigger on ΔT and record pre- and post-trigger buffers), and an image overlay/alignment with a webcam photo (optional).
- **Research:** HDF5 or NumPy `.npy`/`.npz` export of temperature stacks with full metadata; a Python package `ircam` (pybind11 bindings to `libircam_core`) to read RAW files and stream live; a JSON-RPC/WebSocket local API (off by default, bound to localhost).
- **AI (optional, off by default, local only):** ONNX Runtime for SR (§8) and anomaly detection on ROIs. No cloud calls.
- **Verify:** tests for each; documented in the manual.

### Phase 10: Replace the legacy build, release
- Parity sign-off on Linux (owner) and Windows (CI plus a community tester if available).
- Make the Qt app the primary target on both OSes. Keep `src/` as `legacy/` with its CI job until the owner says to drop it.
- Update the manual (`docs/manual/manual.md`) with Linux install, new features and the accuracy guide. Update `NOTICE.md`, the CHANGELOG and the README.
- Tag a release (ask the owner for the version name at the checkpoint).

---

## 14. Autonomy protocol (how to keep going without the owner)

- **Ledger:** `PROGRESS.md` holds the current phase and step, what's done (with commit hashes), what's next, open questions, and blocked items. Update it after every commit. After a context reset, read `CLAUDE.md`, then `PROGRESS.md`, then continue.
- **Loop:** pick the next unchecked step → write or adjust tests → implement → build → run the relevant tests (only the failing ones while iterating; the full suite before merging) → commit → update the ledger → next step. Don't stop to ask for approval on reversible engineering choices. Record them in `docs/DECISIONS.md` and move on.
- **Parallel work while blocked:** if a checkpoint is pending, continue with any later step that doesn't depend on it (renderer, UI, packaging, docs). Only stop completely when **nothing** can progress without the owner.
- **Hardware checkpoint format:** create `HARDWARE_TEST_REQUEST.md` at the repo root containing:
  - (1) the goal in one sentence;
  - (2) exactly what to plug in, set up and run (copy-paste commands);
  - (3) what to look for, with pass/fail criteria;
  - (4) which files or output to paste back;
  - (5) how long it takes.
  
  Then tell the owner in chat: "HARDWARE CHECKPOINT HC-n ready, see HARDWARE_TEST_REQUEST.md", and stop. When results come back, archive them in `docs/port/HC-n.md`.
- **Root commands:** never run `sudo`. Batch root commands into the checkpoint request.
- **Permissions tip for the owner:** run Claude Code in auto/accept-edits mode, with an allowlist for `cmake`, `ctest`, `ninja`, `git`, `gh`, `python3`, `v4l2-ctl`, `lsusb` and the built tools, so the session doesn't stall on prompts. Do **not** allow `sudo`.
- **Git hygiene:** branches `port/<phase>-<topic>`, PRs into `main` on the fork (`junt506/OpenRMH-IRCAM`), merged when CI is green. Never force-push `main`. Never push to upstream.
- **Upstream sync:** weekly, or before each phase, `git fetch upstream` and merge upstream changes into `legacy/` and the ported core (it receives new cameras from the community). Note conflicts in the ledger.

---

## 15. Definition of done (whole project)

- Every `docs/PARITY.md` item is checked on Linux with the P2, and on Windows in CI.
- HC-1 through HC-6 have passed, with results archived.
- Accuracy: within the vendor spec on black tape at 0.3 m and 1 m. Physically correct emissivity and reflected-temperature behaviour, demonstrated.
- Smoothness: 25 fps with 0 drops for 10 minutes; latency under 60 ms; responsive UI.
- Zoom: native-pixel measurement at any zoom; at least three high-quality upscalers; SR+ on static scenes.
- An installable RPM (via COPR) and AppImage on the owner's laptop, and a Windows installer.
- MIT licence intact, author credited, third-party licences shipped.

---

## 16. References

- DirectShow camera layer origin (MIT, © 2020 Ka Chun Wong): <https://github.com/kcwongjoe/directshow_camera>

- Upstream repo, docs and manual: <https://github.com/Cyclotronic/OpenRMH-IRCAM> (`docs/DEVELOPER-GUIDE.md`, `docs/SUPPORTED-CAMERAS.md`, `docs/HARDWARE-VALIDATION.md`, `docs/manual/manual.md`, `NOTICE.md`)
- Thermal Master P2 product page: <https://thermalmaster.com/products/thermal-master-p2>
- P2 on Linux (USB ID, 256×386 layout, /64 K, udev; **no licence, facts only**): <https://github.com/ErikAllanKincaid/ThermalCamera>
- Native Python/GTK port of this app (MIT, prior art): <https://github.com/bigtimer-dev/ircam-linux>
- Wine-based Linux run: <https://github.com/bigtimer-dev/openrmh-ircam-linux>
- P2 Pro vendor protocol (MIT): <https://github.com/LeoDJ/P2Pro-Viewer>
- P3/P1 vendor protocol, WebUSB (Apache-2.0): <https://github.com/ferrolho/thermal-master-viewer>
- P2 Max on Linux (USB ID 3474:42b2, udev): <https://shkspr.mobi/blog/2026/11/gadget-review-thermal-master-p3-lite-p2-max-and-linux-instructions/>
- FLIR measurement formula (radiance-domain ε/τ/T_refl correction): <https://support.flir.com/docdownload/assets/web/27eh/en-us/T505006.xml.html>
- Planck R/B/F/O and atmospheric constants (Thermimage `raw2temp`): <https://rdrr.io/cran/Thermimage/man/raw2temp.html>
- Linux UVC driver and XU ioctl: kernel docs, "UVC driver" (`Documentation/userspace-api/media/drivers/uvcvideo.rst`), `linux/uvcvideo.h`
- V4L2 streaming I/O (mmap): kernel docs, "Streaming I/O (Memory Mapping)"
- systemd `uaccess` / udev rules ordering: `man udev`, `/usr/lib/udev/rules.d/70-uaccess.rules`
- AMD FidelityFX FSR1 (EASU/RCAS, MIT) for edge-adaptive upscaling

<!-- SPDX-License-Identifier: MIT -->
# Viewfinder UI, 3D Surface and extras: design

Status: final draft for the owner's approval (2026-12-10); builder check done. Decided with the owner in conversation; "my call" marks choices
the designer made that the owner can still override.

## 1. Intent

The port so far reproduces the original IRCAM Thermal Viewer feature by feature in a plain Qt Widgets window, and
the owner is happy that it "looks and works pretty good". Now the owner wants it to become **the best tool for
troubleshooting and research** with the Thermal Master P2:

- an interface that is smooth, animated, modern and above all **user-friendly**, and that does **not** look like a
  generic generated dashboard (same fonts and card-grid structure as every other such app);
- **every feature, button and option of the original kept** ("it is REALLY important that the app keeps ALL the
  features, buttons, everything");
- a **3D view that is accurate and detailed**: the original's is spiky, blurry and inaccurate;
- **extra features** for the owner's three uses:
  - recon outdoors at night (holding a laptop);
  - electronics troubleshooting;
  - surveying the house for where it gets hot or cold;
- **better resolution**;
- tracker crosshairs that move **super smoothly and fast**.

## 2. Goals, non-goals, anti-goals

**Goals**

1. A new main interface ("Viewfinder", §5) built in Qt Quick, reaching full parity with the original (all 202
   legacy handlers, `docs/port/UI-INVENTORY.md`) and enforced by a CI check (§6).
2. The 3D Surface rebuilt to be accurate and useful (§7), keeping every original 3D control.
3. Smooth, sub-pixel tracker motion (§5.6).
4. The extras of §8, in the order of §10.
5. The resolution story of §9: the sharpest honest display at any zoom, plus real extra detail (about 2×) from
   multi-frame SR+ on still scenes.

**Non-goals (for now, by the owner's choice)**

- AI features: AI vision and AI upscaling are out unless one later proves genuinely useful.
- An iPhone app.
- A night/red-light mode.

**Anti-goals: failures even if it "works"**

- Any original feature, button, menu item, hotkey or option missing or unreachable in the new UI.
- A look that reads as a stock dashboard: card grid plus sidebar, Inter/Sora/Space Grotesk-style fonts, stock
  icon packs.
- Display enhancement leaking into measurements. Smoothing, upscaling, SR+, crosshair glide and the 3D mesh are
  display-only. Every temperature shown, logged or exported comes from the native measurement data (handover §8.1),
  and a display-only mode is labelled as such.
- Temperature output changing without a test diff (project ground rule 4).

## 3. Constraints

- Fedora 42 first, and **Windows keeps building** (the Qt Quick app builds on both).
- Qt (LGPL-3.0) and libusb are linked dynamically. Fonts are bundled only under a free licence (SIL OFL); the licence
  files go in `app/resources/fonts/` and `NOTICE.md` lists them.
- No new hardware and no sudo by the assistant. Packages the owner must install are batched into a checkpoint
  request. Qt Quick (`qt6-qtdeclarative-devel` 6.10.2) is already installed. Shader effects need
  `qt6-qtshadertools-devel`, requested at the first checkpoint that needs it.
- Keep the author's naming and headers, MIT for new files, and the project ground rules in `CLAUDE.md`.
- The existing `core/`, `camera/` and `render/` layers stay. The UI is a new layer on top; measurement code does not
  move.

## 4. Approaches considered

1. **New interface now; remaining features built straight into it.** *Picked by the owner.*
   - The Viewfinder shell comes first, then every still-missing original feature lands in it, under the parity check.
   - Trade-off: a couple of sessions go into the new foundation first, but no UI work is done twice.
2. **Finish parity in the plain Widgets UI, then restyle.**
   - Every feature arrives soonest, but most UI work is done twice. Rejected for that reason.
3. **Switch over screen by screen**, with not-yet-redone screens opening in the old style.
   - The new look arrives soonest, but the app is a visible mix of two styles for a while. Rejected.

The existing Widgets app (`ircam-viewer`) stays buildable and tested until the new app passes the parity check. It is
then retired in the Phase 10 clean-up, the same way as the legacy build.

## 5. The Viewfinder interface

### 5.1 Look (owner's choice: "A1 Viewfinder", palette "A")

- Charcoal `#141513` and lime `#d4ff3a`; greys from the mockups.
- Type (my call; any distinctive OFL pair is acceptable as long as it avoids the anti-goal fonts):
  - **Big Shoulders Display** for labels and navigation;
  - **Martian Mono** for numbers.
- A custom icon set drawn for this app, as SVG in the lime/charcoal style (my call). The author's original icons
  stay in the About page and wherever the original showed his logo.
- Motion: spring and inertia animations, not plain fades. GPU shader transitions are subtle and short (heat-shimmer
  on palette change, a scan sweep on capture), and every animation stays under 300 ms so it never slows the user
  down (my call).
- Reference mockups: `.superpowers/brainstorm/*/content/home-style-v3.html` (A1) and `a1-navigation.html`
  ("Slide-out rail"). These are local files, not committed.

### 5.2 Layout

```
┌───────────────────────────────────────────────────────────┐
│┌RAIL──────┐ P2 · 7-2 · 25.0 FPS · LOST 0               ┐ │
││ LIVE     │                                     34° ─┤  │
││ 3D       │        (live thermal image,         32° ─┤  │
││ PLOTS    │         full screen)                30° ─┤  │
││ CAPTURES │              ◯  MAX 33.58°      ◀ 33.6°   │  │
││ EMISSIV. │                                     26° ─┤  │
││ SETTINGS │                                     24° ─┤  │
││ TOOLS    │                                         │  │
││ ▦▦▦▦▦▦▦▦ │                                         ┘ │
│└──────────┘                                            │
└───────────────────────────────────────────────────────────┘
```

- **The live image is the screen.** Lime corner brackets; a status line along the top (camera, USB port, fps, lost
  frames, recording state).
- **Slide-out rail** (owner's choice). It appears when the mouse reaches the left edge or Tab is pressed, and hides
  3 s after the pointer leaves it.
  - Screens: Live, 3D, Plots, Captures, Emissivity, Settings.
  - Tool grid: all 25 LiveViewTools functions plus the palette selectors.
- **The colour bar becomes a temperature tape** on the right edge.
  - It keeps every `ColorBarModel` behaviour: range modes, wheel offsets, draggable MAX/MIN tags, the Center and
    out-of-range indicators, and the tick count.
  - Its context menu holds every original colour-bar menu item.
- **Trackers** (max, min, centre, spots TM1–10, lines 1–5, ROIs 1–10, cursor, dual-palette box) are drawn in
  viewfinder style. All their legacy options stay: colours, label background, drawing order, delete one or all.
- **Status messages** from the original's status box become toasts that fade in at the bottom.
  - The full message history stays available: the status box is a parity item.
  - The legacy colours (white, lime, yellow, red) keep their meaning.
- **Modes: Bench / Survey / Outdoor** (proposed; the owner accepted the playback). Each is a named preset of
  *original* settings (palette, emissivity, which trackers are on, range mode). It is a shortcut, never a separate
  feature set, and it hides nothing. Preset contents are the builder's call, reviewed by the owner.

### 5.3 Where the other original windows go

| Original | New home |
|---|---|
| ThermalCameraGUI (camera, configuration, calibration, alarms, triggers, logging) | Settings screen, sectioned |
| TempMeasGUI + 2D plot | Plots screen |
| SurfacePlotGUI | 3D screen (§7) |
| EmissivityTableGUI | Emissivity screen; double-click applies, as the original |
| VideoPlayBackTools, Snapshot/Recording Analysis | Captures screen (open, play back, analyse) |
| StatisticsWindow | Overlay panel from the tool grid ("always in front" kept) |
| ColorBarRangeDialog, InputValueDialog, PopUpDialog | In-place popovers with the same fields and buttons |
| User Guide, About, Welcome, Splash | Rail footer / first run, as the original |

**Undock** (the original's undock buttons) is kept: any screen can be opened in its own window.

### 5.4 Hotkeys

Every original hotkey works as `MainGUI_KeyPress` does, except that typing into a text field is left alone
(ADR-015). Tab opens the rail. It is not an original hotkey, and Tab inside a text field stays a normal Tab.

### 5.5 Rendering integration

- **Decided** (the owner delegated the toolkit and technical choices): Qt Quick runs on Qt's OpenGL backend
  (`QQuickWindow::setGraphicsApi(OpenGL)`) on Linux and Windows, so `ThermalRenderer`, which is bit-exact to the
  original, draws the image unchanged inside the Quick scene (e.g. through `QQuickFramebufferObject` or a render
  node). No port to Qt's RHI.
- Windows CI gains a Qt install so the new app builds there too.
- Overlays (trackers, tape, labels) are Qt Quick items and Shapes, not QPainter.
- The pixel-exact tests of the renderer stay as they are.

### 5.6 Tracker motion (owner's requirement: "super smooth and fast")

- **Position:** max/min found with sub-pixel accuracy (parabolic fit around the peak pixel), so the target point is
  continuous.
- **Glide:** the crosshair animates to the new target at the display refresh rate (60–144 Hz), with a critically
  damped spring settling in about 2 camera frames, instead of jumping once per 25 fps frame.
- **No jitter:** hysteresis, so a near-tie between two hot spots does not make the crosshair hop back and forth.
- **Labels** follow the glide; quadrant flips are hysteresed too.
- **Readings stay exact:** the number shown is the frame's measured value at that frame, never interpolated.
- Glide and hysteresis are display-only, in the UI layer, and can be switched off for the original's exact
  behaviour. Exports (panel snapshot AN-02, processed recording AN-04) draw trackers at the frame's measured
  positions, not the animated ones.
- **Near-ties (owner's choice: sticky).**
  - The crosshair stays on its spot until another spot is hotter by more than 0.1 °C (the threshold is adjustable;
    0.1 °C is the default).
  - The label always shows the frame's true maximum (or minimum), even while the crosshair still sits on the
    previous spot.
  - A setting, "exact tracking (original)", turns glide and stickiness off: the crosshair then marks the first
    extreme pixel in scan order every frame, as the original does.
- **Latency:** the newest frame is shown on the next vsync after processing (handover §7 targets).

## 6. Parity enforcement

**What parity means here** (my call, from the handover and the owner's "keep ALL the features"):
- The layout and look are replaced, by the owner's choice.
- Everything else stays as the original, and the existing `tests/app` assertions on them carry over:
  - features, options and defaults (including colours: crosshairs red, blue (0,127,255) and white; label background);
  - hotkeys;
  - menu and button wording;
  - status-message text, colours and order;
  - number formats (labels "Max: 33.580 °C" with `TemperaturePrecision`, not the mockups' shortened text).
- A parity item counts as done only when a behaviour test covers it, as the handover's Phase 4 requires. The map
  check below only guards that nothing is forgotten.
- The handover's screenshot-per-window requirement becomes one screenshot per screen of the new UI.

- `docs/port/UI-INVENTORY.md` lists all 202 legacy handlers. A new machine-readable map
  (`app/parity-map.json`, my call for the format) links each handler to the new UI element that performs it, by
  object name.
- A test builds the new UI and checks two things:
  1. every handler in the inventory has an entry and its element exists;
  2. the map has no extra or unknown entries.
- The check runs in CI. A handler can only be marked "dropped" with an ADR, and the owner has asked for none.
- Behaviour tests live on C++ models exposed to QML. Logic stays in C++ (testable with the existing tests), QML stays
  presentation.

## 7. 3D Surface (the original's feature, done properly)

**Why the original falls short:**
- it plots the AGC grey level, not temperature;
- it re-stretches the height to the full range every frame, so on an evenly warm object a 0.2 °C ripple becomes
  mountains and the shape jumps;
- every noisy or stuck pixel becomes a spike;
- the raw 256×192 grid with flat shading looks blurry.

**The new 3D screen**

```
   °C
 34 ┤        ▲ 33.6 max
 30 ┤      ▟███▙          ┌ PROBE ─────────┐
 26 ┤  ▁▂▄██████▆▄▂▁      │ x 142 y 88     │
 22 ┤▁▂▃▄▅▆▇▇▇▆▅▄▃▂▁▁     │ 31.42 °C       │
    └──────────────── x   └────────────────┘
      ╱ y      ▭ isotherm 30°   ▭ slice A–B
```

- **Height is real temperature** in the selected unit, with labelled axes.
  - Scale modes: fixed (user range), follow the colour bar's MAX/MIN tags, or auto with slow-moving limits.
  - The scale never re-stretches every frame.
- **Clean:**
  - stuck and dead pixels are replaced by their neighbours (detected from temporal statistics);
  - optional temporal averaging over N frames (labelled, default off for live, on for a frozen frame).
- **Sharp:**
  - the temperature field is upsampled (the existing bicubic/Lanczos upscalers, run on temperatures) to a finer mesh;
  - normals come from the upsampled field;
  - lit shading;
  - rendered at full window resolution with MSAA.
- **Useful:**
  - hover probe reading the native temperature under the pointer;
  - a slice line A–B with its cross-section profile;
  - optional isotherm contour lines;
  - a baseline-difference mode (height = ΔT against a captured reference frame).
- **Every original control kept:**
  - polygon, point, line and fill modes;
  - point size 1–5 and line size 1–5;
  - the Z-height scale steps (−90 % … −5 %, default −50 %), mapped onto the new scale;
  - reset to default view;
  - save snapshot;
  - mouse and touch rotation.
- Rendered with our own OpenGL code in `render/`, not Qt Quick 3D (my call: full control over accuracy, no extra
  dependency).
- **Verify:**
  - synthetic scenes (a flat plate with noise must render flat; a known Gaussian hotspot must peak at its true
    temperature and position);
  - the probe equals the measurement data exactly.

## 8. Extras

Already planned in the handover (✓) or new from this design (★). All work without AI.

**Electronics**
- ✓ Baseline difference (idle reference frame; only changes show).
- ★ Auto hotspot list: the N hottest distinct spots labelled live.
- ✓ Power-on capture: pre- and post-trigger buffer on a ΔT trigger.
- ✓ PCB presets: emissivity for solder mask, copper, IC packages and heatsink.
- ✓ SR+ multi-frame mode for still boards.

**House survey**
- ★ Survey sessions: captures tagged with room and note, exported as a report (images, temperatures, notes;
  self-contained HTML or PDF, the builder's call).
- ★ Condensation-risk overlay: the user enters air temperature and humidity; surfaces at or below the dew point are
  highlighted.
- ★ Wall stitching: sweep across a surface to build one mosaic image.

**Outdoor at night**
- ★ Warm-object highlight: an isotherm band (for example 28–40 °C) in lime over a greyscale image.
- ★ Movement alert: warm moving blobs boxed (background subtraction), with an optional sound.
- Timestamped recording and fast zoom.

**Research**
- ✓ NumPy/HDF5/CSV export.
- ✓ A Python package to read recordings.
- ✓ A local streaming API (off by default, localhost only).
- ✓ The physics upgrade: band radiance model, emissivity, drift monitor and uncertainty readout (Phase 5, HC-3).

**3D Scan (future, its own design):** walk around an object and build a 3D model with temperatures mapped on. It is
likely to need the owner's existing Logitech Brio webcam fixed alongside the P2 for tracking and shape. It will be
brainstormed separately once the app is at parity. The webcam is never turned on without asking the owner.

## 9. Resolution, honestly

The P2 measures 256×192. The display can be upscaled any amount and will look sharp:
- edge-directed EASU+RCAS joins the existing nearest/bilinear/bicubic/Lanczos;
- detail enhancement (DDE) and stripe-noise removal follow handover §8.

Real extra detail comes only from SR+ (multi-frame registration and fusion, about 2×, still scenes, display-only,
labelled). Nothing in the UI claims "10×" real resolution.

## 10. Order of work

Planning detail: the first implementation plan covers steps 1–2. Later steps are planned when reached, because
they point at existing handover phases.

1. **Viewfinder shell:**
   - Quick app with the live image, status line, temperature tape (colour bar), rail with the tool grid wired to
     what is already ported, hotkeys, toasts;
   - smooth trackers (§5.6);
   - parity map and check (initially reporting the not-yet-ported handlers as pending; it fails only on unknown or
     missing *ported* items until parity, then fully).
2. **Remaining parity features in the new UI:**
   - spots, lines, ROIs, cursor, dual box, zoom/split view, rotation;
   - snapshot and recording; Captures and analysis; Settings (camera configuration, calibration, alarms, triggers,
     logging, sessions);
   - Plots; Emissivity; Statistics; dialogs;
   - **3D Surface (§7)**.

   Hardware checkpoint HC-2 (parity) as in the handover.
3. Phase 5 physics (HC-3), Phase 6 P2 controls (HC-4), Phase 7 smoothness and zoom including SR+ and EASU (HC-5), as
   planned.
4. Packaging and laptop install (HC-6). It comes before the extras because the owner uses the laptop outdoors.
5. Extras (§8): electronics first, then house, then outdoor, then research.
6. Release.
7. 3D Scan: separate brainstorm and design.

## 11. Left to the builder

- QML file structure, component breakdown and the C++ ↔ QML model boundaries (logic stays in C++).
- Exact spring constants, animation timings and shader effect details, within §5.1.
- The icon drawings (style per §5.1).
- Mode preset contents (owner reviews).
- Report format for survey sessions.
- How the parity map refers to elements (object names recommended).

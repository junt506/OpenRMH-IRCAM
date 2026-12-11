<!-- SPDX-License-Identifier: MIT -->
# Viewfinder Shell Implementation Plan (plan 1 of the Viewfinder series)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** a new Qt Quick app, `ircam-viewfinder`, that shows the live P2 image full-screen in the approved "A1
Viewfinder" style. It has:
- a status line;
- a temperature tape (the colour bar);
- smooth sticky max/min/centre trackers;
- the slide-out rail with every LiveViewTools function already ported;
- the Settings screen for connecting;
- toasts;
- hotkeys;
- a CI-enforced parity map covering all 370 legacy handler wirings.

**Architecture:**
- The camera, frame and tool logic now inside the Widgets classes moves into UI-neutral QObjects (`LiveSession`,
  `ToolController`, `StatusLog`, `SourceCatalog`). Both the existing Widgets app and the new Quick app use them, so
  the existing Widgets tests keep guarding behaviour.
- The Quick app runs on Qt's OpenGL backend. The image is drawn by the unchanged `ThermalRenderer` inside a
  `QQuickFramebufferObject`; overlays are QML items.
- Display-only motion (sub-pixel peak, sticky choice, spring glide) is pure C++ with unit tests.

**Tech Stack:** C++20, Qt 6.10 (Quick, QuickControls2, QuickShapes, Svg, QuickTest/Test), OpenGL 3.3 core, CMake +
Ninja presets, QTest, doctest (core), Python 3 (parity check).

**Spec:** `docs/superpowers/specs/2026-12-10-viewfinder-ui-design.md` (approved 2026-12-10). Read it with this plan.

**Series:** later plans cover:
- plan 2: spots, lines, ROIs, cursor, dual box, zoom/split view, rotation;
- plan 3: snapshot, recording, Captures and analysis;
- plan 4: the Settings sections (camera configuration, calibration, alarms, triggers, logging, sessions);
- plan 5: Plots, Emissivity, Statistics, dialogs, User Guide, About, Welcome;
- plan 6: the 3D Surface.

**Deferred to later plans, on purpose:**
- Bench/Survey/Outdoor presets, once the settings they bundle exist (plan 4).
- GPU shader transitions, which need `qt6-qtshadertools-devel` (one sudo package at the next checkpoint).
- Undocking screens into their own windows (plan 5).

## Global Constraints

- Colours: charcoal `#141513`, lime `#d4ff3a`. Fonts bundled with the app (SIL OFL, licence files shipped):
  **Big Shoulders Display** (labels, navigation) and **Martian Mono** (numbers). Not Inter, Sora or Space Grotesk;
  no stock icon packs.
- Motion: springs/inertia, not plain fades; every animation completes in ≤ 300 ms. The rail hides 3 s after the
  pointer leaves it.
- Everything except layout and look stays as the original:
  - defaults and colours (crosshairs red `#ff0000`, blue `#007fff`, white; label background `rgba(35,35,35,180)`);
  - hotkeys;
  - menu and button wording;
  - status-message text and colours (white, lime `#00ff00`, yellow, red), plus the 35-line clear rule;
  - label format "Max: 33.580 °C" (`LiveView::temperatureLabel`).
- Display-only data never reaches a measurement. Readings, labels, logs and exports use the frame's measured values
  and positions.
- Trackers:
  - sticky threshold 0.1 °C by default, scaled by the unit factor in °F;
  - spring settle ≈ 2 camera frames (80 ms);
  - "exact tracking (original)" turns glide and stickiness off.
- The Quick app uses `QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL)`. `ThermalRenderer` is not
  modified except where a task says so.
- Qt and libusb linked dynamically. New files carry `SPDX-License-Identifier: MIT` and
  "Copyright (c) 2026 qewave and contributors". The assistant never uses sudo.
- Linux and Windows both build. The Widgets `ircam-viewer` and its tests stay green throughout.
- Hotkeys behave as `MainGUI_KeyPress`, except that text fields keep their keys (ADR-015). Tab toggles the rail
  (outside text fields).

## Review Focus

1. **Camera lost mid-stream** (unplug, end of a replay file): an error toast appears, the last image stays, there is
   no crash, and reconnecting from Settings works. Test in Task 1 and Task 9.
2. **No camera connected:** every tool button, hotkey and the tape work without crashing; the tape draws idle.
   Test in Task 3 and Task 9.
3. **Window resized or a fractional scale factor:** the overlays (trackers, labels) stay on the right image pixel at
   any size and DPR. Test in Task 5 and Task 8.
4. **An extreme on the image border** (x = 0 or w − 1, y = 0 or h − 1): the sub-pixel fit never leaves the image.
   Test in Task 4.
5. **Tab or a hotkey letter typed in a text field** (Settings): no rail toggle, no tool action. Test in Task 9.

---

### Task 1: `LiveSession`: the camera-to-frame pipeline as a UI-neutral object

**Files:**
- Create: `app/src/live_session.h`, `app/src/live_session.cpp`
- Modify: `app/src/live_view.h`, `app/src/live_view.cpp`. `LiveView` keeps rendering, upscale, fixed aspect and
  overlay drawing, and forwards the rest to a `LiveSession` it owns.
- Modify: `core/include/ircam/live_pipeline.h`, `core/src/live_pipeline.cpp`. Add `temperatureAt`.
- Modify: `app/CMakeLists.txt`
- Test: `tests/app/test_live_session.cpp` (new QTest executable, registered in `tests/app/CMakeLists.txt` like
  `ircam_app_tests`); `tests/core/test_live_pipeline.cpp`

**Interfaces:**
- Produces, in `namespace ircam::app`, `class LiveSession : public QObject`:
  - `bool open(std::unique_ptr<cam::ICameraBackend>, const cam::DeviceInfo&, QString* error = nullptr, int cameraIndex = -1)`
  - `void close()`, `bool isOpen() const`
  - `bool running() const`, `void setRunning(bool)`, `void triggerSingleFrame()`, `bool singleFramePending() const`
  - `LiveViewSettings& settings()`
  - `void setUnit(const QString& unit, float scale, float offset)`, `const QString& unit() const`
  - `struct Tracking { bool maximum = false, minimum = false, centre = false; }; Tracking& tracking()`
  - `bool processPendingFrame()`, `const LiveFrame* lastFrame() const`, `LivePipeline* pipeline()`,
    `std::uint64_t framesProcessed() const`
  - signals: `frameProcessed()`, `pipelineChanged(ircam::LivePipeline*)`, `cameraError(const QString&)`,
    `stateChanged()` (running, single-trigger or unit changed)
- Produces, in core: `double LivePipeline::temperatureAt(std::uint32_t x, std::uint32_t y) const`. This is the last
  frame's temperature at an image pixel in the unit of the last `process()`/`readTemperatures()`; it returns NaN
  outside the image or before a frame.
- `LiveView` keeps its public API unchanged (tests use it) and adds `LiveSession* session()`.

- [ ] **Step 1: Write the failing tests.** In `test_live_session.cpp`:
  - `framesFlowAndStopWhenStopped`: open `SyntheticP2Backend` (realtime); `QTRY_VERIFY(session.framesProcessed() >= 2)`;
    `setRunning(false)`; after 200 ms the count is unchanged.
  - `singleTriggerTakesExactlyOneFrame`.
  - `unitChangeIsReportedThroughStateChanged`: `QSignalSpy` on `stateChanged` after `setUnit("°F", 1.8f, 32.0f)`.
  - `lostCameraEmitsErrorAndKeepsLastFrame`: open a `ReplayBackend` on the 1-frame RAW snapshot fixture
    (`tests/fixtures/`) without looping. Then `cameraError` is emitted or the frame count stays at its last value,
    `lastFrame()` is non-null, and calling `close()` then `open()` again works.

  In `test_live_pipeline.cpp`, `TEST_CASE("live pipeline: temperatureAt reads the last frame in its unit")`:
  - `temperatureAt(100, 50) == f.maximum`;
  - after `readTemperatures(1.8f, 32.0f)`, `temperatureAt(100, 50) == fx.temp(21000) * 1.8f + 32.0f`;
  - `std::isnan(temperatureAt(256, 0))`.
- [ ] **Step 2: Run them and confirm they fail.**
  `cmake --build --preset linux-gcc-debug && ctest --preset linux-gcc-debug -R "live_session|core"`. Expected: build
  error (no `LiveSession`, no `temperatureAt`).
- [ ] **Step 3: Implement.** Move the backend, camera setup, pipeline, `TripleBuffer`, timer, settings, run/single
  state, unit and tracking flags out of `LiveView` into `LiveSession` unchanged. `LiveView` calls
  `session_.processPendingFrame()` from the session's `frameProcessed` signal and keeps the upload/draw code. In the
  pipeline, store the last unit scale/offset where `readTemperatures` runs and compute `temperatureAt` with
  `RMH_IRThermalCamera_ReadPixelTemperature` on `frame_.thermal[y * width + x]`.
- [ ] **Step 4: Run the new tests and all existing app tests.** They must pass, on Wayland and under
  `xvfb-run -a env QT_QPA_PLATFORM=xcb IRCAM_REQUIRE_GL=1`.
- [ ] **Step 5: Commit** `refactor(app): LiveSession holds the camera-to-frame pipeline for both UIs`.

### Task 2: `StatusLog` and `SourceCatalog`, shared by both UIs

**Files:**
- Create: `app/src/status_log.h/.cpp`, `app/src/source_catalog.h/.cpp`
- Modify: `app/src/status_panel.h/.cpp`. It becomes a view on a `StatusLog`.
- Modify: `app/src/main_window.cpp`. The source list and connect logic move to `SourceCatalog`.
- Test: `tests/app/test_live_session.cpp` (add cases); existing `statusPanelClearsAt35LinesAsTheLegacyBox` stays green.

**Interfaces:**
- `class StatusLog : public QObject, public ILogSink`:
  - implements `ILogSink` with the same signature `StatusPanel` implements today;
  - keeps the legacy rule (`if empty lines_=0; lines_++; if (lines_>=35){lines_=0; clear;}` then append);
  - `int lineCount() const`;
  - `QList<StatusLog::Line> lines() const` with `struct Line { QString text; StatusType type; }`;
  - `static QColor colour(StatusType)` (white, `#00ff00`, yellow, red);
  - signals `lineWritten(const QString& text, int type)` and `cleared()`.
- `class SourceCatalog : public QObject`:
  - `void refresh()`;
  - `QStringList names() const`, `QStringList keys() const` (`"synthetic"`, `"v4l2:<id>"`, `"directshow:<id>"`,
    `"file:<path>"`);
  - `void setOpenedFile(const QString&)`;
  - `bool connect(int index, LiveSession& session, StatusLog& log, QString* error)`. On success it writes
    "Thermal Camera Is Connected And Ready." as `StatusType::Success`. On failure the error text is
    "Error: Could Not Connect To The Selected Thermal Camera!" when the device is not found.

- [ ] **Step 1: Write the failing tests.**
  - `statusLogKeepsTheLegacy35LineRule`: the same assertions as the panel test, against `StatusLog`.
  - `catalogConnectsSyntheticAndReports`: `keys().front() == "synthetic"`; `connect(0, …)` is true, the session
    is open, and the log's last line is the success text.
  - `catalogReportsMissingDevice`: `keys` holds `"v4l2:does-not-exist"` via a test hook
    (`SourceCatalog::addForTest(QString name, QString key)`), and `connect` returns false with the legacy error.
- [ ] **Step 2: Run them; expect a build failure.**
- [ ] **Step 3: Implement both classes by moving the existing code** (`StatusPanel::writeLine` rule;
  `MainWindow::refreshSources`/`connectSource` body). `StatusPanel` appends on `lineWritten` and clears on `cleared`;
  `MainWindow` uses the catalog.
- [ ] **Step 4: Run all app tests; they pass.**
- [ ] **Step 5: Commit** `refactor(app): StatusLog and SourceCatalog shared by both UIs`.

### Task 3: `ToolController`: LiveViewTools behaviour without widgets

**Files:**
- Create: `app/src/tool_controller.h/.cpp`
- Modify: `app/src/live_view_tools.h/.cpp`. It keeps the layout and delegates every action, border colour, tooltip
  and hotkey to the controller.
- Modify: `app/src/main_window.cpp` (the hotkey filter calls the controller)
- Test: `tests/app/test_live_session.cpp` (add cases); the existing tools/hotkeys tests stay green.

**Interfaces:**
- `class ToolController : public QObject`, constructed as `ToolController(LiveSession*, StatusLog*, QObject* parent = nullptr)`.
  - `enum Tool` with the same order as today's `LiveViewTools::Button`; it moves here and `LiveViewTools::Button`
    becomes an alias. Registered with `Q_ENUM`.
  - `enum class Unit { Celsius = 1, Fahrenheit = 2, Kelvin = 3 }`, `Unit unit() const`
  - `Q_INVOKABLE void press(int tool)`, `Q_INVOKABLE void triggerSingleFrame()`
  - `Q_INVOKABLE bool hotKey(const QString& key)` (the current `handleHotKey` table; returns true when consumed)
  - `Q_INVOKABLE QColor border(int tool) const`, `Q_INVOKABLE bool ported(int tool) const`
  - `Q_INVOKABLE QString toolTip(int tool) const` (legacy text, plus "\n(not ported yet)" when not ported)
  - `Q_INVOKABLE QString controlName(int tool) const` (legacy designer name, e.g. `"MaxTempTrackButton"`)
  - `static constexpr` colours `kIdle (40,40,40)`, `kOn (0,255,0)`, `kStopped (255,0,0)`, `kSingle (255,255,0)`
  - `Q_PROPERTY(int unit READ … NOTIFY changed)`; signal `changed()`
  - the unit change keeps today's behaviour: legacy messages through `StatusLog`, `readTemperatures`, and resetting
    `manualMax/manualMin`.

- [ ] **Step 1: Write the failing tests.**
  - `controllerWorksWithoutACamera`: with a closed session, `press(t)` for every tool and `hotKey(k)` for every
    character in `"123456789AaCcFfHhKkMmNnOoPpQqRrSsTtUuVvXxYy"` do not crash, and `hotKey("z")` is false.
  - `controllerRunStopColours`: open synthetic, then `border(RunStop) == kOn`; `press(RunStop)` gives `kStopped`;
    `triggerSingleFrame()` gives `kSingle`.
  - `controllerUnitMessagesAsLegacy`: `press(UnitF)` writes "Temperature Measurement Unit Changed To: Fahrenheit."
    once; a second press writes nothing.
- [ ] **Step 2: Run them; expect a build failure.**
- [ ] **Step 3: Move the logic** from `live_view_tools.cpp` (`kSpecs`, `press`, `changeUnit`, `handleHotKey`,
  `syncFromView` colour rules) into the controller. `LiveViewTools` builds its buttons from `controlName`, `toolTip`
  and `ported`, connects clicks to `press`, and repaints borders on `changed()`.
- [ ] **Step 4: Run all app tests; they pass.**
- [ ] **Step 5: Commit** `refactor(app): ToolController owns the LiveViewTools behaviour`.

### Task 4: Sub-pixel extremes, sticky choice and the spring (display-only motion)

**Files:**
- Create: `core/include/ircam/subpixel.h`, `core/src/subpixel.cpp`. This is pure measurement geometry, testable in
  core.
- Create: `app/src/tracker_motion.h/.cpp` (sticky choice and spring: display-only)
- Test: `tests/core/test_subpixel.cpp` (doctest, added to the core test list); `tests/app/test_tracker_motion.cpp`
  (QTest, its own executable)

**Interfaces:**
- `ircam::SubPixelPoint ircam::subPixelExtreme(std::span<const std::uint16_t> image, std::uint32_t w, std::uint32_t h, std::uint32_t x, std::uint32_t y)`
  with `struct SubPixelPoint { double x, y; }`. Per axis, a parabola is fitted through the pixel and its two
  neighbours: `d = (a - c) / (2 * (a - 2b + c))`, clamped to [−0.5, 0.5]. The offset is 0 when a neighbour is
  outside the image or the denominator is 0. It works for minima and maxima alike.
- In `ircam::app`:
  - `class StickyExtreme { public: enum Kind { Maximum, Minimum }; StickyExtreme(Kind, double thresholdCelsius = 0.1); QPoint update(QPoint framePixel, double frameValue, const std::function<double(int,int)>& valueAt, double unitScale); void reset(); }`
  - Rule:
    1. The first call takes `framePixel`.
    2. Afterwards, the current pixel first moves to the local extreme within its 5×5 neighbourhood (using `valueAt`).
    3. It switches to `framePixel` only when `frameValue` beats the value at the current pixel by more than
       `thresholdCelsius * unitScale` (higher for `Maximum`, lower for `Minimum`).
  - `class Spring { public: void snap(QPointF); void setTarget(QPointF); QPointF step(double dtSeconds); QPointF position() const; }`
    is critically damped with ω = 50 rad/s (settles to < 2 % in ≈ 80 ms = 2 camera frames). For `dt > 0.1` s it
    snaps.

- [ ] **Step 1: Write the failing tests.**
  - core:
    - `subpixel: symmetric neighbours give the pixel centre` (both offsets 0);
    - `subpixel: a peak between pixels` (values 100, 200, 200 → offset +0.5 on that axis);
    - `subpixel: borders never leave the image` (x = 0 and x = w − 1, y = 0 and y = h − 1: the result stays within
      [0, w − 1] × [0, h − 1]);
    - `subpixel: minima` (mirror of the peak case).
  - app:
    - `stickyKeepsSpotOnNearTie` (two spots 0.05 °C apart that alternate as the frame max: the pixel stays);
    - `stickySwitchesWhenClearlyHotter` (0.15 °C: it switches);
    - `stickyThresholdScalesWithUnit` (in °F, a 0.15 °F difference with unitScale 1.8 stays: the threshold is
      0.18 °F);
    - `stickyFollowsSpotMovingOnePixel`;
    - `springSettlesInTwoFrames` (after `setTarget` 10 px away, 0.08 s of 1/144 s steps ends within 0.2 px of the
      target);
    - `springSnapsOnLongGap`.
- [ ] **Step 2: Run them; expect a build failure.**
- [ ] **Step 3: Implement the three types** as specified.
- [ ] **Step 4: Run the tests; they pass.**
- [ ] **Step 5: Commit** `feat: sub-pixel extremes, sticky tracker choice and spring glide`.

### Task 5: The Quick app skeleton, fonts, theme and the live image

**Files:**
- Create: `app/quick/thermal_image_item.h/.cpp` (`QQuickFramebufferObject`)
- Create: `app/quick/main.cpp` (`ircam-viewfinder`)
- Create: `app/quick/qml/Main.qml`, `app/quick/qml/Viewfinder.qml`, `app/quick/qml/Theme.qml` (singleton: colours,
  font families, durations ≤ 300 ms)
- Create: `app/resources/fonts/BigShouldersDisplay-*.ttf`, `MartianMono-*.ttf` and `OFL-*.txt`, from the
  `google/fonts` repository under `ofl/bigshouldersdisplay` and `ofl/martianmono`, unmodified
- Modify: `app/CMakeLists.txt`
  - `find_package(Qt6 COMPONENTS Quick QuickControls2 QuickShapes Svg Qml)`;
  - the library `ircam_quick` with `qt_add_qml_module(URI IrcamUi VERSION 1.0)`;
  - the executable `ircam-viewfinder`;
  - only when those packages are found.
- Modify: top-level `CMakeLists.txt` (add `app/quick` under the same Qt check), `NOTICE.md` (fonts)
- Test: `tests/app/test_viewfinder.cpp` (new QTest executable `ircam_viewfinder_tests`)

**Interfaces:**
- `class ThermalImageItem : public QQuickFramebufferObject`, `QML_ELEMENT`, with these properties:
  - `LiveSession* session`
  - `int upscale` (values of `render::Upscale`; default Bilinear)
  - `bool fixedAspect` (default true)
  - `QRectF imageRect` (NOTIFY on frame or geometry change)
  - `Q_INVOKABLE QPointF imageToItem(double x, double y) const`, which maps image pixels into `imageRect`. The
    centring rule is the same as `LiveView::imageRect`, moved into a free function
    `QRect ircam::app::fitImage(QSize area, QSize image, bool fixedAspect)` in `live_view.h/.cpp` that both use.
- `main.cpp` calls `QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL)` before `QGuiApplication`, sets a
  3.3 core default format, loads the fonts with `QFontDatabase::addApplicationFont` from `:/fonts/`, and exposes
  `session`, `tools`, `statusLog`, `sources` and `trackers` as initial properties of `Main.qml`.

- [ ] **Step 1: Write the failing tests** in `test_viewfinder.cpp`:
  - `fitImageMatchesLiveView`: `fitImage({800,300},{256,192},true) == QRect(200,0,400,300)`,
    `fitImage({400,900},…) == QRect(0,300,400,300)`, and not fixed gives the full rect.
  - `viewfinderShowsTheLiveImage`: load `Main.qml` with a synthetic session; after 2 frames grab the window. At 5
    sample pixels inside `imageRect`, the colour equals `pipeline()->mapCpu()` at the mapped source pixel (±1). Use
    `upscale = Nearest` and `fixedAspect = false`, and sample at pixel centres scaled by the grab size as in
    `syntheticCameraReachesTheScreenWithTheLegacyColours`.
  - `fontsAreBundled`: `QFontDatabase::families()` contains "Big Shoulders Display" and "Martian Mono".
- [ ] **Step 2: Run them; expect a build failure.**
- [ ] **Step 3: Implement.** The FBO renderer's `synchronize` copies the newest `LiveFrame` (AGC data and palette
  tables) when `framesProcessed` changes; `render` calls `ThermalRenderer::uploadGray/setPaletteTable/setDualPalette`
  and `draw(x, y, w, h, invert, upscale)` with the fitted rect. Clear to grey 0.1. `Viewfinder.qml` fills the window
  with the image on charcoal.
- [ ] **Step 4: Run the tests on Wayland and under xvfb; they pass.**
- [ ] **Step 5: Commit** `feat(quick): ircam-viewfinder skeleton with bundled fonts and the live image`.

### Task 6: Status line, corner brackets and toasts

**Files:**
- Create: `app/quick/qml/StatusLine.qml`, `app/quick/qml/Brackets.qml`, `app/quick/qml/Toasts.qml`
- Modify: `app/quick/qml/Viewfinder.qml`
- Test: `tests/app/test_viewfinder.cpp`

**Interfaces:**
- `StatusLine` (`objectName: "statusLine"`) shows, in Martian Mono:
  `"<camera name> · <USB port> · <fps> FPS · LOST <n>"`. The fps and lost counts come from `LiveSession`; add
  `double fps() const` and `std::uint64_t lostFrames() const` to `LiveSession`, computed from frame timestamps
  (`CaptureStats` in `camera/src/frame_stats.h`). The USB port comes from `usbPortOf` (`ircam/camera/usb_path.h`).
  It reads "NO CAMERA" when closed.
- `Toasts` (`objectName: "toasts"`) shows each `StatusLog::lineWritten` as a toast in the legacy colour. It slides
  in with a spring (≤ 300 ms), stays 4 s, then leaves; at most 4 are visible. The full history stays in `StatusLog`
  (shown on the Settings screen in Task 9).

- [ ] **Step 1: Write the failing tests:**
  - `statusLineShowsCameraAndRate` (synthetic: the text contains "25" and "FPS" within 2 s; closed: "NO CAMERA");
  - `unitChangeShowsAToastInTheLegacyColour` (press `UnitF`; a toast item with that text exists and its colour is
    white).
- [ ] **Step 2: Run them; they fail.**
- [ ] **Step 3: Implement the QML** (Theme fonts and colours), plus `fps`/`lostFrames` in `LiveSession`.
- [ ] **Step 4: Run them; they pass.**
- [ ] **Step 5: Commit** `feat(quick): status line, viewfinder brackets and toasts`.

### Task 7: Temperature tape (the colour bar)

**Files:**
- Create: `app/quick/temperature_tape_item.h/.cpp` (`QQuickPaintedItem`, `QML_ELEMENT`)
- Modify: `app/quick/qml/Viewfinder.qml` (the tape docked on the right edge, 120 px wide)
- Test: `tests/app/test_viewfinder.cpp`

**Interfaces:**
- `TemperatureTapeItem`:
  - properties `LiveSession* session`, `int minorTicks` (default 15, `NmbOfColorBarTempTicks`) and `bool centreArrow`
    (default false);
  - it drives `session->pipeline()->colorBar()`, or an own idle `ColorBarModel` when there is no pipeline.
- Vertical geometry uses `ColorBarModel` texture units over the item height (272 units, strip from 8 to 264), so all
  model behaviour carries over.
- Mouse: `y_units = round(clamp(y * 272 / height, 0, 272))` with `RMH_Math_Round`, x mapped into the tag column,
  the same translation as `ColorBarWidget::mouseToTexture`. Drag goes through `mouseDown/Move/Up`; the wheel through
  `wheel(delta, y_units)`.
- Drawn in the A1 style: the formatted live palette strip (and the dual strip over its left half when enabled),
  lime ticks with labels from `labels(minorTicks, unit)` in Martian Mono, and lime MAX/MIN tag arrows with
  `labels.maxTag/minTag`. A lime pointer shows the current max (`arrowY(maximum)`); the MAX/MIN/Center arrows and
  out-of-range triangles follow the range-mode rules of `ColorBarWidget::paintEvent`.
- Signal: `rangeChanged()`.

- [ ] **Step 1: Write the failing tests:**
  - `tapeDragMovesTheMaxTag` (drag from the tag at y units 8 to 72; `tagY(kMaxTag)` within 1 of 72, and
    `rangeChanged` emitted);
  - `tapeWheelOffsetsAsLegacy` (wheel up over the upper half gives `maxOffset() == 1`);
  - `tapeIdleWithoutCamera` (it renders with no session, and the grab is not empty);
  - `tapeShowsLegacyLabels` (after a frame, the item exposes `Q_INVOKABLE QStringList tickLabels() const` equal to
    `colorBar().labels(15, unit).ticks`).
- [ ] **Step 2: Run them; they fail.**
- [ ] **Step 3: Implement** (reuse the strip-sampling rule of `ColorBarWidget::paletteIndexAt`, moved to a free
  function `int ircam::app::colorBarPaletteIndex(double y, double height, bool inverted)` in `colorbar_widget.h/.cpp`
  used by both).
- [ ] **Step 4: Run them, plus the existing colour-bar tests; all pass.**
- [ ] **Step 5: Commit** `feat(quick): temperature tape on the colour-bar model`.

### Task 8: Smooth sticky trackers (max, min, centre)

**Files:**
- Create: `app/quick/tracker_model.h/.cpp`, `app/quick/qml/Tracker.qml`
- Modify: `app/quick/qml/Viewfinder.qml`
- Test: `tests/app/test_viewfinder.cpp`

**Interfaces:**
- `class Tracker : public QObject` with properties:
  - `QPointF position` (smoothed, image pixels)
  - `QPointF measured` (the frame's measured position)
  - `QString label` ("Max: 33.580 °C" via `LiveView::temperatureLabel`, always the frame's true extreme)
  - `bool visible`
  - `QColor colour`
- `class TrackerModel : public QObject`, constructed as `TrackerModel(LiveSession*)`:
  - `Q_PROPERTY(Tracker* maximum/minimum/centre CONSTANT)`
  - `Q_PROPERTY(bool exactTracking)` (default false)
  - `Q_PROPERTY(double stickyThreshold)` (°C, default 0.1)
  - `Q_INVOKABLE void advance(double dtSeconds)`, called from a QML `FrameAnimation` (vsync)
  - on each `frameProcessed`: the target is `subPixelExtreme` around the `StickyExtreme` pixel;
    `visible = session->tracking().*`.
  - In exact mode the target is the frame's `maxX/maxY` (`minX/minY`), and `position = measured` with no spring.
- `Tracker.qml` draws the A1 reticle (a ring that breathes ±15 % over 2.2 s and a 2 px cross) in the tracker colour,
  plus the label on the translucent background, placed by the quadrant rule of `LiveView::drawTracking` with
  quadrant hysteresis of 4 image pixels. It is positioned through `image.imageToItem(position.x + 0.5, position.y + 0.5)`.

- [ ] **Step 1: Write the failing tests:**
  - `trackerLabelIsTheFrameExtreme` (label == `temperatureLabel("Max", frame.maximum, unit)` every frame);
  - `trackerGlidesBetweenFrames` (two `advance(1/144.)` calls move `position` strictly between the old and new
    target);
  - `exactTrackingMatchesTheOriginal` (`position == measured == (maxX, maxY)` after a frame);
  - `trackerOverlayStaysOnPixelAtAnySize` (window 640×480 and then 1100×500: `imageToItem` of the measured pixel
    lands within 1 px of where `fitImage` puts that pixel);
  - `hotkeys123ToggleTrackers` (`tools.hotKey("1")` shows the max tracker item).
- [ ] **Step 2: Run them; they fail.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run them; they pass.**
- [ ] **Step 5: Commit** `feat(quick): smooth sticky max/min/centre trackers`.

### Task 9: Slide-out rail, tool grid, screens, Settings and hotkeys

**Files:**
- Create: `app/quick/qml/Rail.qml`, `app/quick/qml/ToolGrid.qml`, `app/quick/qml/SettingsScreen.qml`,
  `app/quick/qml/PendingScreen.qml`
- Create: `app/quick/hotkey_filter.h/.cpp`
- Create: `app/resources/icons/*.svg`: one line icon per tool (25) and per screen (6), lime stroke 1.5 px on a
  24×24 grid, drawn for this app
- Modify: `app/quick/qml/Main.qml`, `app/quick/qml/Viewfinder.qml`
- Test: `tests/app/test_viewfinder.cpp`

**Interfaces:**
- `Rail.qml` (`objectName: "rail"`):
  - `property bool open`;
  - `property int autoHideMs: 3000` (tests set it lower);
  - it opens when the pointer enters a 6 px hot zone at the left edge or on `toggle()`, and closes `autoHideMs`
    after the pointer leaves;
  - it slides with a spring (≤ 300 ms).
- Screen entries (`objectName`s): `"screen.live"`, `"screen.3d"`, `"screen.plots"`, `"screen.captures"`,
  `"screen.emissivity"`, `"screen.settings"`. Live and Settings are real; the rest show `PendingScreen` ("Not ported
  yet: <name>").
- `ToolGrid.qml` builds one button per tool from `ToolController`:
  - `objectName: "tool." + controlName(t)`;
  - icon `:/icons/<controlName>.svg`;
  - border colour from `border(t)`, refreshed on `changed()`;
  - tooltip from `toolTip(t)`;
  - disabled when not `ported(t)`.

  The grid also holds the three palette combo boxes (`objectName`s `"palette.live"`, `"palette.dual"`,
  `"palette.background"`) bound to `session.settings()`; add `Q_INVOKABLE` setters on `LiveSession` for the palette
  indices.
- `SettingsScreen.qml` holds:
  - the source list (`"sources"`) from `SourceCatalog`;
  - Connect (`"connect"`), Refresh (`"refresh"`) and Open RAW (`"openRaw"`);
  - a status history view (`"statusHistory"`) of `StatusLog::lines()` in legacy colours;
  - the "exact tracking (original)" switch (`"exactTracking"`).
- `class HotkeyFilter : public QObject` is installed on the `QQuickWindow`. On `KeyPress` it skips the key when
  `window->activeFocusItem()` inherits `QQuickTextInput` or `QQuickTextEdit`. Tab emits `railToggleRequested()`;
  other keys go to `ToolController::hotKey(text)` (consumed when it returns true).

- [ ] **Step 1: Write the failing tests:**
  - `railOpensOnTabAndHidesItself` (Tab opens it; with `autoHideMs = 100` and the pointer elsewhere it closes
    within 1 s);
  - `railHotZoneOpensIt` (a mouse move to x = 2 opens it);
  - `toolGridHasEveryTool` (25 `"tool.*"` items; `tool.CalibrateCameraButton` is disabled with a tooltip ending in
    "(not ported yet)");
  - `settingsConnectsAndShowsStream` (choose "synthetic", click Connect; the live screen is shown, frames flow, and
    the status history ends with "Thermal Camera Is Connected And Ready.");
  - `reconnectAfterLostCamera` (close the session, then Connect again: frames flow);
  - `textFieldKeepsItsKeys` (focus a `TextField` on Settings, type "t", Tab and "c"; the rail does not toggle and
    the unit stays Celsius);
  - `hotkeysWorkOnLiveScreen` (H stops, C/F/K change the unit, 1 shows max).
- [ ] **Step 2: Run them; they fail.**
- [ ] **Step 3: Implement** (icons as hand-written SVG paths; keep each under 1 KB).
- [ ] **Step 4: Run all viewfinder tests on Wayland and under xvfb; they pass.**
- [ ] **Step 5: Commit** `feat(quick): slide-out rail, tool grid, settings screen and hotkeys`.

### Task 10: Parity map and its CI check

**Files:**
- Create: `tools/port/parity_map.py` (`--init` writes a map; `--check` validates)
- Create: `app/parity-map.json`
- Test: `tests/tools/test_parity_map.py` (unittest, run by the existing `python3 -m unittest discover -s tests/tools`);
  `tests/app/test_viewfinder.cpp` (`everyPortedParityItemExists`)

**Interfaces:**
- Map keys: `"<Form>::<Handler>@<Control>.<Event>"`, one per row of `docs/port/UI-INVENTORY.md` (370 rows; `(called
  directly)` rows use `@direct`). Values are `{"status": "ported"|"pending"|"dropped", "element": "<objectName>",
  "test": "<test name>"}`.
  - `element` and `test` are required when the status is ported.
  - `dropped` requires `"adr": "ADR-nnn"`.
- `--check` exits 1, naming the key, when:
  - a key is missing or unknown;
  - the status is invalid;
  - a ported entry lacks its element or test;
  - a dropped entry lacks its ADR.
- `ported` now: the LiveViewTools entries for Run/Stop, sharpening, enhanced resolution, fixed aspect, the three
  units, Max/Min/Centre and the three palette boxes; MainGUI's screen buttons (Settings, Stream); Connect. Each one
  points to its `objectName` from Tasks 6–9 and the test that covers it. Everything else is `pending`.

- [ ] **Step 1: Write the failing tests:**
  - Python:
    - `test_every_inventory_row_has_an_entry`;
    - `test_unknown_key_fails`;
    - `test_ported_needs_element_and_test`;
    - `test_dropped_needs_adr`;
    - `test_committed_map_is_valid`.
  - Qt: `everyPortedParityItemExists` loads `Main.qml` and, for each ported entry, finds an object with that
    `objectName` (the rail and Settings opened as needed).
- [ ] **Step 2: Run them; they fail.**
- [ ] **Step 3: Implement the script.** Generate the map with `--init`, then mark the ported entries by hand.
- [ ] **Step 4: Run** `python3 tools/port/parity_map.py --check` and both test suites; they pass.
- [ ] **Step 5: Commit** `feat(port): parity map of all 370 legacy wirings, checked in CI`.

### Task 11: CI on both platforms, docs and the decision record

**Files:**
- Modify: `.github/workflows/port.yml`
  - Fedora jobs run `ircam_viewfinder_tests` under `xvfb-run -a env IRCAM_REQUIRE_GL=1 LIBGL_ALWAYS_SOFTWARE=1`
    (already covered by `ctest` once the test is registered);
  - `python-tests` runs `parity_map.py --check`;
  - the Windows jobs install Qt 6.8 LTS (msvc2022_64; modules: qtshadertools not needed yet) with
    `jurplel/install-qt-action@v4` and build `ircam-viewfinder` and `ircam-viewer`.
- Modify: `docs/DECISIONS.md`: ADR-016, "Main UI in Qt Quick on the OpenGL backend". It supersedes the handover §3
  choice of Widgets for the main UI; the Widgets app stays until parity and is retired at Phase 10.
- Modify: `PROGRESS.md` (a Viewfinder section), `docs/PARITY.md` (point to the parity map), `NOTICE.md` (fonts and
  icons)
- Test: the CI run itself

- [ ] **Step 1: Make the workflow changes** and push the branch.
- [ ] **Step 2: Confirm every job passes** (`gh pr checks <n>`), including both Windows jobs building the two apps.
- [ ] **Step 3: Write the ADR and docs; run** `python3 tools/port/ui_inventory.py --check` and
  `python3 tools/port/parity_map.py --check`.
- [ ] **Step 4: Commit** `ci,docs: build the Quick app on Windows; ADR-016; progress`.

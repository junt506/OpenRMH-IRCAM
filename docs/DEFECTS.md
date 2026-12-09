<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 qewave and contributors -->
# Defects in the legacy code

Each defect is fixed only with a test that pins the old behaviour first and then shows the change in a diff
(handover §1.4, §5). Status: `open` · `pinned` (test reproduces it) · `fixed` (commit) · `wontfix` (reason).
Line numbers refer to upstream commit `1557ef9`.

| ID | Where | Defect | Impact | Status | Test |
|---|---|---|---|---|---|
| D1 | `RMH_ThermalCameraSupport_Library.cpp:1909-1927` (`GenerateThermoGrapicLookUpTable`, pools 2/4/5/6) | Verified: `Factor = (1/(ε·τ·σ))·(σ·ε) = 1/τ`, so the measured term is **not divided by ε**; reflected/ambient terms subtracted linearly in °C (no T⁴/radiance). Changing ε only shifts an offset. | Wrong temperature for any ε ≠ 1 on the P2 (synthetic 85 °C spot reads 84.08 °C at legacy defaults) | pinned | `test_camera_core.cpp` "PIN D1"; Phase 5 replaces (legacy kept for A/B) |
| D2 | `.h:167`, `.cpp:1772` (`CalAtmosphericWaterVaporAttenuation(double, unsigned short)`); RAW metadata `CameraDistanceSetting` | Verified: distance passed as `unsigned short` → 0.3 m becomes 0 m | Atmosphere term wrong at short range; also hits pool 1/3 formula at `.cpp:1894` (which uses the float directly) inconsistently | pinned | `test_camera_core.cpp` "PIN D2"; RAW metadata in `test_snapshot.cpp` |
| D3 | `.cpp` pool switches (see `check_source.py`) | Pool 6 missing from several switches; pool 4 range/NUC cases empty | Range/NUC buttons do nothing on P2, silently | open | Phase 6 / message |
| D4 | `MainGUI.h` threads; `ThreadDataReadyFlag`, `IRCamera.ConnectedFlag`, UltraResolution flags | Plain `bool` cross-thread flags, no atomics/locks | Data race, stutter | open | Phase 2/7 (`std::atomic` + triple buffer) |
| D5 | `VideoStreamThread_DoWork` (`Sleep(1)`), `MainGUIUpdateTimer` (5 ms) | Polling | CPU burn, jitter | open | Phase 2/7 |
| D6 | ULTRA/Enhanced upscale | CPU bilinear on 8/16-bit AGC grayscale | Quality, speed | open | Phase 3/7 |
| D7 | Camera selection | Matched by DirectShow friendly name only ("Camera", "USB Camera" ambiguous) | Wrong device opened | open | Phase 2 |
| D8 | Centre-pixel index and similar | Possible integer overflow for some sensor sizes (one fixed already for 640-wide) | Crash / wrong pixel | checked | Centre index in range for all 7 known geometries (`test_camera_core.cpp` "D8"); other index maths audited as each routine is ported |
| D9 | `RMH_AnalysisMode_Routines.cpp:215` | RAW recordings: OpenCV `VideoWriter` FOURCC `RGBA`, +1 metadata row; distance stored as 16-bit int (bytes 36–37) | Portability of RAW AVI on Linux; distance truncation | open | Phase 1 native RIFF/AVI I/O |
| D10 | `.cpp:1781-1789` | Verified: atmospheric constants rounded (a1 0.0066 vs 0.006569, a2 0.0126 vs 0.01262, b1 −0.0023 vs −0.002276, b2 −0.0067 vs −0.00667) | Minor at short range | open | Phase 5 |
| D11 *(found)* | `.cpp:1919` + `ReadCalibrationParameters` (no pool 6 case) | Suspected 0/0 in `TSensCoreContribution = (1 − temp_shutter/temp_core)·σ·temp_shutter` for pool 6 | None: **not a defect.** `ReadCalFrameMetaData` sets both to 1 for pools 4/5/6 before the LUT is built, and pool 6 temperatures never use the correction | wontfix | `test_camera_core.cpp` "D11 check" |
| D12 *(found)* | `src/TempAlarmsGUI.cpp` | Dead file: one line including a non-existent `TempAlarmsGUI.h`; not in the `.vcxproj` | None at runtime; confuses readers and ports | open | Remove at Phase 10 (legacy untouched until then) |
| D13 *(found)* | `tests/static/check_source.py` on upstream `1557ef9` | Fails with 10 pool-coverage errors (pools 5/6 added by upstream PR #2/#4 without updating every switch or adding `pool-coverage: skip` comments) | Upstream's own consistency check is red | open | Fix in the core (explicit cases); legacy left as-is |
| D14 *(found)* | `.cpp:1294-1311` (`ReadROIAreaPixelInfoInsideFrameArea`) | No pool 6 branch: `PixelTempValue` stays 0.0 for every pixel, so ROI and line max/min/avg read 0 °C on the THOR001 | Wrong ROI/line statistics on pool 6 | pinned | `test_camera_core.cpp` "PIN D14"; fix when the ROI module gets its modern wrapper |
| D15 *(found)* | `tests/tools/ircam_raw.py` | The reference decoder still refuses pools 5/6, while the C++ loader accepts 1–6 since upstream PR #4 | Pool 5/6 snapshots cannot be cross-checked | open | Extend the Python decoder (handover §6.11) |

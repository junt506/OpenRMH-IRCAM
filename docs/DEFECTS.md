<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 qewave and contributors -->
# Defects in the legacy code

Each defect is fixed only with a test that pins the old behaviour first and then shows the change in a diff
(handover §1.4, §5). Status: `open` · `pinned` (test reproduces it) · `fixed` (commit) · `wontfix` (reason).
Line numbers refer to upstream commit `1557ef9`.

| ID | Where | Defect | Impact | Status | Test |
|---|---|---|---|---|---|
| D1 | `RMH_ThermalCameraSupport_Library.cpp:1909-1927` (`GenerateThermoGrapicLookUpTable`, pools 2/4/5/6) | Verified: `Factor = (1/(ε·τ·σ))·(σ·ε) = 1/τ`, so the measured term is **not divided by ε**; reflected/ambient terms subtracted linearly in °C (no T⁴/radiance). Changing ε only shifts an offset. | Wrong temperature for any ε ≠ 1 on the P2 | open | Phase 1 pins legacy; Phase 5 replaces (legacy kept for A/B) |
| D2 | `.h:167`, `.cpp:1772` (`CalAtmosphericWaterVaporAttenuation(double, unsigned short)`); RAW metadata `CameraDistanceSetting` | Verified: distance passed as `unsigned short` → 0.3 m becomes 0 m | Atmosphere term wrong at short range; also hits pool 1/3 formula at `.cpp:1894` (which uses the float directly) inconsistently | open | Phase 1 |
| D3 | `.cpp` pool switches (see `check_source.py`) | Pool 6 missing from several switches; pool 4 range/NUC cases empty | Range/NUC buttons do nothing on P2, silently | open | Phase 6 / message |
| D4 | `MainGUI.h` threads; `ThreadDataReadyFlag`, `IRCamera.ConnectedFlag`, UltraResolution flags | Plain `bool` cross-thread flags, no atomics/locks | Data race, stutter | open | Phase 2/7 (`std::atomic` + triple buffer) |
| D5 | `VideoStreamThread_DoWork` (`Sleep(1)`), `MainGUIUpdateTimer` (5 ms) | Polling | CPU burn, jitter | open | Phase 2/7 |
| D6 | ULTRA/Enhanced upscale | CPU bilinear on 8/16-bit AGC grayscale | Quality, speed | open | Phase 3/7 |
| D7 | Camera selection | Matched by DirectShow friendly name only ("Camera", "USB Camera" ambiguous) | Wrong device opened | open | Phase 2 |
| D8 | Centre-pixel index and similar | Possible integer overflow for some sensor sizes (one fixed already for 640-wide) | Crash / wrong pixel | open | Phase 1 (test every geometry) |
| D9 | `RMH_AnalysisMode_Routines.cpp:215` | RAW recordings: OpenCV `VideoWriter` FOURCC `RGBA`, +1 metadata row; distance stored as 16-bit int (bytes 36–37) | Portability of RAW AVI on Linux; distance truncation | open | Phase 1 native RIFF/AVI I/O |
| D10 | `.cpp:1781-1789` | Verified: atmospheric constants rounded (a1 0.0066 vs 0.006569, a2 0.0126 vs 0.01262, b1 −0.0023 vs −0.002276, b2 −0.0067 vs −0.00667) | Minor at short range | open | Phase 5 |
| D11 *(found)* | `.cpp:1919` + `ReadCalibrationParameters` (no pool 6 case) | `TSensCoreContribution = (1 − temp_shutter/temp_core)·σ·temp_shutter`. Pools 2/4 set both to 1 (term = 0). Pool 6 has no case in `ReadCalibrationParameters`, so both may stay 0.0 → 0/0 = NaN → every temperature NaN. **Suspected**, not confirmed | THOR001 temperatures | open | Phase 1 test with pool 6 defaults |
| D12 *(found)* | `src/TempAlarmsGUI.cpp` | Dead file: one line including a non-existent `TempAlarmsGUI.h`; not in the `.vcxproj` | None at runtime; confuses readers and ports | open | Remove at Phase 10 (legacy untouched until then) |
| D13 *(found)* | `tests/static/check_source.py` on upstream `1557ef9` | Fails with 10 pool-coverage errors (pools 5/6 added by upstream PR #2/#4 without updating every switch or adding `pool-coverage: skip` comments) | Upstream's own consistency check is red | open | Fix in the core (explicit cases); legacy left as-is |

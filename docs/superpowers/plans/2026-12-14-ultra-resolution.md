<!-- SPDX-License-Identifier: MIT -->
# Ultra Resolution — plan

**Spec:** `docs/superpowers/specs/2026-12-14-ultra-resolution-design.md`. Executed natively (owner away).

### Task 1: core and session
- Tests (core doctest): `ultraResolutionGray` is 2W x 2H and equals the legacy routine; `mapCpu(..., true)` equals the
  palette applied to it with the box x2. (app) LiveSession default on and toggle; SessionStore saves and imports it;
  Statistics width/height x2; recording at 2x; ToolController U, border, disabled while recording.
- Implement core, LiveSession, SessionStore, StatisticsModel, CaptureController, ToolController.

### Task 2: view
- Tests (viewfinder): the image item's texture size 2x / 1x; the dual box test with ultra on; the tool grid.
- Implement ThermalImageItem upload; ToolGrid `enabled()`; parity entry; ADR-035; PROGRESS.

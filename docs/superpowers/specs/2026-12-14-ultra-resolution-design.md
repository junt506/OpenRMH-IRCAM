<!-- SPDX-License-Identifier: MIT -->
# Ultra Resolution — design

Date: 2026-12-14. The owner asked for development to continue and for every feature of the original to be kept.
UltraResolutionButton (hotkey U) is the last live-view tool not ported.

## What the original does

- `UltraResolutionEnableFlag`, **on by default**, saved in the session (index 78). The button's border is lime when
  on (`RMH_ThermalViewer_ToggleLiveViewUltraResolution`); U toggles it (LiveViewStream_KeyPress).
- `RMH_ThermalViewer_SecondaryProcessingSequence`: the AGC frame is interpolated to 2x width and height with
  `RMH_ImageProcessing_2DBilinearInterpolation`, then the palette (and the dual box, its rectangle x2) is applied.
- The live view and the zoom window show that 2x image (a texture allocated at 2x; off, the native image uses the
  top-left quarter: `UltraResolutionFrameOffsetValue` 0.5 / 1.0).
- Recording: the live-view video is written at 2x while on; the button is disabled during a recording.
- Statistics: "Camera Resolution" width and height are shown x2 while on.

## Decided

- Core: `ultraResolutionGray()` wraps the original's interpolation; `LivePipeline::mapCpu(..., ultra)` maps the 2x
  image with the box x2 (the clean recording's picture).
- `LiveSession::ultraResolution` (default on), saved as `session/ultraResolution`, imported from index 78.
- The view uploads the 2x image to the renderer, which then applies the chosen upscale on top (Enhanced Resolution's
  smoothing, as the original's GL_LINEAR on the 2x texture). Display only: no measurement uses it.
- The tool: lime when on, U, disabled while recording (`ToolController::enabled`).
- Existing pixel tests that pin the native image set Ultra Resolution off.

## Approaches

1. **CPU interpolation, uploaded at 2x (chosen):** the original's own routine, bit-exact, small (512 x 384).
2. A shader pass: faster but not the original's arithmetic, and the renderer's bilinear already exists as an upscale.

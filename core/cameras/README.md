# Camera profiles

One file per supported camera, built into `libircam_core` (ADR-012). `tests/core/test_camera_profile.cpp` checks
every value the author's `src/RMH_SupportedIRCameras_Resources.h` also defines, so a profile and the header must be
changed together.

| Key | Meaning |
|---|---|
| `schema` | `1` |
| `camera` | stable camera index (`_SupportedThermalCamera_*`) |
| `name` | `SupportedCamerasModelNames[camera]`, exactly |
| `pool` | `1`–`6` |
| `fps` | `_SupportedThermalCamera_*_FrameRate` |
| `transport` | `"uvc"`, or `"vendor-usb"` for a camera without a UVC interface (P3) |
| `stream` | `null` (use whatever the camera offers: pools 1/3), or `{width, height, pixelFormat, rawBytes?}` |
| `pixelOffset` | `{x, y}`: where the thermal block starts in a frame |
| `range` | `{high, control}`; `control` is `"none"`, `"uvc-zoom"` (then `lowCommand`, `highCommand` as `"0x8020"`) or `"vendor-usb"` |
| `nuc` | `{control}`; with `"uvc-zoom"` also `command` |
| `config` | `{control}`: writing the camera's ε/ambient/humidity/distance registers |
| `firmware` | `{emissivity, reflectedC}`: the firmware's own radiometric assumptions, `null` until measured (HC-3) |

Unknown keys are errors.

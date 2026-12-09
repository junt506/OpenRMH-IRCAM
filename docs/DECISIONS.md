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

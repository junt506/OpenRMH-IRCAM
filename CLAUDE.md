<!-- SPDX-License-Identifier: MIT -->
# CLAUDE.md — OpenRMH-IRCAM cross-platform port

Full brief: [`docs/port/HANDOVER.md`](docs/port/HANDOVER.md). Current state: [`PROGRESS.md`](PROGRESS.md).
**After any context reset: read this file, then `PROGRESS.md`, then continue the next unchecked step.**

## What this is
Rune Mark Hansen's *IRCAM Thermal Viewer* (C++/CLI + WinForms, Windows only), forked as `junt506/OpenRMH-IRCAM`
from `Cyclotronic/OpenRMH-IRCAM`, being ported to run natively on **Fedora 42** while **Windows keeps building**.
Target camera: **Thermal Master P2** (USB `3474:4281`, YUYV 256×386 @ 25 fps, raw rows 194–385, `T = raw/64 − 273.15`, Pool 4).

## Ground rules (handover §1)
1. Keep the author's headers, `RMH_` naming and `Module_Action` function names. New files: `SPDX-License-Identifier: MIT` +
   "Copyright (c) 2026 qewave and contributors". Keep `NOTICE.md` accurate.
2. MIT. Qt (LGPLv3) and libusb (LGPL) dynamic only. DirectShow layer is kcwongjoe/directshow_camera (MIT) — keep its licence.
   Never copy code from unlicensed repos (e.g. ErikAllanKincaid/ThermalCamera: facts only).
3. **Never push to or open PRs against `Cyclotronic/OpenRMH-IRCAM`.** The `upstream` push URL is disabled on purpose.
4. Behaviour-preserving first. Any change to temperature output must show in a test diff. "A refactor that moves results is a bug."
5. Never fake hardware results. Unverifiable → open item for a hardware checkpoint.
6. **No `sudo`.** Batch root commands into a checkpoint request for the owner.
7. Small Conventional Commits on `port/<phase>-<topic>` branches; PR into the fork's `main`, merge when CI is green.

## Architecture (handover §3, decided)
Keep the native C++, swap platform layers: `core/` (pure C++20 `libircam_core`, author's maths/palettes/formats) ·
`camera/` (`ICameraBackend`: V4L2 + UVC XU + libusb on Linux; DirectShow + WinUSB on Windows; Replay/Synthetic) ·
`render/` (GL 3.3 shaders) · `app/` (Qt 6 Widgets). CMake + Ninja with presets. Legacy `src/` + `.vcxproj` stay
building untouched until Phase 10.

## Phases (handover §13) — status lives in PROGRESS.md
0 Bootstrap · 1 Core extraction · 2 Camera backends + replay (HC-1) · 3 Renderer · 4 Qt parity (HC-2) ·
5 Physics (HC-3) · 6 P2 vendor controls (HC-4) · 7 Smoothness/zoom (HC-5) · 8 Packaging (HC-6) · 9 Extras · 10 Release.

## Autonomy protocol (handover §14)
- Loop: next unchecked step → tests → implement → build → test → commit → update `PROGRESS.md`.
- Reversible engineering choices: decide, log in `docs/DECISIONS.md`, move on.
- While a checkpoint is pending, keep working on anything that doesn't depend on it.
- Hardware checkpoint: write `HARDWARE_TEST_REQUEST.md` (goal, exact commands, pass/fail, what to paste back, duration),
  tell the owner "HARDWARE CHECKPOINT HC-n ready, see HARDWARE_TEST_REQUEST.md", stop. Archive results in `docs/port/HC-n.md`.

## Local environment notes
- Until the owner installs packages (HC-0), cmake/ninja come from `../.venv-tools/bin/` (pip, no root).
  `export PATH=/home/qewave/Projects/thermal/.venv-tools/bin:$PATH`
- Upstream Python tests: `python3 tests/static/check_source.py`, `python3 -m unittest discover -s tests/tools`,
  `python3 tests/check_fixtures.py`. UI inventory: `python3 tools/port/ui_inventory.py --check`.

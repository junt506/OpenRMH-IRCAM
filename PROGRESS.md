<!-- SPDX-License-Identifier: MIT -->
# PROGRESS — phase ledger

Read `CLAUDE.md` first. Plan: `docs/port/HANDOVER.md` §13. Update this file after every commit.

## Current
- **Phase:** 1 — Core library extraction
- **Step:** 1.1 CMake skeleton + `core/`
- **Waiting on owner:** HC-0 (`HARDWARE_TEST_REQUEST.md`) — packages, udev rule, P2 description. Does not block Phase 1.

## Phase status

| Phase | Status | Notes |
|---|---|---|
| 0 Bootstrap | ✔ done (HC-0 pending) | see below |
| 1 Core extraction | in progress | |
| 2 Camera backends + replay | — | HC-1 |
| 3 Renderer | — | |
| 4 Qt parity | — | HC-2 |
| 5 Physics | — | HC-3 |
| 6 P2 vendor controls | — | HC-4 |
| 7 Smoothness + zoom | — | HC-5 |
| 8 Packaging | — | HC-6 |
| 9 Extras | — | |
| 10 Replace legacy, release | — | |

## Phase 0 log (2026-12-08)
- `gh auth status`: logged in as `junt506` (scopes repo, workflow). No login needed.
- Forked `Cyclotronic/OpenRMH-IRCAM` → `junt506/OpenRMH-IRCAM`, cloned to `./OpenRMH-IRCAM` at upstream `1557ef9`.
  `upstream` push URL disabled (ADR-004).
- Ledger files: `CLAUDE.md`, `PROGRESS.md`, `docs/PARITY.md`, `docs/DEFECTS.md`, `docs/DECISIONS.md`,
  `docs/port/HANDOVER.md`, generated `docs/port/UI-INVENTORY.md` (202 handlers, `tools/port/ui_inventory.py`).
- DirectShow layer provenance verified against kcwongjoe/directshow_camera `a19fde8` (30 files, 0–77 diff lines each);
  `NOTICE.md` updated, `third_party/directshow_camera/LICENSE` added and shipped by the Windows zip + installer.
- `packaging/linux/70-openrmh-ircam.rules` written (installed by owner at HC-0).
- cmake 4.5.1 + ninja 1.13.2 in `../.venv-tools` (ADR-002).
- **Upstream test baseline (unmodified upstream `1557ef9`):**
  - `python3 tests/static/check_source.py` → **exit 1, 10 errors, 1 warning** (pool 5/6 switch-coverage gaps; decoder
    lacks pools 5/6). Pre-existing upstream; recorded as D13.
  - `python3 -m unittest discover -s tests/tools` → **Ran 18 tests, OK**.
  - `python3 tests/check_fixtures.py` → **0 fixtures, 0 errors** (no captures exist yet).

## Open questions for the owner
1. Tell Cyclotronic about the kcwongjoe/directshow_camera attribution? (HC-0 §5)
2. Release tag naming (default `v4.0.0-qewave.N`). Needed by Phase 8.

## Blocked
- Anything needing Qt/OpenCV/libusb/v4l2 locally (Phases 2–4 builds) until HC-0 packages are installed; CI can build meanwhile.

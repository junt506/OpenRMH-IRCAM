# OpenRMH-IRCAM — cross-platform edition

[![port](https://github.com/junt506/OpenRMH-IRCAM/actions/workflows/port.yml/badge.svg)](https://github.com/junt506/OpenRMH-IRCAM/actions/workflows/port.yml)

An open-source viewer and analysis tool for low-cost USB thermal cameras (InfiRay, Thermal Master, TOPDON, UNI-T,
HTI and others), now running natively on **Linux (Fedora)** and **Windows**. It shows a live radiometric image,
measures temperatures (spots, regions, lines), draws histograms, plots and 3D surfaces, tracks warm objects, records
and replays sessions, and exports temperature data (CSV, with MATLAB examples).

This fork ([junt506/OpenRMH-IRCAM](https://github.com/junt506/OpenRMH-IRCAM)) ports
[Cyclotronic/OpenRMH-IRCAM](https://github.com/Cyclotronic/OpenRMH-IRCAM), the community repository of Rune Mark
Hansen's IRCAM Thermal Viewer, to a cross-platform program (version 4.0) while the original Windows program keeps
building unchanged.

> **Status:** release candidate **v4.0.0-qewave.1**, being tested with a Thermal Master P2 on Fedora 42. Every
> feature of the original is ported; other cameras on the supported list are untested on Linux — reports welcome.

## Download and install

- **Fedora:** the RPM (`openrmh-ircam-<version>.fc42.x86_64.rpm`): `sudo dnf install ./openrmh-ircam-*.rpm`. Or build
  and install for your user: one `dnf` line, then `scripts/install-linux.sh` — see [`docs/LINUX.md`](docs/LINUX.md).
- **Windows 10/11 (x64):** `OpenRMH-IRCAM-<version>-qt-setup.exe` installs the new program next to the original
  (unsigned: SmartScreen may warn).
- Until the first tagged release, both come from the latest run of the **port** workflow (GitHub → Actions → port →
  Artifacts: `rpm`, `OpenRMH-IRCAM-4-windows-installer`).

The original Windows program (3.0) and its releases: [Cyclotronic/OpenRMH-IRCAM](https://github.com/Cyclotronic/OpenRMH-IRCAM/releases/latest).

## Origin, status and intent

OpenRMH-IRCAM is an **unofficial community repository** of the source code of **IRCAM Thermal Viewer**, written by
**Rune Mark Hansen**. On 24-25 September 2026 the author announced that the complete source is released for everyone to
use, copy, modify and own for free, and shared it publicly. He did not name a licence, so this repository applies the
[MIT licence](LICENSE) with him as copyright holder ([`NOTICE.md`](NOTICE.md) has the details).

What this repository is for:

- **Keeping the author's work identifiable.** His code and headers are unchanged; changes made here are small, separate and
  listed in [`NOTICE.md`](NOTICE.md). Git history shows who changed what.
- **Making it easy to build.** The original share is about 9 GB, most of it Visual Studio build output and caches. This
  repository is source only (about 40 MB, most of it the user manual's screenshots); `scripts/fetch-deps.ps1` downloads the third-party libraries and a GitHub Actions
  workflow builds it on every push.
- **Staying stand-alone.** The program has no licence check, and its source contains no networking code. Its only
  outward action is opening a web link in your default browser when you click one.
- **Coordinating with the author.** If he publishes his own repository, this one will be aligned with it rather than compete.

Author: Rune Mark Hansen - <https://rmg-engineering.com/>

## Features

- Live view from USB thermal cameras (V4L2 / libusb on Linux, DirectShow / WinUSB on Windows) with temperature range
  switching and shutter calibration where the camera has them
- Cursor, spot, ROI and line temperature measurement; temperature alarms, periodic triggers, data logging
- Emissivity table, colour palettes, colour bar, histogram, 2D plot, 3D surface (smooth, with read-out and STL export)
- A physical temperature model (emissivity in radiance) for the P2 family, with the original's formula as a switch
- Smart tracking of warm objects with zoomed tiles; Clear view; undo / redo
- Snapshot and recording analysis (playback of RAW recordings, no camera needed); full-frame temperature export

## User manual

[`docs/manual/manual.md`](docs/manual/manual.md) - the author's user manual, updated for 3.0.0 as a community edition. Chapter 14
covers the cross-platform edition (4.0).
GitHub Actions builds it into a PDF on every push; the installer and the portable zip include it as
`IRCAMSoftwareManual.pdf` (the installer also adds a Start Menu shortcut), and each release attaches it. The program's
**User Guide** button opens it in your default PDF viewer.

## Supported cameras

See [`docs/SUPPORTED-CAMERAS.md`](docs/SUPPORTED-CAMERAS.md). **Choose your exact model in the camera list** — many
cameras appear to Windows as the generic name "USB Camera", so the list entry, not auto-detection, tells the
program which protocol to use. (Thermal Master P2 Pro → *"InfiRay Or Thermal Master P2Pro"*.)

## Build

**Linux (Fedora):** see [`docs/LINUX.md`](docs/LINUX.md): one `dnf` line, then `scripts/install-linux.sh` builds the
cross-platform viewer and adds it to your application menu. Developers: CMake presets (`cmake --preset
linux-gcc-debug`, `ctest --preset linux-gcc-debug`).

**Windows, the cross-platform viewer:** Visual Studio 2022 and Qt 6.8 (MSVC 64-bit): `cmake --preset
windows-msvc-release`, then the installer as in [`docs/BUILDING.md`](docs/BUILDING.md).

**Windows, the original program (3.0):** Windows 10/11, Visual Studio 2022 (C++ desktop, C++/CLI, ATL, .NET
Framework 4.7.2 targeting pack).

```powershell
git clone https://github.com/junt506/OpenRMH-IRCAM.git
cd OpenRMH-IRCAM
.\scripts\fetch-deps.ps1      # downloads OpenCV 4.9.0, GLFW 3.4, GLEW 2.3.1, C++/WinRT (~200 MB, not stored in git)
.\scripts\build.ps1           # Release|x64  ->  src\x64\Release\IRCAM Thermal Viewer.exe
```

Details, prerequisites and troubleshooting: [`docs/BUILDING.md`](docs/BUILDING.md).

## Repository layout

```
core/         portable C++20 library: the author's calculations, palettes and file formats, the temperature model
camera/       camera backends (V4L2, libusb, DirectShow, replay, synthetic)
render/       OpenGL 3.3 renderer (palettes, upscalers)
app/          the Qt 6 programs (app/quick: the viewer)
packaging/    Linux RPM and udev rule, Windows installer of the viewer
tests/        unit, app and cross-check tests (ctest)
tools/        ircam-doctor, ircam-capture, ircam-raw and other command-line tools
src/          the original program: Visual Studio solution and source (C++/CLI WinForms + OpenGL)
  res/          icons/images the build needs
installer/    Inno Setup script for the Windows installer (see docs/BUILDING.md)
scripts/      fetch-deps.ps1, build.ps1, build-manual.py
docs/         building, supported cameras, architecture, developer guide
  manual/       user manual source (Markdown + screenshots) and its PDF build settings
examples/     MATLAB scripts that read the CSV exports
deps/         (git-ignored) third-party libraries fetched by the script
```

## Licence

[MIT](LICENSE) - copyright Rune Mark Hansen. Third-party libraries keep their own licences; see [`NOTICE.md`](NOTICE.md).

## Contributing

See [`CONTRIBUTING.md`](CONTRIBUTING.md). Issues and pull requests are welcome (contributions are accepted under the MIT licence);
[`docs/DEVELOPER-GUIDE.md`](docs/DEVELOPER-GUIDE.md) explains how a frame flows through the program and how to add a camera model.
See [`CHANGELOG.md`](CHANGELOG.md) for what changed in each release. Please do not commit binaries, downloaded
dependencies, licence keys or personal paths (see `.gitignore`).

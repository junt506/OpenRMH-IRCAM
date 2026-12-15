# Notice: authorship, licence status, third-party components

## Authorship

The application source in `src/` was written by **Rune Mark Hansen** (about 33 files carry the header
`Author: Rune Mark Hansen`, first dated 2022–2023). Copyright in that code belongs to the author unless
and until it is licensed to others. **No licence file accompanied the source we received.**

Name note: about 33 source headers read `Author: Rune Mark Hansen`, while the program's title bar text and one header
(`RMH_LiveView_ZoomWindow.h`) read `Rune Mark Glendorf`. Both are in the author's own release; this repository has not
changed either. The `LICENSE` copyright line uses the name in the majority of headers and will be updated if the author
asks for a different form.

## Licence

On 24-25 September 2026 the original author announced, on the project's community Discord server, that the complete
source of IRCAM Thermal Viewer is released for everyone to use, copy, modify and own for free, and shared it publicly
(OneDrive). He did not name a licence. This repository applies the **MIT License** (see [`LICENSE`](LICENSE)) as the standard licence that
best matches that intent, with **Rune Mark Hansen** as copyright holder. New contributions are accepted under the same terms.

The MIT licence covers the source released by the author. It does **not** relicense the third-party libraries listed below, which
keep their own licences. All source files in this repository come from the author's release and are attributed to him as the
releasing party; where a file carries a notice naming someone else, that notice governs that file.

If the author prefers a different licence, this can be changed by him; contact the maintainers.

## Who holds the copyright

Everything is offered under the MIT licence in [`LICENSE`](LICENSE); the table says whose copyright each part is.
Git history is the detailed record (`git log`, `git blame`).

| Part | Copyright |
|---|---|
| `src/*.h`, `src/*.cpp`, `src/*.resx`, solution and project, `examples/matlab/` (the original program) | Rune Mark Hansen. Files carry `Author: Rune Mark Hansen` where the author added a header. |
| Changes made for this repository to those files: `src/*.vcxproj` (dependency paths, no TurboActivate, runtime-DLL copy step), `src/*.rc` (relative icon path), `examples/matlab/` (removed personal paths) | Cyclotronic, contributed under the same MIT licence. The files remain principally the author's. |
| `docs/manual/manual.md` and `docs/manual/media/` (the user manual) | Rune Mark Hansen. Converted from the Word manual in his source release; the community-edition changes listed at the top of the manual are by Cyclotronic, under the same MIT licence. |
| `scripts/`, `.github/`, `src/OpenRMH-IRCAM.deps.props`, `docs/` (other than the manual text and screenshots), `README.md`, `NOTICE.md` | Cyclotronic (files created for this repository carry an SPDX header). |
| DirectShow camera layer (`src/ds_*`, `abstract_ds_camera.*`, `camera_device.*`, `uvc_camera*`, `cv_mat_convertor.*`, `qedit.h`) | **Ka Chun Wong (2020), MIT** — from [kcwongjoe/directshow_camera](https://github.com/kcwongjoe/directshow_camera); see "DirectShow camera layer: origin identified" below. Modifications as released by Rune Mark Hansen. |
| Other files noted below | Released by Rune Mark Hansen as part of his source release. The files carry no other author or licence notice. |
| Libraries downloaded by `scripts/fetch-deps.ps1` (not in this repository) | Their own authors and licences - see the table further below. |

## Comment translation

The source comments were originally written in Danish. They were translated to English (about 7,000 comment lines in 52
files) without changing any code: for every file, the source with comments stripped is identical before and after, line
counts are unchanged, and each file keeps its original text encoding and line endings. The translation is a plain reading of
the author's comments, not a rewrite; comments that were commented-out code were left as they were. Translation errors are
possible - please open an issue or a pull request. The original Danish text remains in git history.

## Files whose exact authorship is not stated in the files

Everything below was released by the author with the rest of the source, and is treated as part of that release. The files
themselves do not say who first wrote them. If an upstream origin or a different copyright holder is identified, attribution
will be added here and in the files; please open an issue.

| Path | What it is | Note |
|---|---|---|
| `src/qedit.h` | Legacy Microsoft DirectShow header (removed from the modern Windows SDK) | Widely re-distributed workaround; origin noted in its first lines. Also present, unchanged, in kcwongjoe/directshow_camera (below). |
| `src/res/MainIcon.ico`, `MaxTrackS.png`, `MinTrackS.png` | Application icon and two UI images | Released by the author with the source. |
| `examples/matlab/*.m` | MATLAB examples for the CSV exports | Author's scripts. |

## DirectShow camera layer: origin identified

The DirectShow/UVC camera access layer was earlier listed here as "origin not stated". It comes from
**[kcwongjoe/directshow_camera](https://github.com/kcwongjoe/directshow_camera)**, MIT licence,
"Copyright (c) 2020 Ka Chun Wong". The licence text is in
[`third_party/directshow_camera/LICENSE`](third_party/directshow_camera/LICENSE) and must ship with every Windows build.

Evidence (checked 2026-12-08 by the qewave fork): the 30 files below were compared with that repository at commit
`a19fde8` (2024-02-23). Each differs by 0–77 diff lines (line endings ignored); `ds_camera_device.cpp`,
`ds_camera_utils.cpp` and `qedit.h` are identical. The differences seen in `uvc_camera.cpp` are additions made for this
program (`forceExpectedFrameBufferSize`, a `maxBytes` bounds check).

`abstract_ds_camera.{h,cpp}`, `camera_device.{h,cpp}`, `cv_mat_convertor.{h,cpp}`, `ds_camera.{h,cpp}`,
`ds_camera_device.{h,cpp}`, `ds_camera_properties.{h,cpp}`, `ds_camera_property.{h,cpp}`, `ds_camera_stub.{h,cpp}`,
`ds_camera_stub_default.h`, `ds_camera_utils.{h,cpp}`, `ds_grabber_callback.{h,cpp}`, `ds_guid.h`, `ds_libs_setting.h`,
`ds_video_format.{h,cpp}`, `qedit.h`, `uvc_camera.{h,cpp}`, `uvc_camera_looper.{h,cpp}`.

`cv_mat_convertor.h` additionally cites OpenCV's `cap_dshow.cpp` as a reference.

## Cross-platform fork (qewave)

The fork at [junt506/OpenRMH-IRCAM](https://github.com/junt506/OpenRMH-IRCAM) ports the program to Linux (Fedora) while
keeping the Windows build. Rune Mark Hansen's routines keep his headers, names and file formats; they are moved into a
portable core library rather than rewritten. Plan and rationale: [`docs/port/HANDOVER.md`](docs/port/HANDOVER.md),
[`docs/DECISIONS.md`](docs/DECISIONS.md).

| Part | Copyright |
|---|---|
| New files of the port (`core/`, `camera/`, `render/`, `app/`, `tools/`, `packaging/`, `docs/port/`, `docs/PARITY.md`, `docs/DEFECTS.md`, `docs/DECISIONS.md`, `PROGRESS.md`, `CLAUDE.md`) | qewave and contributors, MIT. Files carry `SPDX-License-Identifier: MIT`. |
| Code moved from `src/` into `core/` | Remains Rune Mark Hansen's (MIT). Moved files keep his header; changes are by qewave and contributors under the same licence. |

Additional third-party components used by the port (all linked dynamically, never statically, in release builds):

| Library | Licence | Used for |
|---|---|---|
| Qt 6 | LGPL-3.0 (dynamic linking; the Windows installer ships Qt's own DLLs and `licenses/Qt-LGPL-3.0.txt`, `Qt-GPL-3.0.txt` from `packaging/windows/licenses/`; Linux uses the system's Qt) | cross-platform UI |
| libusb | LGPL-2.1 | vendor USB commands on Linux |
| doctest (vendored header, `third_party/doctest/`) | MIT | unit tests only, not shipped |
| stb_image / stb_image_write (vendored, `third_party/stb/`) | Public domain or MIT (`third_party/stb/LICENSE`) | RAW snapshot PNG reading and writing |
| nlohmann/json v3.12.0 (vendored header, `third_party/nlohmann/`) | MIT (`third_party/nlohmann/LICENSE.MIT`) | camera profiles (`core/cameras/*.json`) |

Qt in the Windows installer is the unmodified Qt 6.8 release (source: https://download.qt.io/official_releases/qt/);
its DLLs sit beside the program and can be replaced with another build of the same Qt version.

## Third-party libraries (fetched by `scripts/fetch-deps.ps1`, not stored in this repository)

| Library | Version | Licence | Used for |
|---|---|---|---|
| OpenCV | 4.9.0 | Apache-2.0 (bundled FFmpeg DLL: LGPL-2.1+ — see OpenCV's `LICENSE_FFMPEG.txt`) | image processing, video handling |
| GLFW | 3.4 | zlib/libpng | OpenGL windows/contexts |
| GLEW | 2.3.1 | Modified BSD / MIT (Mesa, Khronos) | OpenGL extension loading |
| Microsoft.Windows.CppWinRT | 2.0.240405.15 | MIT | build-time C++/WinRT support |

If you distribute a built program (an installer or zip), ship each library's licence text with it, and note that the
OpenCV FFmpeg DLL is LGPL — keep it as a separate DLL.

## Deliberately NOT in this repository

- **LimeLM TurboActivate** (`TurboActivate.dll/.lib/.h`): proprietary licensing SDK. The published source does not call it
  (the licence check is commented out in `RMH_ThermalCameraSupport_Library.cpp`), so the link dependency was removed.
- Microsoft VC++ redistributables, prebuilt executables, the original installer, and the author's Visual Studio
  build output, `.vs` cache, `.user` files and `.aps` resource cache.
- Adobe Acrobat / VBA COM interop assemblies (not referenced by the code).
- Third-party PDFs and logos from the original file share (image-processing textbook chapters, partner/Discord/Windows logos).
- The Word original of the user manual, which is part of the author's source release: `docs/manual/` holds its converted,
  edited form, and the 29 MB `.docx` adds nothing the Markdown doesn't.
- The author's installer script, sample data, and website/Discord links beyond what is compiled into source —
  add them only with the author's approval.

## Personal / identifying content to review before publishing

- `src/RMH_Application_Information.h` — a Discord invite link.
- `src/WelcomeScreen.h` — "Visit My Website: https://rmg-engineering.com/" and a contact prompt.
- File headers naming the author. (These are attribution and should normally stay.)

The icons and logo in `app/resources/` (and the splash picture `app/resources/splash.png`, from `src/SplashScreen.resx`; the Linux menu icon
`packaging/linux/openrmh-ircam.png`, the 256 px image of `src/res/MainIcon.ico`) are the author's, extracted unchanged from the legacy `.resx` files (same licence as the original project).

The fonts in `app/resources/fonts/` are bundled unmodified under the SIL Open Font License 1.1 (licence texts next to
them): Big Shoulders Display (Copyright 2019 The Big Shoulders Project Authors) and Martian Mono (Copyright 2021 The
Martian Mono Project Authors), from the google/fonts repository.

The line icons in `app/resources/icons/` were drawn for this port (`tools/ui/make_icons.py`, MIT).

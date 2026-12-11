<!-- SPDX-License-Identifier: MIT -->
# HC-0 — packages, udev rule, P2 description (2026-12-09)

**Result: pass** (on the owner's desktop, after the enumeration problem below).

| Check | Result |
|---|---|
| Packages (`HARDWARE_TEST_REQUEST.md` §1) | installed; the only dnf message was a dead third-party PyCharm Copr repo (404), unrelated |
| udev rule | `/etc/udev/rules.d/70-openrmh-ircam.rules` installed; `/dev/thermal-p2 -> video2` (capture node, index 0) |
| `lsusb` | `3474:4281`, Manufacturer "Raysentek Co.,Ltd", Product "Camera", bcdDevice 2.00, bcdUSB 2.00 |
| Formats | `YUYV 256x194 @ 25 fps` (picture only, **the default after plug-in**) and `YUYV 256x386 @ 25 fps` |
| Access | `user:qewave:rw-` on the P2's nodes (logind uaccess) |
| Kernel | 6.19.14-108.fc42.x86_64 (desktop and laptop) |

## Facts about the P2 (for Phases 2 and 6)

- UVC 1.10, two interfaces (VideoControl, VideoStreaming); `MaxPower 100mA`; streaming EP 0x81, 1024-byte packets;
  interrupt EP 0x83 on the control interface.
- **No UVC controls and no extension unit**: input terminal and processing unit both have `bmControls 0x00000000`,
  `v4l2-ctl --list-ctrls` is empty. Range/shutter control, if it exists, is not standard UVC (Phase 6, HC-4).
- The camera starts in 256×194; the backend must request 256×386 explicitly (it does, from the camera profile).
- `dwMaxVideoFrameBufferSize` 99328 (194 rows) / 197632 (386 rows) = width × rows × 2.
- USB autosuspend defaults to `auto` for the P2.
- The serial number is in the owner's local `hc0-p2-info.txt` and deliberately not recorded here.

## Desktop enumeration problem (found during HC-0)

> **Resolved 2026-12-09 21:16 (owner's desktop):** the P2 enumerates **every time, within ~1 s**, on a **CPU-controller
> USB port** (Raphael xHCI 1022:15b7, port `7-2`) connected **directly through a passive USB-C-to-A adapter** — 5/5
> plug-ins (21:16:56, 21:18:21, 21:18:40, 21:18:57, 21:19:17), each with one `device descriptor read/64, error -71`
> that the kernel's retry absorbs. The failures were on the **chipset** controllers (AMD 600-series 1022:43f7,
> ASMedia-designed: ports `1-3`, `3-1`, `3-2`, `3-3.4`; 4 successes in ~140 attempts) and on every port **through
> the hub chip (VIA 2109:2210) inside the owner's USB-C socket cable**. Earlier CPU-port attempts had all gone through
> that hub. No setting, BIOS, kernel or hardware change was needed: use a CPU-controller port, no hub in between.
> Research behind this: `reports/P2 camera USB failure on AMD.md` in the owner's project folder (not in the repo).

On the owner's desktop (AMD 600-series chipset + Raphael CPU USB controllers) the P2 fails USB enumeration most of
the time on every port: `device descriptor read/64, error -71` behind hubs, `Device not responding to setup
address` / `device not accepting address N, error -71` on root ports. It enumerates normally on the owner's laptop
(same kernel) and on a Windows PC (same cable).

- usbmon capture (Secure Boot blocks dynamic debug, `usbmon` works): after a port reset the P2 **answers
  GET_DESCRIPTOR(64) at address 0 every time**, then never completes the xHCI Address Device (SET_ADDRESS), with
  either enumeration scheme (`old_scheme_first` N or Y).
- Not the cause: suspend/resume (cold boot same), the cable (two cables), the hub in the owner's USB-C socket cable
  (fails on root ports too), `usbcore.quirks=2109:2210:o`.
- It did enumerate on the first try at 18:52:56 and at 19:59:37 (root port `1-3`); the second time, `old_scheme_first`
  was `Y` and nothing else had changed. Once enumerated it stays and streams perfectly (HC-1).
- Open: whether `usbcore.quirks=3474:4281:p` (short SET_ADDRESS timeout) plus automatic port restarts make
  connecting reliable; whether `old_scheme_first=Y` on a root port helps more than once. To be measured with replugs.
- Lesson for users and `ircam-doctor`: a camera that never enumerates is invisible to software; the docs must point
  at `journalctl -k` (`error -71`) and suggest another computer or USB controller.

## Packages installed at HC-0

The list the owner installed (CI's `fedora-package-names` job checks that every name still exists on Fedora 42):

```bash
sudo dnf install -y git gh cmake ninja-build gcc-c++ clang clang-tools-extra ccache \
  qt6-qtbase-devel qt6-qttools-devel qt6-qtsvg-devel qt6-qtmultimedia-devel \
  opencv-devel libusb1-devel libv4l-devel v4l-utils \
  mesa-libGL-devel mesa-libEGL-devel glfw-devel glew-devel \
  python3-pip python3-numpy python3-pytest \
  rpm-build rpmdevtools rpmlint appstream desktop-file-utils \
  usbutils systemd-devel libcanberra-devel xorg-x11-server-Xvfb libasan libubsan
```

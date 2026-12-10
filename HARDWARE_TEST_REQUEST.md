<!-- SPDX-License-Identifier: MIT -->
# HARDWARE CHECKPOINTS HC-0 and HC-1 — packages and permissions, then first light with the P2

**Goal (one sentence):** install the build dependencies and the camera udev rule (needs root, so only you can do it),
and capture what the Thermal Master P2 reports about itself so Phase 2 and Phase 6 can be written against facts.

**HC-1 (section 7) needs no sudo and no new packages**: you can do it before, after or without HC-0. Work
continues on the rest of Phase 2 while either is pending.

## 0. Run HC-0 and HC-1 on the laptop (the desktop's USB does not connect the P2)

The P2 fails the USB handshake on every port of the desktop (`error -71`), but connects normally on the laptop
(same Fedora 42). So run both checkpoints on the **laptop**. These steps replace sections 1–3 and 7 there; the
pass/fail tables (sections 4 and 9) are unchanged. About 25 minutes in total.

**On the laptop** (copy-paste each block; one `sudo` block):

```bash
# 1. Packages for the tools (needs sudo, ≈ 3 min)
sudo dnf install -y git cmake ninja-build gcc-c++ v4l-utils usbutils acl
```

```bash
# 2. Get the project (no sudo)
git clone https://github.com/junt506/OpenRMH-IRCAM.git ~/OpenRMH-IRCAM
cd ~/OpenRMH-IRCAM
```

```bash
# 3. Camera udev rule (needs sudo), then unplug and replug the P2
sudo install -m 0644 packaging/linux/70-openrmh-ircam.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules && sudo udevadm trigger
```

4. With the P2 plugged in, run the **section 3** block below, but start it with `cd ~/OpenRMH-IRCAM` instead of the
   desktop path.
5. Build and run HC-1 (sections 8 and 9 below are the same on the laptop):

```bash
cd ~/OpenRMH-IRCAM
cmake --preset linux-gcc-release && cmake --build --preset linux-gcc-release --target ircam-doctor ircam-capture
```

**Then bring the results to the desktop:** copy `~/OpenRMH-IRCAM/hc0-p2-info.txt` and the whole
`~/OpenRMH-IRCAM/hc1/` folder into `/home/qewave/Projects/thermal/OpenRMH-IRCAM/` on the desktop (USB stick,
`scp`, whatever is easiest), and say "HC-0 done" / "HC-1 done". Nothing is uploaded anywhere.

Also useful (one line, laptop): `{ uname -r; lsusb -t; } > hc0-laptop-usb.txt` — copy that file over too, so
the desktop problem can be compared against a machine where it works.

## 1. Install packages (≈ 5 min, needs sudo)

```bash
sudo dnf install -y git gh cmake ninja-build gcc-c++ clang clang-tools-extra ccache \
  qt6-qtbase-devel qt6-qttools-devel qt6-qtsvg-devel qt6-qtmultimedia-devel \
  opencv-devel libusb1-devel libv4l-devel v4l-utils \
  mesa-libGL-devel mesa-libEGL-devel glfw-devel glew-devel \
  python3-pip python3-numpy python3-pytest \
  rpm-build rpmdevtools rpmlint appstream desktop-file-utils \
  usbutils systemd-devel libcanberra-devel xorg-x11-server-Xvfb libasan libubsan
```

If dnf says a package name is unknown, drop that one name, re-run, and paste the message back.

## 2. Install the camera udev rule (≈ 1 min, needs sudo)

```bash
cd /home/qewave/Projects/thermal/OpenRMH-IRCAM
sudo install -m 0644 packaging/linux/70-openrmh-ircam.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules && sudo udevadm trigger
```

Then **unplug and replug** the camera.

## 3. Plug in the P2 and collect its description (≈ 2 min, no sudo)

Copy-paste this whole block; it writes one file:

```bash
cd /home/qewave/Projects/thermal/OpenRMH-IRCAM
{
  echo "### lsusb";            lsusb -d 3474: ; echo
  echo "### lsusb -v";         lsusb -d 3474: -v 2>&1 | head -400; echo
  echo "### list-devices";     v4l2-ctl --list-devices; echo
  echo "### symlink";          ls -l /dev/thermal-p2; echo
  echo "### formats";          v4l2-ctl -d /dev/thermal-p2 --list-formats-ext; echo
  echo "### controls";         v4l2-ctl -d /dev/thermal-p2 --list-ctrls-menus; echo
  echo "### all";              v4l2-ctl -d /dev/thermal-p2 --all; echo
  echo "### acl";              for d in /dev/video*; do getfacl -p "$d" 2>/dev/null | grep -E '^# file|^user:'; done; echo
  echo "### usb power";        for d in /sys/bus/usb/devices/*; do [ "$(cat $d/idVendor 2>/dev/null)" = 3474 ] && echo "$d power/control=$(cat $d/power/control)"; done
  echo "### kernel";           uname -r
} > hc0-p2-info.txt 2>&1; echo "wrote $(wc -l < hc0-p2-info.txt) lines to hc0-p2-info.txt"
```

## 4. What to look for (pass / fail)

| Check | Pass |
|---|---|
| `lsusb -d 3474:` | shows `3474:4281` |
| `/dev/thermal-p2` | symlink exists (proves the udev rule matched) |
| formats | lists `YUYV` with `256x386` at `25.000 fps` |
| acl | your user appears on the `/dev/video*` nodes of the P2 |

If `lsusb` shows a different product ID, that is important — say so; the code must not confuse the P2 with the
P2 Pro (`0bda:5830`) or the P2 Max (`3474:42b2`).

## 5. What to send back

- The file `hc0-p2-info.txt` (paste it, or just say "done" — I can read it from the working folder).
- Any dnf error from step 1.
- **Two decisions only you can make:**
  1. The DirectShow camera code in `src/` turned out to be from **kcwongjoe/directshow_camera** (MIT, © 2020 Ka Chun Wong).
     I have credited it in `NOTICE.md` and added its licence file in the fork. Do you want to tell the upstream
     maintainers (Cyclotronic) so they can fix the attribution too? I will not contact them unless you say so.
  2. Release tag naming for the new app — `v4.0.0-qewave.N` is the default. Not needed until Phase 8; answer whenever.

## 6. Time needed

About **10 minutes** in total.

---

# HC-1 — first light: does the port read the P2 correctly? (≈ 15 min, no sudo)

**Goal (one sentence):** capture from the real P2 with the port's own V4L2 code and check frame rate, dropped
frames, the frame layout and plausible temperatures.

## 7. Build the two tools (≈ 2 min)

```bash
cd /home/qewave/Projects/thermal/OpenRMH-IRCAM
git checkout main && git pull
export PATH=/home/qewave/Projects/thermal/.venv-tools/bin:$PATH
cmake --preset linux-gcc-release && cmake --build --preset linux-gcc-release --target ircam-doctor ircam-capture
```

## 8. Run them (≈ 10 min)

Plug in the P2, point it at the room (not at a person or a window), and let it **warm up for 5 minutes**. Then:

```bash
mkdir -p hc1
build/linux-gcc-release/tools/ircam-doctor --frames 250 2>&1 | tee hc1/doctor.txt
build/linux-gcc-release/tools/ircam-capture --frames 250 --raw-snapshot --raw-avi --out hc1 2>&1 | tee hc1/capture.txt
```

Then hold your **open hand** about 30 cm in front of the lens, filling most of the picture, and run:

```bash
build/linux-gcc-release/tools/ircam-capture --frames 50 --raw-snapshot --out hc1/hand 2>&1 | tee hc1/hand.txt
```

Last, the replug check. Run this, and within its 20 seconds **unplug the P2, wait 3 seconds, plug it back in**:

```bash
build/linux-gcc-release/tools/ircam-doctor --no-grab --watch 20 2>&1 | tee hc1/replug.txt
```

## 9. What to look for (pass / fail)

| Check | Where | Pass |
|---|---|---|
| Camera found | `doctor.txt` | lists `3474:4281` with `camera 18: Thermal Master P2, pool 4` and `access: read/write OK` |
| Frame rate | `doctor.txt`, `capture.txt` | `25.00 ± 0.5 fps` over the 250 frames (10 s) |
| Dropped frames | same | `lost 0` |
| Frame layout | same | `row 193 marker: found` |
| Room temperature | `capture.txt` | `firmware temperature ... mean` between 15 and 35 °C |
| Hand | `hand.txt` | `max` between 30 and 36 °C |
| Replug | `replug.txt` | one `REMOVED` and one `ADDED` line for `3474:4281` |

A fail is useful too: send it back exactly as it is. Don't retry until it passes.

## 10. What to send back

Say **"HC-1 done"**. Everything is in `hc1/` in the working folder, which I can read: `doctor.txt`, `capture.txt`,
`hand.txt`, `replug.txt`, the `SnapShotRAW_*.png` files and the `RAWRecording_*.avi`. If you can, also tell me the room
temperature from any thermometer. The room snapshot becomes the first P2 test fixture (`tests/fixtures/`, following
`docs/HARDWARE-VALIDATION.md`); nothing leaves your machine unless you agree to commit it.

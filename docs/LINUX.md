<!-- SPDX-License-Identifier: MIT -->
# Using the IRCAM Thermal Viewer on Linux (Fedora)

The port runs natively on Fedora 42 (other distributions with Qt 6.8+ should work too). There is no package yet
(Phase 8); this builds it from the source and installs it for your user, in about five minutes.

## 1. Install the build tools and Qt (once, needs your password)

```bash
sudo dnf install -y git cmake ninja-build gcc-c++ pkgconf-pkg-config libusb1-devel qt6-qtbase-devel \
  qt6-qtdeclarative-devel qt6-qtsvg mesa-dri-drivers
```

## 2. Get the source and install

```bash
git clone https://github.com/junt506/OpenRMH-IRCAM.git
cd OpenRMH-IRCAM
scripts/install-linux.sh
```

It builds the viewer and installs it into `~/.local` (nothing outside your home folder, no sudo): **IRCAM Thermal
Viewer** appears in the application menu, and `openrmh-ircam` starts it from a terminal.

## 3. Let the camera be used without root (once, needs your password)

```bash
sudo install -m 0644 packaging/linux/70-openrmh-ircam.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules && sudo udevadm trigger
```

Then unplug and replug the camera.

## Use

Start the viewer, open **SETTINGS**, choose the camera (e.g. "Thermal Master P2") and press **CONNECT**. The
**ABOUT** screen has the user guide; your settings are kept between runs.

## Update

```bash
cd OpenRMH-IRCAM
git pull
scripts/install-linux.sh
```

## Remove

```bash
scripts/install-linux.sh --uninstall
```

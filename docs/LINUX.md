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

## The RPM package (instead of the script)

The RPM installs the program system-wide as `openrmh-ircam`, with its menu entry, icon, AppStream data and the camera
rule (so step 3 above is not needed). Every pull request's CI builds it: open the **port** workflow run on GitHub,
then **Artifacts → rpm**, and unzip it. Or build it yourself:

```bash
sudo dnf install -y rpm-build rpmlint dnf5-plugins
sudo dnf builddep -y packaging/linux/openrmh-ircam.spec
packaging/linux/build-rpm.sh          # no root; from the last commit; the packages land in build/rpm/
```

Then install it (and unplug and replug the camera once):

```bash
sudo dnf install ./build/rpm/RPMS/x86_64/openrmh-ircam-4.0.0-1.fc42.x86_64.rpm
```

Remove it with `sudo dnf remove openrmh-ircam`. If you used the script before, remove that copy first
(`scripts/install-linux.sh --uninstall`) so only one appears in the menu.

### COPR (so `dnf` keeps it up to date) - for the repository owner

COPR builds the RPM from the source RPM on Fedora's servers. It needs a Fedora account, so it is a one-off for you:

1. Sign in at <https://copr.fedorainfracloud.org> with a Fedora account and create a project `openrmh-ircam` with
   the chroots `fedora-42-x86_64` (and `fedora-rawhide-x86_64` if you like).
2. Upload `build/rpm/SRPMS/openrmh-ircam-4.0.0-1.fc42.src.rpm` there (Builds → New build → Upload).
3. On any Fedora machine: `sudo dnf copr enable <your-fas-name>/openrmh-ircam && sudo dnf install openrmh-ircam`.

The spec's source is GitHub's archive of the tag `v4.0.0`; tag the release before letting COPR fetch it itself.

#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# Build the IRCAM Thermal Viewer (the Qt Quick viewfinder) and install it for this user: no sudo, nothing outside
# your home folder. It adds "IRCAM Thermal Viewer" to the application menu and an `openrmh-ircam` command.
#
#   scripts/install-linux.sh              build and install (into ~/.local)
#   scripts/install-linux.sh --uninstall  remove what it installed
#   PREFIX=/some/dir scripts/install-linux.sh   install somewhere else
#
# Needs (Fedora 42), installed once by you with sudo - the script prints this line when something is missing:
#   sudo dnf install -y git cmake ninja-build gcc-c++ pkgconf-pkg-config libusb1-devel qt6-qtbase-devel
#        qt6-qtdeclarative-devel qt6-qtsvg mesa-dri-drivers
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
PREFIX=${PREFIX:-$HOME/.local}
APP_DIR="$PREFIX/opt/openrmh-ircam"
BIN_LINK="$PREFIX/bin/openrmh-ircam"
DESKTOP="$PREFIX/share/applications/openrmh-ircam.desktop"
ICON="$PREFIX/share/icons/hicolor/256x256/apps/openrmh-ircam.png"
RULE=/etc/udev/rules.d/70-openrmh-ircam.rules
PACKAGES="git cmake ninja-build gcc-c++ pkgconf-pkg-config libusb1-devel qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtsvg mesa-dri-drivers"

if [[ "${1:-}" == "--uninstall" ]]; then
    rm -rf "$APP_DIR"
    rm -f "$BIN_LINK" "$DESKTOP" "$ICON"
    command -v update-desktop-database >/dev/null && update-desktop-database -q "$PREFIX/share/applications" || true
    echo "Removed the IRCAM Thermal Viewer from $PREFIX (your settings are kept)."
    exit 0
fi

# What the build needs.
missing=()
for tool in cmake ninja g++ pkg-config; do command -v "$tool" >/dev/null || missing+=("$tool"); done
if command -v pkg-config >/dev/null; then
    for module in Qt6Quick Qt6QuickControls2 libusb-1.0; do pkg-config --exists "$module" || missing+=("$module"); done
fi
if (( ${#missing[@]} )); then
    echo "Missing: ${missing[*]}"
    echo "Install the build tools and Qt once (Fedora), then run this script again:"
    echo
    echo "  sudo dnf install -y $PACKAGES"
    exit 1
fi

cd "$ROOT"
# The compiler's output (it includes harmless warnings from the original's code) goes to a log; shown when it fails.
LOG="$ROOT/build/install-linux.log"
mkdir -p "$ROOT/build"
echo "Building (release)... the first time takes a few minutes. Details: $LOG"
if ! { cmake --preset linux-gcc-release && cmake --build --preset linux-gcc-release --target ircam-viewfinder; } >"$LOG" 2>&1; then
    echo
    echo "The build failed. The end of $LOG:"
    echo
    tail -n 40 "$LOG"
    exit 1
fi
BUILT="$ROOT/build/linux-gcc-release/app/quick/ircam-viewfinder"
[[ -x "$BUILT" ]] || { echo "The build did not produce $BUILT"; exit 1; }

mkdir -p "$APP_DIR" "$(dirname "$BIN_LINK")" "$(dirname "$DESKTOP")" "$(dirname "$ICON")"
install -m 0755 "$BUILT" "$APP_DIR/ircam-viewfinder"
# The user guide (USER GUIDE on the About screen) is opened from the program folder when it has been built.
[[ -f "$ROOT/build/manual/IRCAMSoftwareManual.pdf" ]] && install -m 0644 "$ROOT/build/manual/IRCAMSoftwareManual.pdf" "$APP_DIR/"
install -m 0644 "$ROOT/packaging/linux/openrmh-ircam.png" "$ICON"
ln -sf "$APP_DIR/ircam-viewfinder" "$BIN_LINK"
sed -e "s|@EXEC@|$APP_DIR/ircam-viewfinder|" -e "s|@ICON@|$ICON|" "$ROOT/packaging/linux/openrmh-ircam.desktop.in" > "$DESKTOP"
chmod 0644 "$DESKTOP"
command -v update-desktop-database >/dev/null && update-desktop-database -q "$PREFIX/share/applications" || true

echo
echo "Installed: $APP_DIR/ircam-viewfinder"
echo "Start it from the application menu (IRCAM Thermal Viewer) or with: $BIN_LINK"
if [[ ! -f "$RULE" ]]; then
    echo
    echo "So the camera can be used without root, install the camera rule once (then unplug and replug the camera):"
    echo
    echo "  sudo install -m 0644 $ROOT/packaging/linux/70-openrmh-ircam.rules $RULE"
    echo "  sudo udevadm control --reload-rules && sudo udevadm trigger"
fi

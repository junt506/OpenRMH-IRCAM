A viewer and analysis tool for USB thermal cameras, for **Linux (Fedora 42)** and **Windows 10/11**: the cross-platform
edition of Rune Mark Hansen's IRCAM Thermal Viewer, with all of its features and some new ones.

## Install

- **Fedora 42:** download the `.x86_64.rpm`, then `sudo dnf install ./openrmh-ircam-*.x86_64.rpm`. Unplug the camera and
  plug it in again, and start **IRCAM Thermal Viewer** from the menu.
- **Windows 10/11 (x64):** run `OpenRMH-IRCAM-…-qt-setup.exe`. It is not signed, so SmartScreen may warn: *More info →
  Run anyway*.
- The **user manual** is the PDF below (chapter 14 covers this edition). `SHA256SUMS.txt` has the checksums.

## What has been tested

- **Linux, with a real camera:** a Thermal Master P2 on Fedora 42. Live view, snapshots, recording, playback and the
  Captures screen were checked by hand; the rest is covered by automated tests.
- **Windows:** built and tested automatically only. **Nobody has used it with a real camera yet.**
- **Other cameras** on the supported list are untested in this edition.
- Temperatures have not been compared with a calibrated reference. The camera can be checked against your own
  thermometer in Settings. Not for medical or safety decisions.

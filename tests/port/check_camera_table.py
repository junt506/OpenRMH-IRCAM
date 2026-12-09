#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
"""Check core/src/cameras.cpp's IRCAM_CAMERAS table against the legacy camera -> pool switch.

The legacy app assigns pools and device-name lists in RMH_IRThermalCamera_ConnectToThermalCamera()
(src/RMH_ThermalCameraSupport_Library.cpp). The core mirrors that switch in an X-macro; this keeps them equal.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LEGACY = ROOT / "src" / "RMH_ThermalCameraSupport_Library.cpp"
CORE = ROOT / "core" / "src" / "cameras.cpp"


def legacy_table():
    text = LEGACY.read_text(encoding="utf-8-sig")
    rows = re.findall(r"case\s+_SupportedThermalCamera_(\w+)\s*:\s*CameraStatus\.ThermalCameraSupportPool\s*=\s*"
                      r"_SupportedThermalCameras_Pool_(\d)\s*;\s*CameraDeviceNamesPointer\s*=\s*(\w+)\s*;", text)
    return {name: (int(pool), names) for name, pool, names in rows}


def core_table():
    text = CORE.read_text(encoding="utf-8")
    block = re.search(r"#define IRCAM_CAMERAS\(X\)(.*?)\n\n", text, re.S).group(1)
    rows = re.findall(r"X\((\w+),\s*(\d),\s*(\w+)\)", block)
    return {name: (int(pool), names) for name, pool, names in rows}


def main():
    legacy, core = legacy_table(), core_table()
    problems = []
    if len(legacy) != 25:
        problems.append(f"expected 25 cameras in the legacy switch, found {len(legacy)}")
    for name in sorted(set(legacy) | set(core)):
        if legacy.get(name) != core.get(name):
            problems.append(f"{name}: legacy {legacy.get(name)} vs core {core.get(name)}")
    for p in problems:
        print("ERROR:", p)
    print(f"{len(core)} cameras checked, {len(problems)} problem(s)")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())

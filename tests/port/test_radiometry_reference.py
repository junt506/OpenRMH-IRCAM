# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
"""Cross-check: the C++ physical temperature model (ircam-raw radiometric) against tests/tools/radiometry_ref.py.

    IRCAM_RAW_TOOL=build/linux-gcc-debug/tools/ircam-raw python3 -m unittest tests/port/test_radiometry_reference.py
"""
import json
import os
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "tools"))
import radiometry_ref as ref  # noqa: E402

TOOL = os.environ.get("IRCAM_RAW_TOOL", str(ROOT / "build" / "linux-gcc-debug" / "tools" / "ircam-raw"))
TOLERANCE_K = 2e-3  # the C++ interpolates a 0.05 K radiance table; the reference is exact

SCENES = [
    # emissivity, reflected C, ambient C, humidity, distance m
    (0.98, 25.1, 25.1, 0.45, 1.0),   # the defaults
    (0.95, 21.0, 24.0, 0.60, 0.3),   # black tape at 0.3 m
    (0.50, 25.0, 25.0, 0.45, 2.5),
    (0.10, 18.0, 22.0, 0.80, 10.0),  # bare metal, far away
    (1.00, 25.0, 25.0, 0.45, 0.0),   # the firmware's own values
]
CELSIUS = [-20.0, 0.0, 22.5, 36.6, 85.0, 150.0, 400.0]


def kelvin64(c):
    return int(round((c + 273.15) * 64))


class RadiometryReference(unittest.TestCase):
    def test_series_matches_known_band_radiance(self):
        # 8-14 um at 300 K: about 37.6 % of sigma T^4 / pi.
        self.assertAlmostEqual(ref.band_radiance(300.0), 54.9334613768, places=8)
        self.assertAlmostEqual(ref.band_kelvin(ref.band_radiance(310.15)), 310.15, places=9)

    def test_identity_at_emissivity_one_and_no_air(self):
        for c in CELSIUS:
            raw = kelvin64(c)
            self.assertAlmostEqual(ref.object_celsius(raw, 1.0, 25.0, 25.0, 0.45, 0.0), raw / 64.0 - 273.15, places=9)

    def test_cpp_agrees(self):
        if not Path(TOOL).exists():
            self.skipTest(f"{TOOL} not built")
        raws = [kelvin64(c) for c in CELSIUS]
        for scene in SCENES:
            out = subprocess.run([TOOL, "radiometric", *map(str, scene), *map(str, raws)], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stderr)
            got = json.loads(out.stdout)
            for raw, value in zip(raws, got):
                want = ref.object_celsius(raw, *scene)
                self.assertLess(abs(value - want), TOLERANCE_K, f"scene {scene}, raw {raw}: C++ {value} vs reference {want}")


if __name__ == "__main__":
    unittest.main()

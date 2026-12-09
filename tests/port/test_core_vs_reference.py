# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
"""Cross-check: the ported C++ core (tools/ircam-raw) against the Python reference decoder (tests/tools/ircam_raw.py).

Two independent implementations of the legacy decode path must agree on every field of the snapshot summary.
A disagreement means one of them is wrong - find out which before changing either (tests/tools/ircam_raw.py docstring).

    IRCAM_RAW_TOOL=build/linux-gcc-debug/tools/ircam-raw python3 -m unittest tests/port/test_core_vs_reference.py
"""
import json
import math
import os
import random
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "tools"))
import ircam_raw as raw  # noqa: E402
from test_ircam_raw import build_pool5_snapshot, build_snapshot  # noqa: E402

TOOL = os.environ.get("IRCAM_RAW_TOOL", str(ROOT / "build" / "linux-gcc-debug" / "tools" / "ircam-raw"))

# Doubles from two implementations of the same formulas; exp/pow may differ in the last bit.
REL_TOL = 1e-11
ABS_TOL = 1e-9


def kelvin64(celsius):
    return int(round((celsius + 273.15) * 64))


def run_tool(png_bytes, range_flag=1):
    with tempfile.NamedTemporaryFile(suffix=".png", delete=False) as f:
        f.write(png_bytes)
        path = f.name
    try:
        out = subprocess.run([TOOL, "summary", path, "--range-flag", str(range_flag)], capture_output=True, text=True)
    finally:
        os.unlink(path)
    if out.returncode != 0:
        raise AssertionError(f"ircam-raw failed ({out.returncode}): {out.stderr}")
    return json.loads(out.stdout)


class CrossCheck(unittest.TestCase):
    def assertSame(self, a, b, path="summary"):
        if isinstance(a, dict):
            self.assertEqual(sorted(a), sorted(b), f"{path}: keys differ")
            for k in a:
                self.assertSame(a[k], b[k], f"{path}.{k}")
        elif isinstance(a, list):
            self.assertEqual(len(a), len(b), f"{path}: length differs")
            for i, (x, y) in enumerate(zip(a, b)):
                self.assertSame(x, y, f"{path}[{i}]")
        elif isinstance(a, float) or isinstance(b, float):
            if a is None or b is None:
                self.assertEqual(a, b, path)
            elif math.isnan(a) or math.isnan(b):
                self.assertTrue(math.isnan(a) and math.isnan(b), f"{path}: {a} vs {b}")
            else:
                self.assertTrue(math.isclose(a, b, rel_tol=REL_TOL, abs_tol=ABS_TOL), f"{path}: python {a!r} != c++ {b!r}")
        else:
            self.assertEqual(a, b, path)

    def check(self, png, range_flag=1):
        expected = raw.decode_snapshot(png, range_flag=range_flag)
        got = run_tool(png, range_flag)
        self.assertSame(expected, got)
        return got

    # ---------------------------------------------------------------- pool 4: Thermal Master P2 (the target camera)
    def p2_snapshot(self, settings=None, seed=1):
        w, h, meta_rows, offset = 256, 386, 194, 194
        rng = random.Random(seed)
        image = [kelvin64(24.0 + rng.uniform(-0.5, 0.5)) for _ in range(w * 192)]
        image[50 * w + 60] = kelvin64(85.0)    # hot spot
        image[150 * w + 200] = kelvin64(4.0)   # cold spot
        return build_snapshot(w, h, 4, meta_rows, image, offset, settings)

    def test_p2_default_settings(self):
        s = self.check(self.p2_snapshot())
        self.assertEqual((s["maximum"]["x"], s["maximum"]["y"]), (60, 50))
        self.assertEqual((s["minimum"]["x"], s["minimum"]["y"]), (200, 150))

    def test_p2_settings_sweep(self):
        for eps in (1.0, 0.95, 0.6):
            for dist in (0, 1, 3):
                for refl in (10.0, 25.0, 40.0):
                    with self.subTest(eps=eps, dist=dist, refl=refl):
                        self.check(self.p2_snapshot({"emissivity": eps, "distance": dist, "reflected": refl,
                                                     "temperature_correction": 0.5}))

    # ---------------------------------------------------------------- pool 2: P2 Pro family
    def test_pool2(self):
        w, h = 256, 384
        rng = random.Random(2)
        image = [kelvin64(30.0 + rng.uniform(-2, 2)) for _ in range(w * 192)]
        self.check(build_snapshot(w, h, 2, 192, image, 192))

    # ---------------------------------------------------------------- pool 5: Thermal Master P3 (3 bytes/pixel file)
    def test_pool5(self):
        w, h = 256, 192
        rng = random.Random(5)
        image = [kelvin64(28.0 + rng.uniform(-3, 3)) for _ in range(w * h)]
        image[10 * w + 20] = kelvin64(120.0)
        for settings in (None, {"emissivity": 0.7, "distance": 2, "temperature_correction": -1.25}):
            with self.subTest(settings=settings):
                s = self.check(build_pool5_snapshot(image, w, h, settings))
                self.assertEqual((s["maximum"]["x"], s["maximum"]["y"]), (20, 10))

    # ---------------------------------------------------------------- pool 6: Thermal Master THOR001 (deci-kelvin)
    def test_pool6(self):
        w, h = 256, 192
        rng = random.Random(6)
        image = [int((25.0 + rng.uniform(-4, 4) + 273.15) * 10) for _ in range(w * h)]
        for correction in (0.0, 0.75):
            with self.subTest(correction=correction):
                self.check(build_snapshot(w, h, 6, 0, image, settings={"temperature_correction": correction}, width_offset=5))

    # ---------------------------------------------------------------- pools 1 and 3: look-up table path
    def lut_snapshot(self, pool, width=256, height=196, seed=3):
        meta_rows = height - round(width / 1.33333333)
        rng = random.Random(seed)
        image = [7000 + rng.randrange(-40, 40) for _ in range(width * (height - meta_rows))]
        rows = 1 if width in (256, 240) else 3
        meta1 = width * (height - meta_rows) - 1
        meta2 = meta1 + width * rows
        fill = {meta1 + 2: 8617, meta2 + 2: int((30.0 + 273.15) * 10), meta2 + 3: int((35.0 + 273.15) * 10), meta2 + 1: 7000}
        for k, value in enumerate([1.0e-3, 2.0, 0.0, 0.0, 1.0], start=1):
            hi, lo = struct.unpack(">HH", struct.pack(">f", value))
            fill[meta2 + 1 + 2 * k + 2] = hi
            fill[meta2 + 2 + 2 * k + 2] = lo
        fill.update({meta1 + 3: 5, meta1 + 4: 6, meta1 + 5: 7100, meta1 + 6: 7, meta1 + 7: 8, meta1 + 8: 6900, meta1 + 13: 7000})
        return build_snapshot(width, height, pool, meta_rows, image, fill=fill)

    def test_pool1_low_and_high_range(self):
        png = self.lut_snapshot(1)
        self.check(png, range_flag=1)
        self.check(png, range_flag=2)

    def test_pool3(self):
        self.check(self.lut_snapshot(3))

    def test_pool1_384_wide(self):
        self.check(self.lut_snapshot(1, width=384, height=292))


if __name__ == "__main__":
    unittest.main()

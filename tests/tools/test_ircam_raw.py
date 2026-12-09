# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Cyclotronic
"""Unit tests for the reference snapshot decoder.  python -m unittest discover -s tests/tools

These use synthetic snapshots built the way the program writes them, so they test the decoder, not a camera.
Real captures are checked by tests/check_fixtures.py.
"""
import math
import struct
import unittest

import ircam_raw as raw


def build_snapshot(width, height, pool, metadata_rows, pixels, height_offset=0, settings=None, fill=None, width_offset=0):
    """A RAW snapshot PNG: `pixels` (16-bit values) at the pool's offset in the buffer, metadata row last."""
    s = dict(temperature_correction=0.0, ambient=25.0, reflected=25.0, humidity=0.45, emissivity=0.95, distance=1)
    s.update(settings or {})
    buffer = bytearray(width * height * 3)
    start = (height_offset * width + width_offset) * 2
    for i, value in enumerate(pixels):
        struct.pack_into("<H", buffer, start + 2 * i, value)
    for index, value in (fill or {}).items():
        struct.pack_into("<H", buffer, start + 2 * index, value)
    row = raw.metadata_row_bytes(width, pool, metadata_rows, width_offset, height_offset, **s)
    buffer[(height - 1) * width * 3:] = row
    return raw.write_png_rgb(width, height, bytes(buffer))


class PngTests(unittest.TestCase):
    def test_round_trip(self):
        data = bytes(range(256)) * 3
        width, height, out = raw.read_png_rgb(raw.write_png_rgb(16, 16, data))
        self.assertEqual((width, height, out), (16, 16, data))

    def test_rejects_non_png(self):
        with self.assertRaises(raw.SnapshotError):
            raw.read_png_rgb(b"not a png")


class MetadataTests(unittest.TestCase):
    def test_round_trip(self):
        row = raw.metadata_row_bytes(256, 2, 192, 0, 192, 1.5, 22.0, 23.0, 0.5, 0.9, 3)
        meta = raw.read_metadata_row(256, 1, row)
        self.assertEqual(meta["id"], raw.ID_STRING)
        self.assertEqual((meta["pool"], meta["metadata_rows"], meta["height_offset"], meta["distance"]), (2, 192, 192, 3))
        self.assertAlmostEqual(meta["emissivity"], 0.9, places=6)
        self.assertEqual(raw.metadata_problems(meta, 256, 384), [])

    def test_pool_outside_range_is_refused(self):
        meta = raw.read_metadata_row(256, 1, raw.metadata_row_bytes(256, 7, 2, 0, 0, 0, 25, 25, 0.45, 0.95, 1))
        self.assertTrue(any("pool 7" in p for p in raw.metadata_problems(meta, 256, 194)))
        for pool in (5, 6):  # accepted since upstream PR #4 (D15)
            meta = raw.read_metadata_row(256, 1, raw.metadata_row_bytes(256, pool, 2, 0, 0, 0, 25, 25, 0.45, 0.95, 1))
            self.assertEqual(raw.metadata_problems(meta, 256, 194), [])

    def test_bang_byte_in_a_setting_truncates_like_the_program(self):
        # 0x21 inside the ambient float stops the C++ parse; every later field keeps its default of 0
        ambient = struct.unpack(">f", b"\x41\x21\x00\x00")[0]
        meta = raw.read_metadata_row(256, 1, raw.metadata_row_bytes(256, 2, 192, 0, 192, 0, ambient, 25, 0.45, 0.95, 1))
        self.assertEqual(meta["end_marker_at"], raw._IDX_AMBIENT + 1)
        self.assertEqual(meta["emissivity"], 0.0)
        self.assertTrue(raw.metadata_warnings(meta))


class Pool2Tests(unittest.TestCase):
    """Pool 2 (P2 Pro and friends): 256 x 384 frame, image in the first 192 rows after a 192-row offset."""

    def setUp(self):
        self.w, self.h, self.meta_rows, self.offset = 256, 384, 192, 192
        self.image = [int((30.0 + 273.15) / 0.015625)] * (self.w * self.meta_rows)

    def decode(self, **settings):
        png = build_snapshot(self.w, self.h, 2, self.meta_rows, self.image, self.offset, settings)
        return raw.decode_snapshot(png)

    def test_max_min_center_found(self):
        hot = 10 * self.w + 20
        cold = 100 * self.w + 200
        self.image[hot] = int((80.0 + 273.15) / 0.015625)
        self.image[cold] = int((5.0 + 273.15) / 0.015625)
        s = self.decode()
        self.assertEqual((s["maximum"]["x"], s["maximum"]["y"]), (20, 10))
        self.assertEqual((s["minimum"]["x"], s["minimum"]["y"]), (200, 100))
        self.assertEqual(s["center"]["raw"], self.image[96 * self.w + 128])

    def test_emissivity_one_short_distance_gives_raw_kelvin(self):
        # With emissivity 1 and tau ~1 the environment terms vanish apart from the shutter/core term, which is 0
        # because pool 2 reports shutter == core == 1
        s = self.decode(emissivity=1.0, distance=0, humidity=0.0)
        self.assertAlmostEqual(s["center"]["temperature"], self.image[0] * 0.015625 - 273.15, places=3)

    def test_summary_shape(self):
        s = self.decode()
        self.assertEqual(s["frame"]["image_height"], 192)
        self.assertEqual(len(s["grid"]), raw.GRID * raw.GRID)
        self.assertEqual(s["image_temperature"]["non_finite_pixels"], 0)


class Pool1Tests(unittest.TestCase):
    """Pool 1 (InfiRay T2/T3 family): calibration floats and sensor temperatures live in the metadata rows."""

    W, H = 256, 196          # 256 x 192 image + 4 metadata rows

    def build(self):
        w, h = self.W, self.H
        meta_rows = h - round(w / 1.33333333)
        self.assertEqual(meta_rows, 4)
        image = [7000] * (w * (h - meta_rows))
        meta1 = w * (h - meta_rows) - 1
        meta2 = meta1 + w
        fill = {meta1 + 2: 8617,                              # detector raw -> fpa = 20 degC
                meta2 + 2: int((30.0 + 273.15) * 10),         # shutter raw -> 30 degC
                meta2 + 3: int((35.0 + 273.15) * 10),         # core raw
                meta2 + 1: 7000}                              # CalValue0
        cal = [1.0e-3, 2.0, 0.0, 0.0, 1.0]
        for k, value in enumerate(cal, start=1):
            hi, lo = struct.unpack(">HH", struct.pack(">f", value))
            fill[meta2 + 1 + 2 * k + 2] = hi
            fill[meta2 + 2 + 2 * k + 2] = lo
        fill.update({meta1 + 3: 5, meta1 + 4: 6, meta1 + 5: 7100, meta1 + 6: 7, meta1 + 7: 8, meta1 + 8: 6900,
                     meta1 + 13: 7000})
        return build_snapshot(w, h, 1, meta_rows, image, fill=fill), cal

    def test_sensor_and_calibration_read(self):
        png, cal = self.build()
        s = raw.decode_snapshot(png)
        self.assertAlmostEqual(s["sensor"]["fpa"], 20.0, places=6)
        self.assertAlmostEqual(s["sensor"]["shutter"], 30.0, places=1)
        self.assertEqual(s["calibration"][0], 7000.0)
        for got, want in zip(s["calibration"][1:], cal):
            self.assertAlmostEqual(got, want, places=6)
        self.assertEqual((s["maximum"]["x"], s["maximum"]["y"], s["maximum"]["raw"]), (5, 6, 7100))

    def test_lut_is_monotonic_around_the_operating_point(self):
        png, _ = self.build()
        s = raw.decode_snapshot(png)
        self.assertLess(s["minimum"]["temperature"], s["center"]["temperature"])
        self.assertLess(s["center"]["temperature"], s["maximum"]["temperature"])
        self.assertTrue(all(math.isfinite(s[k]["temperature"]) for k in ("maximum", "minimum", "center")))

    def test_unknown_sensor_width_is_an_error_not_garbage(self):
        png = build_snapshot(200, 154, 1, 4, [7000] * (200 * 150))
        with self.assertRaises(raw.SnapshotError):
            raw.decode_snapshot(png)



def build_pool5_snapshot(pixels, width=256, image_height=192, settings=None):
    """A pool 5 (Thermal Master P3) RAW snapshot as the program saves it: 3 bytes per pixel, one metadata row."""
    s = dict(temperature_correction=0.0, ambient=25.0, reflected=25.0, humidity=0.45, emissivity=0.95, distance=1)
    s.update(settings or {})
    buffer = raw.pool5_snapshot_buffer(width, image_height, pixels)
    buffer[image_height * width * 3:] = raw.metadata_row_bytes(width, 5, 1, 0, 0, **s)
    return raw.write_png_rgb(width, image_height + 1, bytes(buffer))


def kelvin64(celsius):
    return int(round((celsius + 273.15) * 64))


class Pool5And6Tests(unittest.TestCase):
    def test_pool5_deinterleave_and_kelvin64(self):
        w, h = 16, 12
        pixels = [kelvin64(20.0 + i % 7) for i in range(w * h)]
        pixels[5 * w + 3] = kelvin64(60.0)
        s = raw.decode_snapshot(build_pool5_snapshot(pixels, w, h, {"emissivity": 1.0, "distance": 0}))
        self.assertEqual(s["pool"], 5)
        self.assertEqual(s["frame"]["image_height"], h)
        self.assertEqual((s["maximum"]["x"], s["maximum"]["y"], s["maximum"]["raw"]), (3, 5, kelvin64(60.0)))
        # Emissivity 1 at distance 0: no reflected/atmospheric part, so T = raw / 64 - 273.15
        self.assertAlmostEqual(s["maximum"]["temperature"], kelvin64(60.0) / 64 - 273.15, places=9)

    def test_pool5_deinterleave_matches_the_c_loop(self):
        buf = bytes(range(30))
        out = raw.deinterleave_pool5(2, 5, buf)  # 10 pixels: bytes 0..19 compacted, 20..29 keep their values
        self.assertEqual(out[:20], bytes(b for i in range(10) for b in (3 * i, 3 * i + 1)))
        self.assertEqual(out[20:], buf[20:])

    def test_pool6_deci_kelvin(self):
        # THOR001: 256 x 192, no metadata rows, raw data 5 pixels into the buffer, T = raw / 10 - 273.15
        w, h = 256, 192
        pixels = [2963 + (i % 50) for i in range(w * h)]
        png = build_snapshot(w, h, 6, 0, pixels, settings={"temperature_correction": 0.5}, width_offset=5)
        s = raw.decode_snapshot(png)
        self.assertEqual((s["pool"], s["frame"]["metadata_rows"], s["frame"]["width_offset"]), (6, 0, 5))
        self.assertEqual(s["calibration"], [0.0] * 6)
        self.assertEqual(s["maximum"]["raw"], 3012)
        self.assertAlmostEqual(s["maximum"]["temperature"], 301.2 - 273.15 + 0.5, places=9)
        self.assertAlmostEqual(s["minimum"]["temperature"], 296.3 - 273.15 + 0.5, places=9)


if __name__ == "__main__":
    unittest.main()

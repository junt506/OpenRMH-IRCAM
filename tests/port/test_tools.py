# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
"""ircam-doctor and ircam-capture end to end, without a camera (handover §13 Phase 2 "Verify").

The synthetic P2 stands in for the camera. The files ircam-capture writes are decoded by the C++ core (ircam-raw)
and by the Python reference decoder, which must agree; a RAW recording replayed through ircam-capture must give the
same snapshot as the live capture did.

    IRCAM_TOOL_DIR=build/linux-gcc-debug/tools python3 -m unittest -v tests/port/test_tools.py
"""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "tools"))
sys.path.insert(0, str(ROOT / "tests" / "port"))
import ircam_raw as raw  # noqa: E402
import test_core_vs_reference as cvr  # noqa: E402

TOOLS = Path(os.environ.get("IRCAM_TOOL_DIR", ROOT / "build" / "linux-gcc-debug" / "tools"))


def run(*args, check=True):
    out = subprocess.run([str(a) for a in args], capture_output=True, text=True, timeout=120)
    if check and out.returncode != 0:
        raise AssertionError(f"{args[0]} failed ({out.returncode}):\n{out.stdout}\n{out.stderr}")
    return out


class Tools(unittest.TestCase):
    assertSame = cvr.CrossCheck.assertSame

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        self.sys = self.dir / "sys"
        (self.sys / "class" / "video4linux").mkdir(parents=True)

    def tearDown(self):
        self.tmp.cleanup()

    def summary(self, png):
        return json.loads(run(TOOLS / "ircam-raw", "summary", png).stdout)

    @unittest.skipUnless(sys.platform.startswith("linux"), "camera enumeration is V4L2-only so far")
    def test_doctor_without_a_camera(self):
        out = run(TOOLS / "ircam-doctor", "--sys", self.sys, "--frames", "5")
        self.assertIn("no supported camera found", out.stdout)
        self.assertIn("No camera to grab from.", out.stdout)

    @unittest.skipUnless(sys.platform.startswith("linux"), "the kernel log check is Linux-only")
    def test_doctor_reports_failed_usb_connections_from_the_kernel_log(self):
        log = self.dir / "kernel.log"
        log.write_text("Dec 09 21:15:24 host kernel: usb 1-3: device not accepting address 77, error -71\n"
                       "Dec 09 21:15:55 host kernel: usb usb1-port3: unable to enumerate USB device\n")
        out = run(TOOLS / "ircam-doctor", "--sys", self.sys, "--no-grab", "--kernel-log", log)
        self.assertIn("Failed USB connections this boot (kernel log):", out.stdout)
        self.assertIn("port 1-3: 1 failed step, the kernel gave up, last at Dec 09 21:15:55", out.stdout)
        self.assertIn("never appears as a camera", out.stdout)
        log.write_text("")
        out = run(TOOLS / "ircam-doctor", "--sys", self.sys, "--no-grab", "--kernel-log", log)
        self.assertIn("Failed USB connections this boot (kernel log):\n  none", out.stdout)
        out = run(TOOLS / "ircam-doctor", "--sys", self.sys, "--no-grab", "--kernel-log", self.dir / "missing.log")
        self.assertIn("kernel log not readable", out.stdout)

    @unittest.skipUnless(sys.platform.startswith("linux"), "the kernel log check is Linux-only")
    def test_doctor_reports_a_camera_whose_video_could_not_start(self):
        # Seen on USB (lsusb lists it) but uvcvideo failed: no /dev/video, so no app can open it.
        log = self.dir / "kernel.log"
        log.write_text("Dec 11 13:36:16 host kernel: usb 5-1: New USB device found, idVendor=3474, idProduct=4281\n"
                       "Dec 11 13:36:16 host kernel: uvcvideo 5-1:1.0: probe with driver uvcvideo failed with error -71\n")
        cam = self.sys / "bus" / "usb" / "devices" / "5-1"
        for name, text in (("idVendor", "3474"), ("idProduct", "4281"), ("product", "Camera")):
            (cam / name).parent.mkdir(parents=True, exist_ok=True)
            (cam / name).write_text(text + "\n")
        (cam / "5-1:1.0").mkdir()
        (cam / "5-1:1.0" / "bInterfaceClass").write_text("0e\n")
        out = run(TOOLS / "ircam-doctor", "--sys", self.sys, "--no-grab", "--kernel-log", log)
        self.assertIn("port 5-1: found, but its video driver failed to start", out.stdout)
        self.assertIn("Cameras on USB whose video could not start:", out.stdout)
        self.assertIn("5-1  3474:4281  Camera", out.stdout)
        self.assertIn("cable", out.stdout)

    @unittest.skipUnless(sys.platform.startswith("linux"), "hot-plug watch is V4L2-only so far")
    def test_doctor_watch_ends_on_time(self):
        out = run(TOOLS / "ircam-doctor", "--sys", self.sys, "--no-grab", "--watch", "1")
        self.assertIn("Hot-plug events seen:", out.stdout)

    def test_doctor_grabs_from_the_synthetic_camera(self):
        out = run(TOOLS / "ircam-doctor", "--sys", self.sys, "--synthetic", "--frames", "10")
        self.assertIn("10 frames", out.stdout)
        self.assertIn("lost 0", out.stdout)
        self.assertIn("row 193 marker: found", out.stdout)
        self.assertIn("firmware temperature", out.stdout)

    def test_capture_writes_legacy_files_that_both_decoders_read(self):
        out = run(TOOLS / "ircam-capture", "--backend", "synthetic", "--frames", "5", "--raw-snapshot", "--raw-avi",
                  "--out", self.dir)
        self.assertIn("5 frames", out.stdout)
        self.assertIn("row 193 marker: found", out.stdout)
        snapshots = sorted(self.dir.glob("SnapShotRAW_*.png"))
        recordings = sorted(self.dir.glob("RAWRecording_*.avi"))
        self.assertEqual(len(snapshots), 1)
        self.assertEqual(len(recordings), 1)

        got = self.summary(snapshots[0])
        self.assertSame(raw.decode_snapshot(snapshots[0].read_bytes()), got)
        self.assertEqual(got["pool"], 4)
        # The synthetic scene is 20-36 degC (a made-up scene, not a measurement); the decoded raw range says so.
        self.assertTrue(20 <= got["maximum"]["raw"] / 64 - 273.15 <= 36.1, got["maximum"])

        replayed = self.dir / "replay"
        out = run(TOOLS / "ircam-capture", "--backend", "replay", "--device", recordings[0], "--frames", "5",
                  "--raw-snapshot", "--out", replayed)
        self.assertIn("5 frames", out.stdout)
        again = sorted(replayed.glob("SnapShotRAW_*.png"))
        self.assertEqual(len(again), 1)
        self.assertEqual(raw.read_png_rgb(again[0].read_bytes()), raw.read_png_rgb(snapshots[0].read_bytes()))

    def test_core_decodes_every_hardware_fixture_as_pinned(self):
        # Real camera data (tests/fixtures, docs/HARDWARE-VALIDATION.md): check_fixtures.py holds the Python
        # reference to expected.json; this holds the C++ core to the same file (ADR-008).
        pinned = sorted((ROOT / "tests" / "fixtures").glob("*/*/expected.json"))
        self.assertTrue(pinned, "no hardware fixtures found")
        for expected in pinned:
            with self.subTest(fixture=expected.parent.relative_to(ROOT).as_posix()):
                capture = json.loads((expected.parent / "capture.json").read_text())
                flag = "2" if capture["settings"]["temperature_range"] == "high" else "1"
                got = json.loads(run(TOOLS / "ircam-raw", "summary", expected.parent / "snapshot.png",
                                     "--range-flag", flag).stdout)
                self.assertSame(json.loads(expected.read_text()), got)

    def test_capture_without_a_camera_fails_cleanly(self):
        out = run(TOOLS / "ircam-capture", "--backend", "replay", "--device", self.dir / "missing.avi", check=False)
        self.assertEqual(out.returncode, 1)
        self.assertIn("No camera found", out.stdout)


if __name__ == "__main__":
    unittest.main()

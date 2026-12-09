# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
"""Cross-check the core RAW recording reader/writer against OpenCV's FFmpeg AVI back end (docs/DEFECTS.md D9).

  A  OpenCV writes a recording the way the legacy app does -> the core reader returns the right info and bytes.
  B  The core writer writes a recording -> OpenCV reads it the way the legacy app does (CAP_PROP_*, POS_FRAMES
     seek, read, BGR2RGB) and gets the same bytes.
  C  As B, with OpenDML RIFF extensions (small RIFF limit) and random-order seeks.
  D  (--big) OpenCV writes a recording past 1 GiB (FFmpeg switches to OpenDML) -> the core reader reads it all.

Frame buffers follow tests/tools/avi_pattern.h. The OpenCV side is either Python's cv2 (CI: opencv-python-headless
==4.9.0.80, the legacy app's version, and Fedora's python3-opencv) or, with --legacy-exe, legacy_opencv_avi.cpp
built against the very DLLs the Windows app ships (CI job legacy-opencv-avi).

usage: opencv_avi_crosscheck.py --tool build/.../ircam_avi_tool --workdir DIR [--legacy-exe EXE] [--big]
"""
import argparse
import pathlib
import random
import subprocess
import sys

# (frameWidth, frameHeight, fps, frames): P2, pool 6 size, 160x120 at an odd rate, odd height (D22), odd width.
CASES = [(256, 386, 25, 5), (256, 192, 25, 3), (160, 120, 9, 4), (8, 5, 1, 2), (257, 4, 3, 2)]


def stored(w, h):
    return w & ~1, (h + 1) & ~1


class Cv2Side:
    """The legacy calls, through Python's cv2."""

    def __init__(self):
        import cv2  # noqa: PLC0415 - only needed for this side
        import numpy as np  # noqa: PLC0415

        self.cv2, self.np = cv2, np
        self.name = f"OpenCV {cv2.__version__} (cv2)"

    def pattern_buffer(self, w, h, frame):
        k = self.np.arange(w * (h + 1) * 3, dtype=self.np.int64)
        return ((k * 7 + frame * 13 + k // 251) & 0xFF).astype(self.np.uint8).reshape(h + 1, w, 3)

    def write(self, path, w, h, fps, frames):
        """RMH_VideoFileRecording_SetupRecordingAnalysisModeVideoFile + _WriteDataToFile."""
        cv2 = self.cv2
        writer = cv2.VideoWriter()
        if not writer.open(str(path), cv2.VideoWriter_fourcc("R", "G", "B", "A"), float(fps), (w, h + 1)):
            raise RuntimeError("VideoWriter.open failed")
        for f in range(frames):
            writer.write(cv2.cvtColor(self.pattern_buffer(w, h, f), cv2.COLOR_BGR2RGB))
        writer.release()

    def check(self, path, w, h, fps, frames, order):
        """RMH_VideoFileReading_SetupRecordingAnalysisModeVideoFileReader + _ReadVideoFileFrame."""
        cv2, np = self.cv2, self.np
        sw, sh = stored(w, h)
        cap = cv2.VideoCapture(str(path))
        if not cap.isOpened():
            return [f"OpenCV cannot open {path}"]
        errors = []
        props = (cap.get(cv2.CAP_PROP_FRAME_WIDTH), cap.get(cv2.CAP_PROP_FRAME_HEIGHT), cap.get(cv2.CAP_PROP_FPS),
                 cap.get(cv2.CAP_PROP_FRAME_COUNT))
        if props != (sw, sh, float(fps), float(frames)):
            errors.append(f"properties {props} != {(sw, sh, float(fps), float(frames))}")
        for f in order:
            cap.set(cv2.CAP_PROP_POS_FRAMES, f)
            ok, frame = cap.read()
            if not ok:
                errors.append(f"frame {f}: read failed")
                continue
            got = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
            want = self.pattern_buffer(w, h, f)[:sh, :sw]
            if got.shape != want.shape or not np.array_equal(got, want):
                errors.append(f"frame {f}: bytes differ (shape {got.shape} vs {want.shape})")
        cap.release()
        return errors


class ExeSide:
    """The legacy calls, through legacy_opencv_avi.exe (the Windows app's OpenCV DLLs)."""

    def __init__(self, exe):
        self.exe = exe
        self.name = f"legacy OpenCV DLLs via {pathlib.Path(exe).name}"

    def write(self, path, w, h, fps, frames):
        rc, out = run_tool(self.exe, "write", path, w, h, fps, frames)
        if rc:
            raise RuntimeError(out)

    def check(self, path, w, h, fps, frames, order):
        rc, out = run_tool(self.exe, "verify", path, w, h, fps, frames, *order)
        return [out] if rc else []


def run_tool(tool, *args):
    r = subprocess.run([str(tool), *map(str, args)], capture_output=True, text=True)
    out = (r.stdout + r.stderr).strip()
    return r.returncode, out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tool", required=True)
    ap.add_argument("--workdir", required=True)
    ap.add_argument("--legacy-exe", help="use legacy_opencv_avi(.exe) instead of Python's cv2")
    ap.add_argument("--big", action="store_true", help="also check a >1 GiB OpenDML file written by OpenCV")
    a = ap.parse_args()
    work = pathlib.Path(a.workdir)
    work.mkdir(parents=True, exist_ok=True)
    side = ExeSide(a.legacy_exe) if a.legacy_exe else Cv2Side()
    print(f"OpenCV side: {side.name}")
    failures = []

    for w, h, fps, frames in CASES:
        name = f"{w}x{h}_{fps}fps"
        # A
        p = work / f"opencv_{name}.avi"
        side.write(p, w, h, fps, frames)
        rc, out = run_tool(a.tool, "verify", p, w, h, fps, frames)
        print(f"A {name}: {'ok' if rc == 0 else 'FAIL'}  {out.splitlines()[0] if out else ''}")
        if rc:
            failures.append(f"A {name}: {out}")
        # B
        p = work / f"core_{name}.avi"
        rc, out = run_tool(a.tool, "write", p, w, h, fps, frames)
        errs = [out] if rc else side.check(p, w, h, fps, frames, range(frames))
        print(f"B {name}: {'ok' if not errs else 'FAIL'}")
        failures += [f"B {name}: {e}" for e in errs]

    # C: OpenDML from the core writer (256x386 frames are 395 KiB; a 1 MB limit gives ~13 RIFFs).
    w, h, fps, frames = 256, 386, 25, 40
    p = work / "core_opendml.avi"
    rc, out = run_tool(a.tool, "write", p, w, h, fps, frames, 1_000_000)
    order = list(range(frames))
    random.Random(1).shuffle(order)
    errs = [out] if rc else side.check(p, w, h, fps, frames, order)
    print(f"C opendml: {'ok' if not errs else 'FAIL'}")
    failures += [f"C opendml: {e}" for e in errs]

    if a.big:
        # D: 2800 frames x 395,264 bytes = 1.1 GB, past FFmpeg's 1 GiB RIFF limit.
        w, h, fps, frames = 256, 386, 25, 2800
        p = work / "opencv_big.avi"
        side.write(p, w, h, fps, frames)
        with open(p, "rb") as fh:  # the second RIFF must be an OpenDML "AVIX" extension
            first_size = int.from_bytes(fh.read(8)[4:8], "little")
            fh.seek(8 + first_size + (first_size & 1))
            second = fh.read(12)
        rc, out = run_tool(a.tool, "verify", p, w, h, fps, frames)
        big_size = p.stat().st_size
        p.unlink()
        print(f"D big ({big_size} bytes, second RIFF {second[8:12]!r}): {'ok' if rc == 0 else 'FAIL'}  "
              f"{out.splitlines()[0] if out else ''}")
        if second[:4] != b"RIFF" or second[8:12] != b"AVIX":
            failures.append("D: OpenCV did not write an OpenDML file")
        if rc:
            failures.append(f"D big: {out}")

    if failures:
        print("\n".join(["", "FAILURES:"] + failures))
        return 1
    print("all cross-checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())

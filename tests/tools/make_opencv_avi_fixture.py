# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
"""Write tests/core/data/opencv490_raw_8x4.avi: a RAW recording made exactly as the legacy app makes one.

RMH_VideoFileRecording_SetupRecordingAnalysisModeVideoFile / _WriteDataToFile: cv::VideoWriter::open(file,
fourcc('R','G','B','A'), fps, Size(FrameWidth, FrameHeight + 1)); each frame is the camera buffer viewed as a
CV_8UC3 Mat of FrameHeight + 1 rows, converted BGR2RGB, then written. Camera frame 8 x 4, 3 frames, 25 fps;
the buffer bytes follow tests/tools/avi_pattern.h.

Needs the legacy app's OpenCV version: pip install opencv-python-headless==4.9.0.80 "numpy<2"
"""
import pathlib
import sys

import cv2
import numpy as np

W, H, FPS, FRAMES = 8, 4, 25.0, 3


def pattern_buffer(w, h, frame):
    k = np.arange(w * (h + 1) * 3, dtype=np.int64)
    return ((k * 7 + frame * 13 + k // 251) & 0xFF).astype(np.uint8).reshape(h + 1, w, 3)


def main():
    if cv2.__version__ != "4.9.0":
        sys.exit(f"needs OpenCV 4.9.0 (the legacy app's), found {cv2.__version__}")
    out = pathlib.Path(__file__).resolve().parents[1] / "core" / "data" / "opencv490_raw_8x4.avi"
    writer = cv2.VideoWriter()
    if not writer.open(str(out), cv2.VideoWriter_fourcc("R", "G", "B", "A"), FPS, (W, H + 1)):
        sys.exit("VideoWriter.open failed")
    for f in range(FRAMES):
        writer.write(cv2.cvtColor(pattern_buffer(W, H, f), cv2.COLOR_BGR2RGB))
    writer.release()
    print(f"wrote {out} ({out.stat().st_size} bytes) with OpenCV {cv2.__version__}")


if __name__ == "__main__":
    main()

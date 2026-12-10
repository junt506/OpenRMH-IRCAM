#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
"""Extract the images embedded in the legacy WinForms .resx files (the author's icons) as PNG files.

WinForms stores a Bitmap as a base64 BinaryFormatter blob; the image bytes inside start at the PNG signature. Non-PNG
blobs (icons, JPEG) are written with their own extension when recognised.

    python3 tools/port/resx_images.py src/MainGUI.resx app/resources/maingui
"""
import base64
import re
import sys
from pathlib import Path

SIGNATURES = [(b"\x89PNG\r\n\x1a\n", ".png", b"IEND\xaeB`\x82"), (b"\xff\xd8\xff", ".jpg", b"\xff\xd9")]


def extract(resx: Path, out: Path) -> list:
    text = resx.read_text(encoding="utf-8", errors="replace")
    out.mkdir(parents=True, exist_ok=True)
    written = []
    for m in re.finditer(r'<data name="([^"]+)"[^>]*mimetype="application/x-microsoft\.net\.object\.bytearray\.base64"[^>]*>\s*<value>(.*?)</value>', text, re.S):
        name, blob = m.group(1), base64.b64decode(re.sub(r"\s+", "", m.group(2)))
        for sig, ext, end in SIGNATURES:
            start = blob.find(sig)
            if start < 0:
                continue
            stop = blob.find(end, start)
            data = blob[start:stop + len(end)] if stop >= 0 else blob[start:]
            path = out / (re.sub(r"[^A-Za-z0-9_.-]", "_", name) + ext)
            path.write_bytes(data)
            written.append(path)
            break
    return written


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    for p in extract(Path(sys.argv[1]), Path(sys.argv[2])):
        print(p)

# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
# Reproducible extraction of the author's routines into core/legacy (ADR-007). Run from the repo root;
# the output must equal the committed file (git diff --exit-code core/legacy).
"""One-shot: build core/legacy/RMH_ImageProcessing_Core.{h,cpp} from the author's source. Run from repo root."""
import re
from pathlib import Path

def read(p): return Path(p).read_text(encoding="utf-8-sig").replace("\r\n", "\n").split("\n")
cpp = read("src/RMH_ImageProcessing_Library.cpp")
hdr = read("src/RMH_ImageProcessing_Library.h")

def find(lines, needle, start=0):
    for i in range(start, len(lines)):
        if needle in lines[i]: return i
    raise SystemExit("not found: " + needle)

# ---- .cpp: everything from the first routine to the end, minus the WinForms PictureBox routine ----
first = find(cpp, "// ------------------------------ Image Calculation Routines")
pb = find(cpp, "void RMH_ImageProcessing_DisplayColorPaletteInPictureBox(")
nxt = find(cpp, "void RMH_ImageProcessing_FormatColorPaletteRangeInsideBackgroundPalette(")
# keep any comment/blank lines that sit between the end of the PictureBox body and the next routine
end_pb = pb
depth = 0; started = False
for i in range(pb, nxt):
    depth += cpp[i].count("{") - cpp[i].count("}")
    if "{" in cpp[i]: started = True
    if started and depth == 0: end_pb = i; break
body_lines = cpp[first:pb] + [
    f"// [port] RMH_ImageProcessing_DisplayColorPaletteInPictureBox (src lines {pb+1}-{end_pb+1}) draws into a WinForms",
    "// PictureBox; it is UI code and lives in the app layer (Phase 4).",
] + cpp[end_pb + 1:]
body = "\n".join(body_lines)
nreg = len(re.findall(r"\bregister\s+", body)); body = re.sub(r"\bregister\s+", "", body)
for bad in ("System::", "GlobalVariables", "gcnew", "^ "):
    assert bad not in body, bad
old = "for (unsigned int j = 0; j < MedianMaskSize - i; j++) {"
assert body.count(old) == 1
body = body.replace(old, "for (unsigned int j = 0; j < MedianMaskSize - i - 1; j++) {  // [port] D16: was 'j < MedianMaskSize - i', read/wrote MedianKernelArray[9]")

cpp_head = f'''/*
 *  RMH_ImageProcessing_Core.cpp
 *
 *  Author: Rune Mark Hansen
 *  Date: November 2022
 *
 */

// SPDX-License-Identifier: MIT
// Port to portable C++20 (no /clr, no WinForms): Copyright (c) 2026 qewave and contributors.
//
// The author's routines from src/RMH_ImageProcessing_Library.cpp at upstream commit 1557ef9, lines {first+1}-{len(cpp)},
// copied verbatim except for these mechanical edits:
//   1. 'register' removed ({nreg} places) - removed from C++17, never changed behaviour.
//   2. RMH_ImageProcessing_DisplayColorPaletteInPictureBox (WinForms drawing) left out; see the marker below.
//   3. Includes: the WinForms/global headers are replaced by the portable core headers.
//   4. RMH_ImageProcessing_ImageMedianFiltering: the bubble sort's first pass ran one element past the 9-entry
//      stack array (read and swap with MedianKernelArray[9], undefined behaviour, defect D16). The bound is one
//      less. The result is now the true 3x3 median; the legacy result equals it whenever the stray stack byte was
//      not above the median (see docs/DEFECTS.md D16).
// Behaviour is pinned by tests/core/test_image_processing.cpp.

#include "RMH_ImageProcessing_Core.h"

#include <math.h>

#include "RMH_MathConversions_Core.h"

using namespace std;

'''
Path("core/legacy/RMH_ImageProcessing_Core.cpp").write_text(cpp_head + body.rstrip("\n") + "\n", encoding="utf-8")

# ---- .h: macros, kernel tables and declarations, minus the PictureBox declaration ----
start = find(hdr, "// ----------------------- Image Resolution Format Reference Matrices")
endif = find(hdr, "#endif /* RMH_ImageProcessing_Library_H */")
h = hdr[start:endif]
h = [l for l in h if "RMH_ImageProcessing_DisplayColorPaletteInPictureBox" not in l]
k = next(i for i, l in enumerate(h) if "// ------------------------------ Image Calculation Routines" in l)
h = (["// [port] The kernel tables below are 'static' in a header, as in the original; units that include it without",
      "// using every table would warn, so the warning is silenced for this block only.",
      "#if defined(__GNUC__)", "#pragma GCC diagnostic push", '#pragma GCC diagnostic ignored "-Wunused-variable"', "#endif", ""]
     + h[:k] + ["#if defined(__GNUC__)", "#pragma GCC diagnostic pop", "#endif", ""] + h[k:])
h_head = f'''/*
 *  RMH_ImageProcessing_Core.h
 *
 *  Author: Rune Mark Hansen
 *  Date: November 2022
 *
 */

// SPDX-License-Identifier: MIT
// Port to portable C++20: Copyright (c) 2026 qewave and contributors.
// src/RMH_ImageProcessing_Library.h (upstream 1557ef9) lines {start+1}-{endif}, verbatim except: the WinForms
// PictureBox declaration is left out, and the include of the Windows camera library is not needed.

#pragma once

#ifndef RMH_ImageProcessing_Core_H
#define RMH_ImageProcessing_Core_H

'''
Path("core/legacy/RMH_ImageProcessing_Core.h").write_text(h_head + "\n".join(h).rstrip("\n") + "\n\n#endif /* RMH_ImageProcessing_Core_H */\n", encoding="utf-8")
print("ok register=", nreg, "picturebox lines", pb+1, end_pb+1)

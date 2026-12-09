# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
# Reproducible extraction of the author's routines into core/legacy (ADR-007). Run from the repo root;
# the output must equal the committed file (git diff --exit-code core/legacy).
"""One-shot: build core/legacy/RMH_ThermalCameraSupport_Core.cpp from the author's source, verbatim apart from
the listed mechanical edits. Run from the repo root."""
import re, sys
from pathlib import Path

src = Path("src/RMH_ThermalCameraSupport_Library.cpp").read_text(encoding="utf-8-sig").split("\n")

def lines(a, b):  # 1-based inclusive
    return "\n".join(src[a - 1:b])

RANGES = [
    (440, 616, "InitIRCameraConstants"),
    (892, 1108, "ConvertYUY2To14BitThermalDataArray"),
    (1110, 1130, "Convert14BitThermalDataArrayToYUY2"),
    (1134, 1235, "LinearAutomaticGainControlTemp"),
    (1239, 1354, "ReadROIAreaPixelInfoInsideFrameArea"),
    (1371, 1492, "ReadCalFrameMetaData"),
    (1494, 1559, "ReadCalibrationParameters"),
    (1563, 1644, "ReadCameraConfigParameters"),
    (1750, 1797, "CalAtmosphericWaterVapor*"),
    (1801, 1931, "GenerateThermoGrapicLookUpTable"),
    (1933, 2051, "ReadPixelTemperature / ReadFramePixelTemperature"),
]

out = []
edits = {"register": 0, "agc_global": 0, "nuc": 0, "status": 0}
for a, b, name in RANGES:
    text = lines(a, b)
    # Edit 1: 'register' was removed from C++17; it never changed behaviour.
    n = len(re.findall(r"\bregister\s+", text)); text = re.sub(r"\bregister\s+", "", text); edits["register"] += n
    if name == "LinearAutomaticGainControlTemp":
        # Edit 2: the global IRCamera becomes an explicit first parameter.
        text = text.replace("void RMH_IRThermalCamera_LinearAutomaticGainControlTemp(unsigned short* ThermalData",
                            "void RMH_IRThermalCamera_LinearAutomaticGainControlTemp(const ThermalCameraDevice::IRCameraDeviceFormat* IRCamera, unsigned short* ThermalData", 1)
        edits["agc_global"] += text.count("IRCamera.")
        text = text.replace("IRCamera.", "IRCamera->")
    if name == "ConvertYUY2To14BitThermalDataArray":
        # Edit 3: the global NUC map becomes a parameter (nullptr = all zeros, its state before any calibration).
        text = text.replace("unsigned short* ThermalDataRaw) {",
                            "unsigned short* ThermalDataRaw, const double* ImageCMOSNonUniformityMapData) {", 1)
        for k in range(4):
            old = f"ImageCMOSNonUniformityMapData[i + {k}]"
            new = f"(ImageCMOSNonUniformityMapData != nullptr ? ImageCMOSNonUniformityMapData[i + {k}] : 0.0)"
            assert text.count(old) == 1, old
            text = text.replace(old, new); edits["nuc"] += 1
    if name == "GenerateThermoGrapicLookUpTable":
        # Edit 4: the WinForms status message moves to the caller (core has no UI).
        old = '\t\t\tRMH_Winforms_RichTextBox_WriteLine(GlobalVariables::GlobalGUIInfoTextArea, "New Temperature Look-Up Tabel Has Been Generated.", _StatusMessageType_Normal);'
        assert text.count(old) == 1
        text = text.replace(old, '\t\t\t// [port] Status message "New Temperature Look-Up Tabel Has Been Generated." is written by the caller.')
        edits["status"] += 1
    out.append(f"// ---- src/RMH_ThermalCameraSupport_Library.cpp lines {a}-{b}: {name} ----\n\n{text}\n")

assert all(v > 0 for v in edits.values()), edits
body = "\n".join(out)
for bad in ("System::", "GlobalVariables", "IRThermalCamera.", "P3Camera", "gcnew", "^ "):
    if bad in body:
        print("WARNING still contains", bad, file=sys.stderr)

header = f'''
/*
 *  RMH_ThermalCameraSupport_Core.cpp
 *
 *  Author: Rune Mark Hansen
 *  Date: april 2023
 *
 */

// SPDX-License-Identifier: MIT
// Port to portable C++20 (no /clr, no WinForms): Copyright (c) 2026 qewave and contributors.
//
// The routines below are the author's code from src/RMH_ThermalCameraSupport_Library.cpp at upstream commit
// 1557ef9, copied verbatim (line ranges in the section markers) except for these mechanical edits:
//   1. 'register' removed ({edits["register"]} places) - removed from C++17, never changed behaviour.
//   2. RMH_IRThermalCamera_LinearAutomaticGainControlTemp: the global IRCamera is an explicit first parameter
//      ({edits["agc_global"]} uses of 'IRCamera.' became 'IRCamera->').
//   3. RMH_IRThermalCamera_ConvertYUY2To14BitThermalDataArray: the global pool 3 NUC map is a parameter;
//      nullptr reads as all zeros, which is the global's state before any calibration.
//   4. RMH_IRThermalCamera_GenerateThermoGrapicLookUpTable: the WinForms status message is left to the caller.
// Behaviour must not change: tests/core/test_camera_core.cpp and the cross-check against tests/tools/ircam_raw.py
// pin it. Physics fixes (docs/DEFECTS.md D1, D2, D10) belong in core/src/radiometry.*, not here.

#include "RMH_ThermalCameraSupport_Core.h"

#include <math.h>

#include <RMH_FrameBufferLimits.h>
#include <RMH_SupportedIRCameras_Resources.h>

#include "RMH_MathConversions_Core.h"

using namespace ThermalCameraDevice;

'''
Path("core/legacy/RMH_ThermalCameraSupport_Core.cpp").write_text(header.lstrip("\n") + body, encoding="utf-8")
print("ok", edits)

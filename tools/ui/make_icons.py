#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
"""Write the viewfinder's line icons (app/resources/icons/*.svg): one per LiveViewTools function, named after the
legacy control, and one per screen. Drawn for this app on a 24 x 24 grid, lime 1.5 px strokes, no fills except dots.

    python3 tools/ui/make_icons.py
"""
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / "app" / "resources" / "icons"
LIME = "#d4ff3a"

THERMO = '<path d="M10 4a2 2 0 0 1 4 0v9.5a4 4 0 1 1-4 0z"/><circle cx="12" cy="17" r="1.6" fill="{c}" stroke="none"/>'

ICONS = {
    # LiveViewTools (legacy control names)
    "LiveViewRunStopButton": '<path d="M5 5l8 7-8 7z"/><path d="M16 5v14M20 5v14"/>',
    "CalibrateCameraButton": '<circle cx="12" cy="12" r="8"/><path d="M12 4l3 8M20 12l-8 3M12 20l-3-8M4 12l8-3"/>',
    "TempRangeButton": '<path d="M6 4v16M3 7l3-3 3 3M3 17l3 3 3-3"/>' + THERMO.replace("M10", "M14").replace("a2 2 0 0 1 4 0", "a2 2 0 0 1 4 0").replace('cx="12"', 'cx="16"'),
    "MaxTempTrackButton": THERMO + '<path d="M18 9V3M15.5 5.5L18 3l2.5 2.5"/>',
    "MinTempTrackButton": THERMO + '<path d="M18 3v6M15.5 6.5L18 9l2.5-2.5"/>',
    "CenterTempTrackButton": '<circle cx="12" cy="12" r="6"/><path d="M12 2v5M12 17v5M2 12h5M17 12h5"/><circle cx="12" cy="12" r="1.2" fill="{c}" stroke="none"/>',
    "AddTempMeasButton": '<path d="M9 2v6M9 10v6M2 9h6M10 9h6"/><path d="M18 14v8M14 18h8"/>',
    "AddTempSpecLineButton": '<path d="M5 19L19 5"/><circle cx="5" cy="19" r="2"/><circle cx="19" cy="5" r="2"/>',
    "ShowLineHistButton": '<path d="M3 21h18M5 21v-6M9 21V9M13 21v-9M17 21V5M21 21v-4"/>',
    "AddROIMeasButton": '<rect x="4" y="5" width="16" height="14" stroke-dasharray="3 2"/><path d="M12 9v6M9 12h6"/>',
    "CursorTempTrackButton": '<path d="M5 3l12 7-5 1.5L9.5 17z"/><path d="M12 11.5l5 6"/>',
    "DualColorPaletteButton": '<rect x="3" y="3" width="12" height="12"/><rect x="9" y="9" width="12" height="12"/>',
    "UltraResolutionButton": '<rect x="3" y="3" width="18" height="18"/><path d="M3 9h18M3 15h18M9 3v18M15 3v18"/>',
    "ImageSharpButton": '<path d="M12 3l8 9-8 9-8-9z"/><path d="M12 7v10"/>',
    "EnhancedResButton": '<rect x="3" y="3" width="18" height="18" rx="3"/><path d="M3 12h18M12 3v18"/>',
    "FixedAspectRatioButton": '<rect x="5" y="7" width="14" height="10"/><path d="M2 5V2h3M22 5V2h-3M2 19v3h3M22 19v3h-3"/>',
    "SnapshotButton": '<path d="M3 8h4l2-3h6l2 3h4v11H3z"/><circle cx="12" cy="13" r="3.5"/>',
    "RecordButton": '<rect x="3" y="4" width="18" height="13"/><path d="M8 21h8M12 17v4"/><circle cx="12" cy="10.5" r="2.5" fill="{c}" stroke="none"/>',
    "RecordingButton": '<circle cx="12" cy="12" r="8"/><circle cx="12" cy="12" r="4" fill="{c}" stroke="none"/>',
    "TempUnitCButton": '<circle cx="6" cy="6" r="2"/><path d="M19 8a6 6 0 1 0 0 8"/>',
    "PeriodicTimerTriggerButton": '<circle cx="12" cy="13" r="8"/><path d="M12 9v4l3 2M9 2h6"/>',
    "TempUnitKButton": '<path d="M8 4v16M18 4l-10 9M11 10.5L18 20"/>',
    "SaveTempFrameDataButton": '<path d="M5 2h10l4 4v16H5z"/><path d="M8 11h8M8 15h8M8 19h8M12 11v8"/>',
    "TempUnitFButton": '<circle cx="5" cy="6" r="2"/><path d="M11 20V4h8M11 12h6"/>',
    "ShowLiveViewStatisticsButton": '<path d="M3 21h18"/><path d="M4 17l5-6 4 3 7-9"/><circle cx="20" cy="5" r="1.2" fill="{c}" stroke="none"/>',
    # Screens
    "screen-live": '<path d="M3 7V3h4M21 7V3h-4M3 17v4h4M21 17v4h-4"/><circle cx="12" cy="12" r="3"/>',
    "screen-3d": '<path d="M12 2l9 5v10l-9 5-9-5V7z"/><path d="M3 7l9 5 9-5M12 12v10"/>',
    "screen-plots": '<path d="M3 3v18h18"/><path d="M6 15l4-5 4 3 6-8"/>',
    "screen-captures": '<rect x="3" y="5" width="18" height="14"/><path d="M3 9h18M7 5v4M11 5v4M15 5v4"/><path d="M10 12l5 2.5-5 2.5z"/>',
    "screen-emissivity": '<path d="M17 6a6 6 0 1 0 0 12"/><path d="M6 12h9"/>',
    "screen-settings": '<circle cx="12" cy="12" r="3"/><path d="M12 2v3M12 19v3M2 12h3M19 12h3M4.9 4.9l2.1 2.1M17 17l2.1 2.1M4.9 19.1L7 17M17 7l2.1-2.1"/>',
    "screen-about": '<circle cx="12" cy="12" r="9"/><path d="M12 11v6"/><path d="M12 7.5v.01"/>',
}

def svg(body: str) -> str:
    return ('<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none" '
            f'stroke="{LIME}" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round">'
            + body.replace("{c}", LIME) + "</svg>\n")

def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    for name, body in ICONS.items():
        (OUT / f"{name}.svg").write_text(svg(body), encoding="utf-8")
    print(f"{len(ICONS)} icons in {OUT}")

if __name__ == "__main__":
    main()

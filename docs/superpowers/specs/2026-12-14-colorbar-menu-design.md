<!-- SPDX-License-Identifier: MIT -->
# Colour bar menu, sharpening options and the tools panel — design

Date: 2026-12-14. Part of step 2 of the viewfinder design (every original control keeps working; the live menu's
header notes "the tools-panel, colour-bar and sharpening entries come with their own plans"). The owner asked for
development to continue.

## What the original does (facts from `src/LiveViewStream.h`, `RMH_Application_ColorBarAndPalette.cpp`)

### The colour bar's right-click menu (ColorBarContextStrip, header "Live View ColorBar:")

- **ColorBar Range Mode:** Auto / Manual / Manual High Range / Manual Low Range. Auto clears the flags, disables
  "Set ColorBar Temp Range" and turns the tick lines white. Each manual mode sets its flag, enables "Set ColorBar Temp
  Range", resets the wheel offsets and starts the manual range from the frame's current max / min.
- **Full Palette Range Adjustment:** Enable / Disable (AdaptFullColorBarPaletteRangeFlag, default on).
- **ColorBar Temperature Ticks:** 5 / 10 / 15 / 20 Ticks (NmbOfColorBarTempTicks, default 15).
- **Set ColorBar Temp Range** (manual modes only): the dialog "Set ColorBar Temperature Ranges:" — "Set The Desired
  Maximum And Minimum\nTemperature Ranges For The ColorBar", "ColorBar Max / Min Temperature Range:" (−1000..1000, 2
  decimals, the unit shown), Apply (keeps it open) and OK; both reset the offsets and set the manual range. Opening it
  twice: "Colorbar Range Dialog Is Already Open!". Values out of the boxes' range: "Values Entered Were to Large Or To
  Low!" and 50 / 20.
- **Mouse Wheel Temp Step Size:** Step Size: 10 / 5 / 1 / 0.5 / 0.2 / 0.1 (default 1).
- **Track Center Temperature:** Enable / Disable (the centre arrow, default off).
- **Adjust Live Palette Range:** Enable (Default) / Disable. **Adjust Dual Palette Range:** Enable / Disable (Default).

### The live view menu (LiveViewContextStrip)

- **Undock Tools Panel**, **Toggle Tools Panel Visibility**, **Toggle ColorBar Visibility**.
- **Set Sharpening Standard Deviation** and **Set Image Sharpening Strength**: the dialog "Please Enter A Value" with
  "Set UnSharp Standart Deviation" / "Value Range: 0.2 To 2" (default 2) and "Set Sharpening Strength" / "Value Range:
  0 To 10" (default 1.5); Apply and OK. A new deviation regenerates the unsharp kernel.
- **Edge Focus Assist Mode:** Enable / Disable (ShowUnsharpenMaskImageFlag: the unsharp mask shown).

## Decided

- **`ViewOptions` (app, UI-neutral):** the range mode (0 auto .. 3 low) with the original's side effects; the manual
  range (the dialog); ticks; wheel step (applied to each new camera's colour bar); centre track; full-palette
  adjustment; live / dual palette range scaling; sharpening strength and deviation; edge focus assist; colour bar and
  tools panel visibility, tools panel undocked. In memory, with the original's defaults (its session presets are not
  ported yet).
- **QML:** `ColorBarMenu.qml` on the tape's right click; the live menu gains its entries; `ValueDialog.qml` and
  `ColorBarRangeDialog.qml`; the rail's tools grid hides, or moves into its own window ("Live View Tools").
- The manual modes' white / coloured tick lines are drawn by the tape already per mode.

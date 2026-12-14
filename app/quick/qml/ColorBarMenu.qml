// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The colour bar's right-click menu (LiveViewStream.h ColorBarContextStrip, "Live View ColorBar:"), colorbar-menu
// design 2026-12-14, with the original's captions and order; the current choice in bold. Each entry's objectName is
// "colorBarMenu.<the original's item name>" for the parity map.
import QtQuick
import QtQuick.Controls
import IrcamUi

Menu {
    id: barMenu
    objectName: "colorBarMenu"
    property ViewOptions options
    signal rangeDialogRequested()
    readonly property int mode: options ? options.rangeMode : 0

    MenuItem { text: "Live View ColorBar:"; enabled: false }
    MenuSeparator {}
    Menu {
        title: "ColorBar Range Mode"
        MenuItem { objectName: "colorBarMenu.autoToolStripMenuItem"; text: "Auto"; font.bold: barMenu.mode === 0; onTriggered: barMenu.options.rangeMode = 0 }
        MenuItem { objectName: "colorBarMenu.manualToolStripMenuItem"; text: "Manual"; font.bold: barMenu.mode === 1; onTriggered: barMenu.options.rangeMode = 1 }
        MenuItem { objectName: "colorBarMenu.manualHighRangeToolStripMenuItem"; text: "Manual High Range"; font.bold: barMenu.mode === 2; onTriggered: barMenu.options.rangeMode = 2 }
        MenuItem { objectName: "colorBarMenu.manualLowRangeToolStripMenuItem"; text: "Manual Low Range"; font.bold: barMenu.mode === 3; onTriggered: barMenu.options.rangeMode = 3 }
    }
    Menu {
        title: "Full Palette Range Adjustment"
        MenuItem { objectName: "colorBarMenu.enableToolStripMenuItem1"; text: "Enable"; font.bold: barMenu.options && barMenu.options.fullPaletteAdjust; onTriggered: barMenu.options.fullPaletteAdjust = true }
        MenuItem { objectName: "colorBarMenu.disableToolStripMenuItem1"; text: "Disable"; font.bold: barMenu.options && !barMenu.options.fullPaletteAdjust; onTriggered: barMenu.options.fullPaletteAdjust = false }
    }
    MenuSeparator {}
    Menu {
        title: "ColorBar Temperature Ticks"
        MenuItem { objectName: "colorBarMenu.ticksToolStripMenuItem"; text: "5 Ticks"; font.bold: barMenu.options && barMenu.options.colorBarTicks === 5; onTriggered: barMenu.options.colorBarTicks = 5 }
        MenuItem { objectName: "colorBarMenu.ticksToolStripMenuItem1"; text: "10 Ticks"; font.bold: barMenu.options && barMenu.options.colorBarTicks === 10; onTriggered: barMenu.options.colorBarTicks = 10 }
        MenuItem { objectName: "colorBarMenu.ticksToolStripMenuItem2"; text: "15 Ticks"; font.bold: barMenu.options && barMenu.options.colorBarTicks === 15; onTriggered: barMenu.options.colorBarTicks = 15 }
        MenuItem { objectName: "colorBarMenu.ticksToolStripMenuItem3"; text: "20 Ticks"; font.bold: barMenu.options && barMenu.options.colorBarTicks === 20; onTriggered: barMenu.options.colorBarTicks = 20 }
    }
    MenuSeparator {}
    MenuItem {
        objectName: "colorBarMenu.setColorBarRangesToolStripMenuItem"
        text: "Set ColorBar Temp Range"
        enabled: barMenu.mode !== 0  // the manual modes only
        onTriggered: barMenu.rangeDialogRequested()
    }
    Menu {
        title: "Mouse Wheel Temp Step Size"
        MenuItem { objectName: "colorBarMenu.stepSize1ToolStripMenuItem"; text: "Step Size: 10"; font.bold: barMenu.options && barMenu.options.wheelStep === 10; onTriggered: barMenu.options.wheelStep = 10 }
        MenuItem { objectName: "colorBarMenu.stepSize01ToolStripMenuItem"; text: "Step Size: 5"; font.bold: barMenu.options && barMenu.options.wheelStep === 5; onTriggered: barMenu.options.wheelStep = 5 }
        MenuItem { objectName: "colorBarMenu.stepSizeToolStripMenuItem"; text: "Step Size: 1"; font.bold: barMenu.options && barMenu.options.wheelStep === 1; onTriggered: barMenu.options.wheelStep = 1 }
        MenuItem { objectName: "colorBarMenu.stepSize05ToolStripMenuItem"; text: "Step Size: 0.5"; font.bold: barMenu.options && barMenu.options.wheelStep === 0.5; onTriggered: barMenu.options.wheelStep = 0.5 }
        MenuItem { objectName: "colorBarMenu.stepSize02ToolStripMenuItem"; text: "Step Size: 0.2"; font.bold: barMenu.options && barMenu.options.wheelStep === 0.2; onTriggered: barMenu.options.wheelStep = 0.2 }
        MenuItem { objectName: "colorBarMenu.stepSize01ToolStripMenuItem1"; text: "Step Size: 0.1"; font.bold: barMenu.options && barMenu.options.wheelStep === 0.1; onTriggered: barMenu.options.wheelStep = 0.1 }
    }
    MenuSeparator {}
    Menu {
        title: "Track Center Temperature"
        MenuItem { objectName: "colorBarMenu.enableToolStripMenuItem"; text: "Enable"; font.bold: barMenu.options && barMenu.options.centreTrack; onTriggered: barMenu.options.centreTrack = true }
        MenuItem { objectName: "colorBarMenu.disableToolStripMenuItem"; text: "Disable"; font.bold: barMenu.options && !barMenu.options.centreTrack; onTriggered: barMenu.options.centreTrack = false }
    }
    Menu {
        title: "Adjust Live Palette Range"
        MenuItem { objectName: "colorBarMenu.enableDefaultToolStripMenuItem"; text: "Enable (Default)"; font.bold: barMenu.options && barMenu.options.livePaletteRange; onTriggered: barMenu.options.livePaletteRange = true }
        MenuItem { objectName: "colorBarMenu.disableToolStripMenuItem2"; text: "Disable"; font.bold: barMenu.options && !barMenu.options.livePaletteRange; onTriggered: barMenu.options.livePaletteRange = false }
    }
    Menu {
        title: "Adjust Dual Palette Range"
        MenuItem { objectName: "colorBarMenu.enableToolStripMenuItem2"; text: "Enable"; font.bold: barMenu.options && barMenu.options.dualPaletteRange; onTriggered: barMenu.options.dualPaletteRange = true }
        MenuItem { objectName: "colorBarMenu.disableDefaultToolStripMenuItem"; text: "Disable (Default)"; font.bold: barMenu.options && !barMenu.options.dualPaletteRange; onTriggered: barMenu.options.dualPaletteRange = false }
    }
}

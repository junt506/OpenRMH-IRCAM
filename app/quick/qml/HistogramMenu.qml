// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The histogram panel's right-click menu (LiveViewStream.h HistPanelContextStrip, "Live View Histogram:"), histogram
// design 2026-12-14, with the original's captions and order; the current choice in bold. objectName:
// "histogramMenu.<the original's item name>" for the parity map.
import QtQuick
import QtQuick.Controls
import IrcamUi

Menu {
    id: histMenu
    objectName: "histogramMenu"
    property HistogramModel model

    MenuItem { text: "Live View Histogram:"; enabled: false }
    MenuSeparator {}
    Menu {
        title: "Histogram Source"
        MenuItem { objectName: "histogramMenu.line1SpectrumToolStripMenuItem"; text: "Line 1 Spectrum"; font.bold: histMenu.model && histMenu.model.source === 0; onTriggered: histMenu.model.source = 0 }
        MenuItem { objectName: "histogramMenu.line2SpectrumToolStripMenuItem"; text: "Line 2 Spectrum"; font.bold: histMenu.model && histMenu.model.source === 1; onTriggered: histMenu.model.source = 1 }
        MenuItem { objectName: "histogramMenu.line3SpectrumToolStripMenuItem"; text: "Line 3 Spectrum"; font.bold: histMenu.model && histMenu.model.source === 2; onTriggered: histMenu.model.source = 2 }
        MenuItem { objectName: "histogramMenu.line4SpectrumToolStripMenuItem"; text: "Line 4 Spectrum"; font.bold: histMenu.model && histMenu.model.source === 3; onTriggered: histMenu.model.source = 3 }
        MenuItem { objectName: "histogramMenu.line5SpectrumToolStripMenuItem"; text: "Line 5 Spectrum"; font.bold: histMenu.model && histMenu.model.source === 4; onTriggered: histMenu.model.source = 4 }
        MenuItem { objectName: "histogramMenu.rOI1AreaToolStripMenuItem"; text: "ROI 1 Area"; font.bold: histMenu.model && histMenu.model.source === 10; onTriggered: histMenu.model.source = 10 }
        MenuItem { objectName: "histogramMenu.rOI2AreaToolStripMenuItem"; text: "ROI 2 Area"; font.bold: histMenu.model && histMenu.model.source === 11; onTriggered: histMenu.model.source = 11 }
        MenuItem { objectName: "histogramMenu.rOI3AreaToolStripMenuItem"; text: "ROI 3 Area"; font.bold: histMenu.model && histMenu.model.source === 12; onTriggered: histMenu.model.source = 12 }
        MenuItem { objectName: "histogramMenu.rOI4AreaToolStripMenuItem"; text: "ROI 4 Area"; font.bold: histMenu.model && histMenu.model.source === 13; onTriggered: histMenu.model.source = 13 }
        MenuItem { objectName: "histogramMenu.rOI5AreaToolStripMenuItem"; text: "ROI 5 Area"; font.bold: histMenu.model && histMenu.model.source === 14; onTriggered: histMenu.model.source = 14 }
        MenuItem { objectName: "histogramMenu.rOI6AreaToolStripMenuItem"; text: "ROI 6 Area"; font.bold: histMenu.model && histMenu.model.source === 15; onTriggered: histMenu.model.source = 15 }
        MenuItem { objectName: "histogramMenu.rOI7AreaToolStripMenuItem"; text: "ROI 7 Area"; font.bold: histMenu.model && histMenu.model.source === 16; onTriggered: histMenu.model.source = 16 }
        MenuItem { objectName: "histogramMenu.rOI8AreaToolStripMenuItem"; text: "ROI 8 Area"; font.bold: histMenu.model && histMenu.model.source === 17; onTriggered: histMenu.model.source = 17 }
        MenuItem { objectName: "histogramMenu.rOI9AreaToolStripMenuItem"; text: "ROI 9 Area"; font.bold: histMenu.model && histMenu.model.source === 18; onTriggered: histMenu.model.source = 18 }
        MenuItem { objectName: "histogramMenu.rOI10AreaToolStripMenuItem"; text: "ROI 10 Area"; font.bold: histMenu.model && histMenu.model.source === 19; onTriggered: histMenu.model.source = 19 }
        MenuItem { objectName: "histogramMenu.liveViewToolStripMenuItem"; text: "Zoom Window"; font.bold: histMenu.model && histMenu.model.source === 6; onTriggered: histMenu.model.source = 6 }
        MenuItem { objectName: "histogramMenu.toolStripMenuItem1"; text: "Live View Spectrum"; font.bold: histMenu.model && histMenu.model.source === 5; onTriggered: histMenu.model.source = 5 }
    }
    Menu {
        title: "Number Of Bins"
        MenuItem { objectName: "histogramMenu.toolStripMenuItem11"; text: "512 Bins"; font.bold: histMenu.model && histMenu.model.bins === 512; onTriggered: histMenu.model.bins = 512 }
        MenuItem { objectName: "histogramMenu.toolStripMenuItem12"; text: "256 Bins"; font.bold: histMenu.model && histMenu.model.bins === 256; onTriggered: histMenu.model.bins = 256 }
        MenuItem { objectName: "histogramMenu.toolStripMenuItem13"; text: "128 Bins"; font.bold: histMenu.model && histMenu.model.bins === 128; onTriggered: histMenu.model.bins = 128 }
        MenuItem { objectName: "histogramMenu.toolStripMenuItem14"; text: "64 Bins"; font.bold: histMenu.model && histMenu.model.bins === 64; onTriggered: histMenu.model.bins = 64 }
        MenuItem { objectName: "histogramMenu.toolStripMenuItem15"; text: "32 Bins"; font.bold: histMenu.model && histMenu.model.bins === 32; onTriggered: histMenu.model.bins = 32 }
        MenuItem { objectName: "histogramMenu.toolStripMenuItem16"; text: "16 Bins"; font.bold: histMenu.model && histMenu.model.bins === 16; onTriggered: histMenu.model.bins = 16 }
        MenuItem { objectName: "histogramMenu.toolStripMenuItem17"; text: "8 Bins"; font.bold: histMenu.model && histMenu.model.bins === 8; onTriggered: histMenu.model.bins = 8 }
        MenuItem { objectName: "histogramMenu.toolStripMenuItem18"; text: "4 Bins"; font.bold: histMenu.model && histMenu.model.bins === 4; onTriggered: histMenu.model.bins = 4 }
    }
    MenuSeparator {}
    Menu {
        title: "Allow Palette Range Change"
        MenuItem { objectName: "histogramMenu.ShowRangedPaletteToolStripMenuItem1"; text: "Show Ranged Palette"; font.bold: histMenu.model && histMenu.model.ranged; onTriggered: histMenu.model.ranged = true }
        MenuItem { objectName: "histogramMenu.showFullPaletteToolStripMenuItem"; text: "Show Full Palette"; font.bold: histMenu.model && !histMenu.model.ranged; onTriggered: histMenu.model.ranged = false }
    }
    Menu {
        title: "Current Color Palette"
        MenuItem { objectName: "histogramMenu.useLiveViewPaletteToolStripMenuItem"; text: "Use Live View Palette"; font.bold: histMenu.model && !histMenu.model.dual; onTriggered: histMenu.model.dual = false }
        MenuItem { objectName: "histogramMenu.useDualPaletteToolStripMenuItem"; text: "Use Dual Palette"; font.bold: histMenu.model && histMenu.model.dual; onTriggered: histMenu.model.dual = true }
    }
}

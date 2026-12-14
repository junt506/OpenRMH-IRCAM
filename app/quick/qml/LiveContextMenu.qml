// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The live view's right-click menu (LiveViewStream.h LiveViewContextStrip): the entries for the palettes' inversion,
// the measurement elements, their colours, the label background and the drawing order, with the original's captions,
// order and enabling (the groups once a camera is open, each delete entry while its element exists). Each entry's
// objectName is "menu.<the original's item name>" for the parity map. The tools-panel, colour-bar visibility and
// sharpening entries came with the colorbar-menu design (2026-12-14).
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import IrcamUi

Menu {
    id: liveMenu
    property LiveSession session
    property MeasurementModel measurements
    property ViewOptions options
    property var valueDialog  // ValueDialog: the sharpening strength and deviation
    readonly property bool live: session !== null && session.open

    objectName: "liveContextMenu"
    palette.window: Theme.panel
    palette.base: Theme.panel
    palette.windowText: Theme.text
    palette.text: Theme.text
    palette.buttonText: Theme.text
    palette.button: Theme.panel
    palette.highlight: Theme.lime
    palette.highlightedText: Theme.charcoal
    palette.mid: Theme.line
    palette.dark: Theme.line
    palette.light: Theme.panel
    font.family: Theme.numberFont
    font.pixelSize: 12

    // What each colour entry sets once its dialog is accepted (the original's colour globals).
    function applyColour(target, colour) {
        const m = measurements;
        m.checkpoint("change colours");
        switch (target) {
        case "changeAllLabelsToolStripMenuItem":
            m.maxColour = colour; m.minColour = colour; m.centreColour = colour; m.spotPassive = colour; break;
        case "maxLabelToolStripMenuItem": m.maxColour = colour; break;
        case "minLabelColorToolStripMenuItem": m.minColour = colour; break;
        case "centerLabelColorToolStripMenuItem": m.centreColour = colour; break;
        // The spots' selected and passive colours show in classic mode only: picking one switches to it.
        case "labelSeletedColorToolStripMenuItem": m.spotSelected = colour; m.classicColours = true; break;
        case "labelPassiveColorToolStripMenuItem": m.spotPassive = colour; m.classicColours = true; break;
        case "selectedColorToolStripMenuItem": m.roiSelected = colour; break;
        case "passiveColorToolStripMenuItem": m.roiPassive = colour; break;
        case "selectedColorToolStripMenuItem1": m.lineSelected = colour; break;
        case "passiveColorToolStripMenuItem1": m.linePassive = colour; break;
        case "changeLabelColorsToolStripMenuItem": m.labelColour = colour; break;
        case "changeLabelBackgroundColorToolStripMenuItem": m.labelBackgroundColour = colour; break;
        }
    }

    // RMH_Winforms_ShowAndReadColorDialog: one dialog, opened for the entry that asked.
    ColorDialog {
        id: colourDialog
        property string target
        title: "Color"
        onAccepted: liveMenu.applyColour(target, selectedColor)
    }
    function chooseColour(target, current) {
        colourDialog.target = target;
        colourDialog.selectedColor = current;
        colourDialog.open();
    }

    MenuItem {
        objectName: "menu.LiveViewSplitViewToolStripMenuItem"
        text: "Toggle Live View Split View"
        enabled: liveMenu.live
        onTriggered: liveMenu.session.splitView = !liveMenu.session.splitView
    }
    MenuSeparator {}
    MenuItem {
        objectName: "menu.undockToolsPanelToolStripMenuItem"
        text: "Undock Tools Panel"
        onTriggered: liveMenu.options.undockTools()
    }
    MenuItem {
        objectName: "menu.toggleToolsPanelVisibilityToolStripMenuItem"
        text: "Toggle Tools Panel Visibility"
        onTriggered: liveMenu.options.toggleToolsPanel()
    }
    MenuItem {
        objectName: "menu.toggleColorBarVisibilityToolStripMenuItem"
        text: "Toggle ColorBar Visibility"
        onTriggered: liveMenu.options.colorBarVisible = !liveMenu.options.colorBarVisible
    }
    MenuSeparator {}

    Menu {
        objectName: "menu.invertColorPaletteToolStripMenuItem"
        title: "Invert Color Palette"
        MenuItem {
            objectName: "menu.invertLiveViewPaletteToolStripMenuItem"
            text: "Invert Live View Palette"
            onTriggered: liveMenu.session.invertLive = !liveMenu.session.invertLive
        }
        MenuItem {
            objectName: "menu.invertLiveViewDualPaletteToolStripMenuItem"
            text: "Invert Live View Dual Palette"
            onTriggered: liveMenu.session.invertDual = !liveMenu.session.invertDual
        }
        MenuItem {
            objectName: "menu.invertColorBarBackgroundPaletteToolStripMenuItem"
            text: "Invert ColorBar Background Palette"
            onTriggered: liveMenu.session.invertBackground = !liveMenu.session.invertBackground
        }
    }
    MenuSeparator {}

    Menu {
        objectName: "menu.LiveViewMWRotationStripMenuItem"
        title: "Live View Mouse Wheel Rotation"
        enabled: liveMenu.live
        MenuItem {
            objectName: "menu.toolStripMenuItem2"
            text: "Enable"
            onTriggered: liveMenu.session.wheelRotation = true
        }
        MenuItem {
            objectName: "menu.toolStripMenuItem3"
            text: "Disable"
            onTriggered: liveMenu.session.wheelRotation = false
        }
    }
    MenuItem {
        objectName: "menu.RotateLiveViewCWStripMenuItem"
        text: "Rotate Live View Image CW"
        enabled: liveMenu.live
        onTriggered: liveMenu.session.rotateCw()
    }
    MenuItem {
        objectName: "menu.RotateLiveViewCCWStripMenuItem"
        text: "Rotate Live View Image CCW"
        enabled: liveMenu.live
        onTriggered: liveMenu.session.rotateCcw()
    }
    MenuSeparator {}
    MenuItem {
        objectName: "menu.SetSharpStdDivToolStripMenuItem"
        text: "Set Sharpening Standard Deviation"
        onTriggered: liveMenu.valueDialog.openFor("Set UnSharp Standart Deviation", "Value Range: 0.2 To 2", 0.2, 2,
                                                  liveMenu.options.sharpeningDeviation, (v) => liveMenu.options.sharpeningDeviation = v)
    }
    MenuItem {
        objectName: "menu.imageSharpeningStrengthToolStripMenuItem"
        text: "Set Image Sharpening Strength"
        onTriggered: liveMenu.valueDialog.openFor("Set Sharpening Strength", "Value Range: 0 To 10", 0, 10,
                                                  liveMenu.options.sharpeningStrength, (v) => liveMenu.options.sharpeningStrength = v)
    }
    Menu {
        objectName: "menu.showUnsharpMaskToolStripMenuItem"
        title: "Edge Focus Assist Mode"
        MenuItem {
            objectName: "menu.ShowUnsharpTrueToolStripMenuItem"
            text: "Enable"
            font.bold: liveMenu.options !== null && liveMenu.options.edgeFocusAssist
            onTriggered: liveMenu.options.edgeFocusAssist = true
        }
        MenuItem {
            objectName: "menu.ShowUnsharpFalseToolStripMenuItem"
            text: "Disable"
            font.bold: liveMenu.options !== null && !liveMenu.options.edgeFocusAssist
            onTriggered: liveMenu.options.edgeFocusAssist = false
        }
    }
    MenuSeparator {}

    Menu {
        id: deleteLines
        objectName: "menu.deleteLineToolStripMenuItem"
        title: "Delete Line"
        enabled: liveMenu.live
        Instantiator {
            model: 5
            delegate: MenuItem {
                required property int index
                objectName: "menu.line" + (index + 1) + "ToolStripMenuItem"
                text: "Line " + (index + 1)
                enabled: { liveMenu.measurements.revision; return liveMenu.measurements.line(index).active === true; }
                onTriggered: liveMenu.measurements.remove(1, index)
            }
            onObjectAdded: (index, object) => deleteLines.insertItem(index, object)
            onObjectRemoved: (index, object) => deleteLines.removeItem(object)
        }
        MenuItem {
            objectName: "menu.deleteAllToolStripMenuItem3"
            text: "Delete All"
            onTriggered: liveMenu.measurements.removeAll(1)
        }
    }
    Menu {
        id: deleteRois
        objectName: "menu.deleteROIToolStripMenuItem"
        title: "Delete Live ROI"
        enabled: liveMenu.live
        Instantiator {
            model: 10
            delegate: MenuItem {
                required property int index
                objectName: "menu.rOI" + (index + 1) + "ToolStripMenuItem"
                text: "ROI " + (index + 1)
                enabled: { liveMenu.measurements.revision; return liveMenu.measurements.roi(index).active === true; }
                onTriggered: liveMenu.measurements.remove(2, index)
            }
            onObjectAdded: (index, object) => deleteRois.insertItem(index, object)
            onObjectRemoved: (index, object) => deleteRois.removeItem(object)
        }
        MenuItem {
            objectName: "menu.deleteAllToolStripMenuItem"
            text: "Delete All"
            onTriggered: liveMenu.measurements.removeAll(2)
        }
    }
    Menu {
        id: deleteSpots
        objectName: "menu.deleteTempLabelToolStripMenuItem"
        title: "Delete Temp Label"
        enabled: liveMenu.live
        Instantiator {
            model: 10
            delegate: MenuItem {
                required property int index
                objectName: "menu.tempMeas" + (index + 1) + "ToolStripMenuItem"
                text: "Temp Meas " + (index + 1)
                enabled: { liveMenu.measurements.revision; return liveMenu.measurements.spot(index).active === true; }
                onTriggered: liveMenu.measurements.remove(0, index)
            }
            onObjectAdded: (index, object) => deleteSpots.insertItem(index, object)
            onObjectRemoved: (index, object) => deleteSpots.removeItem(object)
        }
        MenuItem {
            objectName: "menu.deleteAllToolStripMenuItem1"
            text: "Delete All"
            onTriggered: liveMenu.measurements.removeAll(0)
        }
    }
    MenuItem {
        objectName: "menu.deleteAllToolStripMenuItem2"
        text: "Delete All"
        enabled: liveMenu.live
        onTriggered: liveMenu.measurements.removeAllElements()
    }
    MenuSeparator {}

    Menu {
        objectName: "menu.enableLabelBackgroundToolStripMenuItem"
        title: "Enable Label Background"
        MenuItem {
            objectName: "menu.enableBackgroundToolStripMenuItem"
            text: "Enable Background"
            onTriggered: {
                liveMenu.measurements.checkpoint("label background");
                liveMenu.measurements.labelBackground = true;
            }
        }
        MenuItem {
            objectName: "menu.disableBackgroundToolStripMenuItem"
            text: "Disable Background"
            onTriggered: {
                liveMenu.measurements.checkpoint("label background");
                liveMenu.measurements.labelBackground = false;
            }
        }
    }
    MenuSeparator {}

    Menu {
        objectName: "menu.changeLineColorsToolStripMenuItem"
        title: "Change Line Colors"
        enabled: liveMenu.live
        MenuItem {
            objectName: "menu.selectedColorToolStripMenuItem1"
            text: "Selected Color"
            onTriggered: liveMenu.chooseColour("selectedColorToolStripMenuItem1", liveMenu.measurements.lineSelected)
        }
        MenuItem {
            objectName: "menu.passiveColorToolStripMenuItem1"
            text: "Passive Color"
            onTriggered: liveMenu.chooseColour("passiveColorToolStripMenuItem1", liveMenu.measurements.linePassive)
        }
    }
    Menu {
        objectName: "menu.changeROIColorsToolStripMenuItem"
        title: "Change ROI Colors"
        enabled: liveMenu.live
        MenuItem {
            objectName: "menu.selectedColorToolStripMenuItem"
            text: "Selected Color"
            onTriggered: liveMenu.chooseColour("selectedColorToolStripMenuItem", liveMenu.measurements.roiSelected)
        }
        MenuItem {
            objectName: "menu.passiveColorToolStripMenuItem"
            text: "Passive Color"
            onTriggered: liveMenu.chooseColour("passiveColorToolStripMenuItem", liveMenu.measurements.roiPassive)
        }
    }
    Menu {
        objectName: "menu.changeLabelColorToolStripMenuItem"
        title: "Change Crosshair Colors"
        MenuItem {
            objectName: "menu.changeAllLabelsToolStripMenuItem"
            text: "Change All Crosshair"
            onTriggered: liveMenu.chooseColour("changeAllLabelsToolStripMenuItem", liveMenu.measurements.maxColour)
        }
        MenuItem {
            objectName: "menu.maxLabelToolStripMenuItem"
            text: "Max Crosshair Color"
            onTriggered: liveMenu.chooseColour("maxLabelToolStripMenuItem", liveMenu.measurements.maxColour)
        }
        MenuItem {
            objectName: "menu.minLabelColorToolStripMenuItem"
            text: "Min Crosshair Color"
            onTriggered: liveMenu.chooseColour("minLabelColorToolStripMenuItem", liveMenu.measurements.minColour)
        }
        MenuItem {
            objectName: "menu.centerLabelColorToolStripMenuItem"
            text: "Center Crosshair Color"
            onTriggered: liveMenu.chooseColour("centerLabelColorToolStripMenuItem", liveMenu.measurements.centreColour)
        }
        MenuItem {
            objectName: "menu.labelSeletedColorToolStripMenuItem"
            text: "Temp Crosshair Seleted Color"
            onTriggered: liveMenu.chooseColour("labelSeletedColorToolStripMenuItem", liveMenu.measurements.spotSelected)
        }
        MenuItem {
            objectName: "menu.labelPassiveColorToolStripMenuItem"
            text: "Temp Crosshair Passive Color"
            onTriggered: liveMenu.chooseColour("labelPassiveColorToolStripMenuItem", liveMenu.measurements.spotPassive)
        }
    }
    MenuItem {
        objectName: "menu.classicSpotColors"
        text: "Classic Spot Colors"
        checkable: true
        checked: liveMenu.measurements ? liveMenu.measurements.classicColours : false
        onTriggered: {
            liveMenu.measurements.checkpoint("spot colours");
            liveMenu.measurements.classicColours = !liveMenu.measurements.classicColours;
            checked = Qt.binding(() => liveMenu.measurements.classicColours);
        }
    }
    MenuItem {
        objectName: "menu.changeLabelColorsToolStripMenuItem"
        text: "Change Label Colors"
        onTriggered: liveMenu.chooseColour("changeLabelColorsToolStripMenuItem", liveMenu.measurements.labelColour)
    }
    MenuItem {
        objectName: "menu.changeLabelBackgroundColorToolStripMenuItem"
        text: "Change Label Background Color"
        onTriggered: liveMenu.chooseColour("changeLabelBackgroundColorToolStripMenuItem", liveMenu.measurements.labelBackgroundColour)
    }
    MenuSeparator {}

    Menu {
        objectName: "menu.changeZOrderToolStripMenuItem"
        title: "Change Drawing Order"
        MenuItem { objectName: "menu.rOIsToolStripMenuItem"; text: "ROI Boxes:"; enabled: false }
        MenuItem {
            objectName: "menu.rOIBringToFrontToolStripMenuItem"
            text: "Bring To Front"
            onTriggered: { liveMenu.measurements.checkpoint("drawing order"); liveMenu.measurements.zOrder = 1; }   // _ZOrden_RectanglesInFront
        }
        MenuItem { objectName: "menu.tempMeasurementsToolStripMenuItem"; text: "Temp Measurements:"; enabled: false }
        MenuItem {
            objectName: "menu.bringToFrontToolStripMenuItem"
            text: "Bring To Front"
            onTriggered: { liveMenu.measurements.checkpoint("drawing order"); liveMenu.measurements.zOrder = 0; }   // _ZOrden_CrosshairsInFront
        }
        MenuItem { objectName: "menu.spectrumLinesToolStripMenuItem"; text: "Spectrum Lines:"; enabled: false }
        MenuItem {
            objectName: "menu.bringToFrontToolStripMenuItem1"
            text: "Bring To Front"
            onTriggered: { liveMenu.measurements.checkpoint("drawing order"); liveMenu.measurements.zOrder = 2; }   // _ZOrden_LinesInFront
        }
    }
}

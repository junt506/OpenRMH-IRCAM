// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// All 25 LiveViewTools functions (legacy tooltips, lime border while on, disabled until ported) and the three
// palette boxes.
import QtQuick
import QtQuick.Controls
import IrcamUi

Column {
    id: grid
    property ToolController tools
    property LiveSession session
    spacing: 8
    property int revision: 0   // re-reads the border colours when the controller changes

    Connections {
        target: grid.tools
        function onChanged() { grid.revision++; }
    }

    Grid {
        columns: 5
        spacing: 5
        Repeater {
            model: 25
            delegate: Rectangle {
                id: tool
                required property int index
                objectName: "tool." + grid.tools.controlName(index)
                readonly property string toolTipText: grid.tools.toolTip(index)
                readonly property color borderColour: { grid.revision; return grid.tools.border(index); }
                width: 38
                height: 34
                radius: 2
                enabled: { grid.revision; return grid.tools.enabled(index); }  // Ultra Resolution: not while recording
                opacity: enabled ? 1.0 : 0.3
                color: area.pressed ? "#2a2c27" : "#1f201d"
                border.width: 1
                border.color: borderColour
                Behavior on border.color { ColorAnimation { duration: Theme.fast } }
                scale: area.pressed ? 0.93 : 1.0
                Behavior on scale { SpringAnimation { spring: 9; damping: 0.4 } }
                Image {
                    anchors.centerIn: parent
                    source: "qrc:/icons/" + grid.tools.controlName(tool.index) + ".svg"
                    sourceSize: Qt.size(20, 20)
                }
                MouseArea {
                    id: area
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: grid.tools.press(tool.index)
                }
                ToolTip.visible: area.containsMouse
                ToolTip.delay: 500
                ToolTip.text: toolTipText
            }
        }
    }

    component PaletteBox: Column {
        id: box
        property string label
        property int selected
        signal chosen(int index)
        property alias currentIndex: combo.currentIndex
        property alias comboName: combo.objectName
        width: grid.width
        spacing: 2
        Text { text: box.label; color: Theme.dim; font.family: Theme.labelFont; font.pixelSize: 13; font.letterSpacing: 1 }
        ComboBox {
            id: combo
            width: parent.width
            model: grid.session ? grid.session.paletteNames : []
            currentIndex: box.selected
            font.family: Theme.numberFont
            font.pixelSize: 12
            onActivated: (index) => box.chosen(index)
        }
    }

    PaletteBox {
        label: "LIVE COLOR PALETTE"
        comboName: "palette.live"
        selected: grid.session ? grid.session.livePalette : 0
        onChosen: (index) => grid.session.livePalette = index
    }
    PaletteBox {
        label: "DUAL COLOR PALETTE"
        comboName: "palette.dual"
        selected: grid.session ? grid.session.dualPalette : 0
        onChosen: (index) => grid.session.dualPalette = index
    }
    PaletteBox {
        label: "COLORBAR BACK PALETTE"
        comboName: "palette.background"
        selected: grid.session ? grid.session.backgroundPalette : 0
        onChosen: (index) => grid.session.backgroundPalette = index
    }
}

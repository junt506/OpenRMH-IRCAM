// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The original's Live View Statistics window (StatisticsWindow.h), statistics design 2026-12-13: opened by the
// Statistics tool, shown while `statistics.shown`; a click on a peak value resets it; "Always In Front" keeps it on
// top (TopMost).
import QtQuick
import QtQuick.Controls
import QtQuick.Window
import IrcamUi

Window {
    palette: Theme.controls
    id: win
    objectName: "statistics.window"
    property StatisticsModel statistics
    title: "Live View Statistics:"
    width: 520
    height: 560
    color: "#232323"
    readonly property var rows: statistics ? statistics.rows : []
    visible: statistics !== null && statistics.shown
    transientParent: null  // its own window, as the original's Show() without an owner
    flags: Qt.Window | (statistics && statistics.alwaysInFront ? Qt.WindowStaysOnTopHint : 0)
    onClosing: (close) => { if (statistics) statistics.shown = false }

    Column {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 6
        Text {
            text: "Live View Statistics And Information:"
            color: Theme.lime
            font.family: Theme.labelFont
            font.pixelSize: 18
        }
        // 18 fixed rows bound by index (not a Repeater: the rows change every frame).
        component StatRow: Row {
            id: statRow
            property int index
            property bool resets: false
            property string areaName: ""
            signal clicked()
            readonly property var rowData: win.rows.length > index ? win.rows[index] : ({label: "", value: ""})
            spacing: 10
            Text {
                width: 270
                text: statRow.rowData.label
                color: Theme.text
                font.family: Theme.numberFont
                font.pixelSize: 12
            }
            Text {
                width: 200
                text: statRow.rowData.value
                color: "white"
                font.family: Theme.numberFont
                font.pixelSize: 12
                font.bold: true
                MouseArea {
                    objectName: statRow.areaName
                    anchors.fill: parent
                    enabled: statRow.resets
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: statRow.clicked()
                }
            }
        }
        StatRow { index: 0 }
        StatRow { index: 1 }
        StatRow { index: 2 }
        StatRow { index: 3 }
        StatRow { index: 4 }
        StatRow { index: 5 }
        StatRow { index: 6 }
        StatRow { index: 7 }
        StatRow { index: 8 }
        StatRow { index: 9 }
        StatRow { index: 10 }
        StatRow { index: 11 }
        StatRow { index: 12 }
        StatRow { index: 13 }
        StatRow { index: 14 }
        StatRow { index: 15 }
        // MaxPeakLabel_Click / MinPeakLabel_Click: a click on the value resets the peak.
        StatRow { areaName: "statistics.maxPeak"; index: 16; resets: true; onClicked: win.statistics.resetMaxPeak() }
        StatRow { areaName: "statistics.minPeak"; index: 17; resets: true; onClicked: win.statistics.resetMinPeak() }
        CheckBox {
            objectName: "statistics.alwaysInFront"
            text: "Always In Front"
            checked: win.statistics !== null && win.statistics.alwaysInFront
            onToggled: win.statistics.alwaysInFront = checked
        }
    }
}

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
    id: win
    objectName: "statistics.window"
    property StatisticsModel statistics
    title: "Live View Statistics:"
    width: 520
    height: 560
    color: "#232323"
    visible: statistics !== null && statistics.shown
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
        component StatRow: Row {
            property string label
            property string value
            property alias valueItem: valueText
            spacing: 10
            Text {
                width: 270
                text: parent.label
                color: Theme.text
                font.family: Theme.numberFont
                font.pixelSize: 12
            }
            Text {
                id: valueText
                width: 200
                text: parent.value
                color: "white"
                font.family: Theme.numberFont
                font.pixelSize: 12
                font.bold: true
            }
        }
        readonly property var rows: win.statistics ? win.statistics.rows : []
        Repeater {
            model: parent.rows.slice(0, 16)
            StatRow {
                required property var modelData
                label: modelData.label
                value: modelData.value
            }
        }
        // MaxPeakLabel_Click / MinPeakLabel_Click: a click on the value resets the peak.
        StatRow {
            label: parent.rows.length > 16 ? parent.rows[16].label : ""
            value: parent.rows.length > 16 ? parent.rows[16].value : ""
            MouseArea {
                objectName: "statistics.maxPeak"
                x: 280
                width: 200
                height: parent.height
                cursorShape: Qt.PointingHandCursor
                onClicked: win.statistics.resetMaxPeak()
            }
        }
        StatRow {
            label: parent.rows.length > 17 ? parent.rows[17].label : ""
            value: parent.rows.length > 17 ? parent.rows[17].value : ""
            MouseArea {
                objectName: "statistics.minPeak"
                x: 280
                width: 200
                height: parent.height
                cursorShape: Qt.PointingHandCursor
                onClicked: win.statistics.resetMinPeak()
            }
        }
        CheckBox {
            objectName: "statistics.alwaysInFront"
            text: "Always In Front"
            checked: win.statistics !== null && win.statistics.alwaysInFront
            onToggled: win.statistics.alwaysInFront = checked
        }
    }
}

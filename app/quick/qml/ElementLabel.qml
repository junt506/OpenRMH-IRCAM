// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// A measurement label: text in CommonLabelColor on the translucent CommonLabelBackgroundColor (alpha 180) when
// EnableLabelBackgroundFlag is on; all three come from the model when one is given.
import QtQuick
import IrcamUi

Rectangle {
    property alias text: label.text
    property MeasurementModel measurements
    property bool labelBackground: measurements ? measurements.labelBackground : true
    property color textColour: measurements ? measurements.labelColour : "white"
    property color accent: "transparent"   // a stripe of the element's own colour (distinct spot colours)
    property color backgroundColour: measurements ? measurements.labelBackgroundColour : Qt.rgba(35 / 255, 35 / 255, 35 / 255, 1)
    width: label.implicitWidth + 10 + (accent.a > 0 ? 4 : 0)
    height: label.implicitHeight + 4
    color: labelBackground ? Qt.rgba(backgroundColour.r, backgroundColour.g, backgroundColour.b, 180 / 255) : "transparent"
    visible: label.text.length > 0
    Rectangle {
        visible: parent.accent.a > 0
        width: 3
        height: parent.height
        color: parent.accent
    }
    Text {
        id: label
        anchors.centerIn: parent
        anchors.horizontalCenterOffset: parent.accent.a > 0 ? 2 : 0
        color: parent.textColour
        style: parent.labelBackground ? Text.Normal : Text.Outline   // readable on any palette without the background
        styleColor: Qt.rgba(0, 0, 0, 0.8)
        font.family: Theme.numberFont
        font.pixelSize: 11
    }
}

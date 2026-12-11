// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// A measurement label: white text (CommonLabelColor) on the translucent legacy label background when
// EnableLabelBackgroundFlag is on.
import QtQuick
import IrcamUi

Rectangle {
    property alias text: label.text
    property bool labelBackground: true
    property color textColour: "white"
    width: label.implicitWidth + 10
    height: label.implicitHeight + 4
    color: labelBackground ? Qt.rgba(35 / 255, 35 / 255, 35 / 255, 180 / 255) : "transparent"
    visible: label.text.length > 0
    Text {
        id: label
        anchors.centerIn: parent
        color: parent.textColour
        style: parent.labelBackground ? Text.Normal : Text.Outline   // readable on any palette without the background
        styleColor: Qt.rgba(0, 0, 0, 0.8)
        font.family: Theme.numberFont
        font.pixelSize: 11
    }
}

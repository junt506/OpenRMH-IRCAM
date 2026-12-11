// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// A screen whose port comes in a later plan.
import QtQuick
import IrcamUi

Rectangle {
    property string name
    color: Theme.charcoal
    Column {
        anchors.centerIn: parent
        spacing: 6
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: parent.parent.name.toUpperCase()
            color: Theme.text
            font.family: Theme.labelFont
            font.pixelSize: 40
            font.weight: Font.ExtraBold
            font.letterSpacing: 3
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Not ported yet"
            color: Theme.dim
            font.family: Theme.numberFont
            font.pixelSize: 13
        }
    }
}

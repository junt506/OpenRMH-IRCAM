// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// A crosshair with a dark outline, centred on the item: spots, and the Max/Min marks of lines and ROIs.
import QtQuick

Item {
    id: mark
    property color colour: "white"
    property real arm: 18       // the full length of each bar
    property real thickness: 2
    width: arm + 6
    height: arm + 6
    Rectangle { anchors.centerIn: parent; width: mark.thickness + 3; height: mark.arm + 3; radius: 1; color: Qt.rgba(0, 0, 0, 0.65) }
    Rectangle { anchors.centerIn: parent; width: mark.arm + 3; height: mark.thickness + 3; radius: 1; color: Qt.rgba(0, 0, 0, 0.65) }
    Rectangle { anchors.centerIn: parent; width: mark.thickness; height: mark.arm; color: mark.colour; antialiasing: true }
    Rectangle { anchors.centerIn: parent; width: mark.arm; height: mark.thickness; color: mark.colour; antialiasing: true }
}

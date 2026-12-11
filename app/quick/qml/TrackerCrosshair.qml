// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// One tracker crosshair in the A1 style: a breathing ring and a 2 px cross in the legacy colour, with its label on
// the translucent legacy label background, placed towards the image centre by quadrant.
import QtQuick
import IrcamUi

Item {
    id: cross
    required property Tracker tracker
    required property ThermalImageItem image
    property bool labelBackground: true   // EnableLabelBackgroundFlag

    width: 30
    height: 30
    visible: tracker.visible
    // The pixel centre of the (sub-pixel) position, on the image.
    readonly property point at: { image.imageRect; return image.imageToItem(tracker.position.x + 0.5, tracker.position.y + 0.5); }
    x: at.x - width / 2
    y: at.y - height / 2

    Rectangle {
        anchors.centerIn: parent
        width: 22
        height: 22
        radius: width / 2
        color: "transparent"
        border.width: 1.5
        border.color: cross.tracker.colour
        SequentialAnimation on scale {
            loops: Animation.Infinite
            running: cross.visible
            NumberAnimation { from: 1.0; to: 1.15; duration: 1100; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1.15; to: 1.0; duration: 1100; easing.type: Easing.InOutSine }
        }
    }
    Rectangle { anchors.centerIn: parent; width: 2; height: 12; color: cross.tracker.colour }
    Rectangle { anchors.centerIn: parent; width: 12; height: 2; color: cross.tracker.colour }

    Rectangle {
        id: label
        // Quadrant 1 (upper right) and 4 put the label to the left, 2 and 3 to the right; 1 and 2 below, 3 and 4 above.
        readonly property bool toLeft: cross.tracker.quadrant === 1 || cross.tracker.quadrant === 4
        readonly property bool above: cross.tracker.quadrant === 3 || cross.tracker.quadrant === 4
        x: toLeft ? -width - 4 : cross.width + 4
        y: above ? -height - 2 : cross.height + 2
        width: text.implicitWidth + 12
        height: text.implicitHeight + 6
        color: cross.labelBackground ? Qt.rgba(35 / 255, 35 / 255, 35 / 255, 180 / 255) : "transparent"
        Behavior on x { SpringAnimation { spring: 5; damping: 0.45 } }
        Behavior on y { SpringAnimation { spring: 5; damping: 0.45 } }
        Text {
            id: text
            anchors.centerIn: parent
            text: cross.tracker.label
            color: "white"   // CommonLabelColor
            font.family: Theme.numberFont
            font.pixelSize: 12
        }
    }
}

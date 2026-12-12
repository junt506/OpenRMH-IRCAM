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
    property color colour: tracker.colour  // Max/Min/CenterCrosshairColor
    property color labelColour: "white"    // CommonLabelColor
    property color labelBackgroundColour: Qt.rgba(35 / 255, 35 / 255, 35 / 255, 1)  // CommonLabelBackgroundColor

    // The label's quadrant on the (possibly rotated) view.
    readonly property int quadrant: { image.rotation; return image.displayQuadrant(tracker.quadrant); }
    width: 40
    height: 40
    visible: tracker.visible
    // The pixel centre of the (sub-pixel) position, on the image.
    readonly property point at: { image.imageRect; return image.imageToItem(tracker.position.x + 0.5, tracker.position.y + 0.5); }
    x: at.x - width / 2
    y: at.y - height / 2

    // A dark outline under the ring and the cross keeps them readable on any palette.
    Item {
        id: outline
        objectName: "crosshairOutline"
        anchors.fill: parent
        Rectangle {
            anchors.centerIn: parent
            width: ring.width + 3
            height: width
            radius: width / 2
            color: "transparent"
            border.width: 5
            border.color: Qt.rgba(0, 0, 0, 0.65)
            scale: ring.scale
        }
        Rectangle { anchors.centerIn: parent; width: 6; height: 20; radius: 1; color: Qt.rgba(0, 0, 0, 0.65) }
        Rectangle { anchors.centerIn: parent; width: 20; height: 6; radius: 1; color: Qt.rgba(0, 0, 0, 0.65) }
    }
    Rectangle {
        id: ring
        anchors.centerIn: parent
        width: 28
        height: 28
        radius: width / 2
        color: "transparent"
        border.width: 2.5
        border.color: cross.colour
        SequentialAnimation on scale {
            loops: Animation.Infinite
            running: cross.visible
            NumberAnimation { from: 1.0; to: 1.12; duration: 1100; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1.12; to: 1.0; duration: 1100; easing.type: Easing.InOutSine }
        }
    }
    Rectangle { anchors.centerIn: parent; width: 3; height: 18; color: cross.colour }
    Rectangle { anchors.centerIn: parent; width: 18; height: 3; color: cross.colour }

    Rectangle {
        id: label
        // Quadrant 1 (upper right) and 4 put the label to the left, 2 and 3 to the right; 1 and 2 below, 3 and 4 above.
        readonly property bool toLeft: cross.quadrant === 1 || cross.quadrant === 4
        readonly property bool above: cross.quadrant === 3 || cross.quadrant === 4
        // The quadrant decides, unless the label would pass the tape (image.overlayRight) or the view's left edge.
        readonly property bool rightBlocked: cross.x + cross.width + 4 + width > cross.image.overlayRight
        readonly property bool leftBlocked: cross.x - width - 4 < 0
        readonly property bool onLeft: (toLeft || rightBlocked) && !(leftBlocked && !rightBlocked)
        x: onLeft ? -width - 4 : cross.width + 4
        y: above ? -height - 2 : cross.height + 2
        width: text.implicitWidth + 12
        height: text.implicitHeight + 6
        color: cross.labelBackground ? Qt.rgba(cross.labelBackgroundColour.r, cross.labelBackgroundColour.g, cross.labelBackgroundColour.b, 180 / 255) : "transparent"
        Behavior on x { SpringAnimation { spring: 5; damping: 0.45 } }
        Behavior on y { SpringAnimation { spring: 5; damping: 0.45 } }
        Text {
            id: text
            anchors.centerIn: parent
            text: cross.tracker.label
            color: cross.labelColour
            font.family: Theme.numberFont
            font.pixelSize: 12
        }
    }
}

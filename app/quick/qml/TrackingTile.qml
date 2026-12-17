// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// One smart-tracking tile (design 2026-12-12 Part B): its target zoomed so it fills about half the tile, gliding as
// the target moves, in its slot's colour with its number and hottest temperature. Left-click pins / unpins it,
// right-click dismisses its target (Hottest: skips to the next hottest). LOCKED shows in Hottest mode. A tile whose target has gone fades out.
import QtQuick
import IrcamUi

Item {
    id: tile
    required property int index
    required property int trackId
    required property int slot
    required property string colour
    required property real bx
    required property real by
    required property real bw
    required property real bh
    required property real kw  // the hot core's box (its face): the tile zooms on it
    required property real kh
    required property real cx
    required property real cy
    required property string label
    required property bool pinned
    required property bool lost
    required property bool locked
    required property bool ending
    property LiveSession session
    property TrackingModel tracking

    objectName: "tracking.tile." + (slot + 1)
    required property bool seen  // false: not found in the last few frames; the tile waits, dimmed, until it is or ends
    opacity: ending ? 0 : seen || lost ? 1 : 0.45
    Behavior on opacity { NumberAnimation { duration: tile.ending ? 400 : 200 } }

    // The framing in image pixels, at the frame's aspect and centred on the aim (the hot core): twice the target's size,
    // or 2.5 times its hot core's if more (at least 24 pixels wide), but never more than a third of the frame, so the
    // tile always zooms at least 3x (owner, 2026-12-15: a close person's box is the whole frame), unless the core
    // itself is bigger: then the core and a little around it. Kept on the frame.
    readonly property size frame: view.frameSize
    readonly property real aspect: frame.width > 0 && frame.height > 0 ? frame.width / frame.height : 4 / 3
    property real fx: cx
    property real fy: cy
    readonly property real coreWidth: Math.max(kw, kh * aspect)
    property real fw: Math.min(frame.width > 0 ? Math.max(frame.width / 3, 1.2 * coreWidth) : 1e9,
                               Math.max(24, 2 * Math.max(bw, bh * aspect), 2.5 * coreWidth))
    Behavior on fx { NumberAnimation { duration: 40 } }  // one camera frame
    Behavior on fy { NumberAnimation { duration: 40 } }
    Behavior on fw { NumberAnimation { duration: 160 } }
    readonly property rect framing: {
        const w = Math.min(fw, frame.width > 0 ? frame.width : fw), h = w / aspect;
        const x = Math.max(0, Math.min(fx - w / 2, frame.width - w)), y = Math.max(0, Math.min(fy - h / 2, frame.height - h));
        return Qt.rect(x, y, w, h);
    }

    Rectangle { anchors.fill: parent; color: Qt.rgba(0.1, 0.1, 0.1, 1) }
    ThermalImageItem {
        id: view
        objectName: tile.objectName + ".image"
        x: 2
        y: 2
        width: parent.width - 4
        height: parent.height - strip.height - 4
        session: tile.session
        sourceRect: tile.framing
        forceLinear: true
    }
    // Hottest: the target is locked (until it leaves).
    Rectangle {
        objectName: tile.objectName + ".locked"
        visible: tile.locked
        x: 6
        y: 6
        width: lockedText.implicitWidth + 10
        height: lockedText.implicitHeight + 4
        radius: 3
        color: Theme.lime
        Text {
            id: lockedText
            anchors.centerIn: parent
            text: "LOCKED"
            color: Theme.charcoal
            font.family: Theme.labelFont
            font.pixelSize: 11
            font.letterSpacing: 1
        }
    }
    Rectangle {
        id: strip
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 22
        color: Qt.rgba(0.078, 0.082, 0.075, 0.92)
        Text {
            id: number
            anchors.left: parent.left
            anchors.leftMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            text: String.fromCharCode(0x2460 + tile.slot)  // circled 1..10
            color: tile.colour
            font.pixelSize: 15
        }
        Text {
            anchors.left: number.right
            anchors.leftMargin: 6
            anchors.right: badge.left
            anchors.verticalCenter: parent.verticalCenter
            text: tile.label
            elide: Text.ElideRight
            color: Theme.text
            font.family: Theme.numberFont
            font.pixelSize: 11
        }
        Text {
            id: badge
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            text: tile.lost ? "LOST" : !tile.seen ? "SEARCHING" : tile.pinned ? "PIN" : ""
            color: tile.lost || !tile.seen ? Theme.dim : Theme.lime
            font.family: Theme.labelFont
            font.pixelSize: 12
            font.letterSpacing: 1
        }
    }
    Rectangle { anchors.fill: parent; color: "transparent"; border.width: 2; border.color: tile.colour }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        enabled: !tile.ending
        onClicked: (mouse) => {
            if (!tile.tracking) return;
            if (mouse.button === Qt.RightButton) tile.tracking.dismiss(tile.trackId);
            else tile.tracking.pin(tile.trackId);
        }
    }
}

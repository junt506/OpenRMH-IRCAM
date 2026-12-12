// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// Smart tracking's outlines and links (design 2026-12-12 Part B): each target outlined on the live image in its
// tile's colour, easing between camera frames (80 ms, about one frame behind at most), and a thin line from the outline to its tile in the panel. Draws only; clicks pass.
import QtQuick
import IrcamUi

Item {
    id: overlay
    property ThermalImageItem image
    property Item panel
    property Item liveArea
    enabled: false

    Repeater {
        model: overlay.panel ? overlay.panel.rows : null
        Item {
            id: target
            required property int index
            required property int slot
            required property string colour
            required property real bx
            required property real by
            required property real bw
            required property real bh
            required property bool ending
            opacity: ending ? 0 : 1
            Behavior on opacity { NumberAnimation { duration: 1000 } }

            // The outline: the box on the (possibly rotated) image, in overlay coordinates.
            readonly property point a: { overlay.image.imageRect; return overlay.image.mapToItem(overlay, overlay.image.imageToItem(bx - 1, by - 1)); }
            readonly property point b: { overlay.image.imageRect; return overlay.image.mapToItem(overlay, overlay.image.imageToItem(bx + bw + 1, by + bh + 1)); }
            Rectangle {
                id: outline
                objectName: "tracking.outline." + (target.slot + 1)
                x: Math.min(target.a.x, target.b.x)
                y: Math.min(target.a.y, target.b.y)
                width: Math.abs(target.b.x - target.a.x)
                height: Math.abs(target.b.y - target.a.y)
                color: "transparent"
                radius: 3
                border.width: 2
                border.color: target.colour
                visible: overlay.liveArea ? x < overlay.liveArea.width : true
                Behavior on x { NumberAnimation { duration: 80 } }
                Behavior on y { NumberAnimation { duration: 80 } }
                Behavior on width { NumberAnimation { duration: 80 } }
                Behavior on height { NumberAnimation { duration: 80 } }
                Rectangle { anchors.fill: parent; anchors.margins: -2; radius: 4; color: "transparent"; border.width: 1; border.color: Qt.rgba(0, 0, 0, 0.6) }
            }
            // The link from the outline's right side to the tile's left side.
            readonly property rect tile: {
                overlay.panel.layoutColumns; overlay.panel.width; overlay.panel.tileWidth; overlay.panel.y;
                const r = overlay.panel.tileRect(index);
                const p = overlay.panel.mapToItem(overlay, r.x, r.y);
                return Qt.rect(p.x, p.y, r.width, r.height);
            }
            readonly property point start: Qt.point(outline.x + outline.width, outline.y + outline.height / 2)
            readonly property point end: Qt.point(tile.x, tile.y + tile.height / 2)
            Rectangle {
                objectName: "tracking.link." + (target.slot + 1)
                readonly property point from: overlay.mapToItem(null, target.start.x, target.start.y)
                readonly property point to: overlay.mapToItem(null, target.end.x, target.end.y)
                readonly property real length: Math.hypot(target.end.x - target.start.x, target.end.y - target.start.y)
                visible: outline.visible && length > 1
                x: (target.start.x + target.end.x) / 2 - width / 2
                y: (target.start.y + target.end.y) / 2 - height / 2
                width: length
                height: 1.5
                antialiasing: true
                rotation: Math.atan2(target.end.y - target.start.y, target.end.x - target.start.x) * 180 / Math.PI
                color: target.colour
                opacity: 0.75
            }
        }
    }
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// Smart tracking's outlines and links (design 2026-12-12 Part B): each target outlined on the live image in its
// tile's colour with its tile's number, easing between camera frames (80 ms, about one frame behind at most), and a
// thin line from a dot on the target itself (its hot core, ADR-037) to its tile in the panel: a close person's box covers most
// of the image, so a line from the box's edge pointed at nothing (owner, 2026-12-14). In Hottest mode the other targets show as thin grey outlines with a LOCK chip; only the
// chips take clicks (the image stays free for measurements).
import QtQuick
import IrcamUi

Item {
    id: overlay
    property ThermalImageItem image
    property Item panel
    property Item liveArea

    // The candidates as a model kept by id: each frame updates them in place, so a chip under the mouse survives
    // between press and release (a plain list would rebuild every chip 25 times a second).
    ListModel { id: candidateModel }
    Connections {
        target: overlay.panel ? overlay.panel.tracking : null
        function onTracksChanged() { overlay.syncCandidates(); }
    }
    function syncCandidates() {
        const list = overlay.panel && overlay.panel.tracking ? overlay.panel.tracking.candidates : [];
        const seen = {};
        for (const c of list) {
            seen[c.id] = true;
            const fields = {candidateId: c.id, bx: c.box.x, by: c.box.y, bw: c.box.width, bh: c.box.height};
            let found = -1;
            for (let i = 0; i < candidateModel.count; i++)
                if (candidateModel.get(i).candidateId === c.id) { found = i; break; }
            if (found >= 0) candidateModel.set(found, fields);
            else candidateModel.append(fields);
        }
        for (let i = candidateModel.count - 1; i >= 0; i--)
            if (!seen[candidateModel.get(i).candidateId]) candidateModel.remove(i);
    }

    Repeater {
        model: candidateModel
        Rectangle {
            id: candidate
            required property int candidateId
            required property real bx
            required property real by
            required property real bw
            required property real bh
            objectName: "tracking.candidate." + candidateId
            readonly property rect box: Qt.rect(bx, by, bw, bh)
            readonly property point a: { overlay.image.imageRect; return overlay.image.mapToItem(overlay, overlay.image.imageToItem(box.x - 1, box.y - 1)); }
            readonly property point b: { overlay.image.imageRect; return overlay.image.mapToItem(overlay, overlay.image.imageToItem(box.x + box.width + 1, box.y + box.height + 1)); }
            x: Math.min(a.x, b.x)
            y: Math.min(a.y, b.y)
            width: Math.abs(b.x - a.x)
            height: Math.abs(b.y - a.y)
            visible: overlay.liveArea ? x < overlay.liveArea.width : true
            color: "transparent"
            radius: 3
            border.width: 1
            border.color: Theme.dim
            opacity: 0.8
            Rectangle {
                objectName: candidate.objectName + ".lock"
                x: 0
                y: candidate.y >= height + 2 ? -height - 2 : 2  // above the box, or inside it at the top edge
                width: chipText.implicitWidth + 10
                height: chipText.implicitHeight + 4
                radius: 3
                color: chipMouse.containsMouse ? Theme.lime : Theme.panel
                border.width: 1
                border.color: Theme.dim
                Text {
                    id: chipText
                    anchors.centerIn: parent
                    text: "LOCK"
                    color: chipMouse.containsMouse ? Theme.charcoal : Theme.text
                    font.family: Theme.labelFont
                    font.pixelSize: 10
                    font.letterSpacing: 1
                }
                MouseArea {
                    id: chipMouse
                    anchors.fill: parent
                    anchors.margins: -3
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: overlay.panel.tracking.lockTrack(candidate.candidateId)
                }
            }
        }
    }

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
            required property real cx
            required property real cy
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
            // Its tile's number, at the outline's top-left corner (inside it when the box reaches the image's top).
            Rectangle {
                objectName: "tracking.badge." + (target.slot + 1)
                readonly property string text: String(target.slot + 1)
                x: outline.x
                y: outline.y >= height + 2 ? outline.y - height - 2 : outline.y + 2
                width: badgeText.implicitWidth + 8
                height: badgeText.implicitHeight + 2
                radius: 3
                color: target.colour
                visible: outline.visible
                Text {
                    id: badgeText
                    anchors.centerIn: parent
                    text: parent.text
                    color: Theme.charcoal
                    font.family: Theme.numberFont
                    font.pixelSize: 11
                    font.bold: true
                }
            }
            // The dot on the target (its aim, the hot core), where the link starts.
            readonly property point centre: { overlay.image.imageRect; return overlay.image.mapToItem(overlay, overlay.image.imageToItem(cx, cy)); }
            Rectangle {
                id: dot
                objectName: "tracking.dot." + (target.slot + 1)
                x: target.centre.x - width / 2
                y: target.centre.y - height / 2
                width: 10
                height: 10
                radius: 5
                color: target.colour
                border.width: 2
                border.color: Qt.rgba(0, 0, 0, 0.7)
                visible: overlay.liveArea ? target.centre.x < overlay.liveArea.width : true
                Behavior on x { NumberAnimation { duration: 80 } }
                Behavior on y { NumberAnimation { duration: 80 } }
            }
            // The link from the dot to the tile's left side.
            readonly property rect tile: {
                overlay.panel.layoutColumns; overlay.panel.width; overlay.panel.tileWidth; overlay.panel.y;
                const r = overlay.panel.tileRect(index);
                const p = overlay.panel.mapToItem(overlay, r.x, r.y);
                return Qt.rect(p.x, p.y, r.width, r.height);
            }
            readonly property point start: Qt.point(dot.x + dot.width / 2, dot.y + dot.height / 2)
            readonly property point end: Qt.point(tile.x, tile.y + tile.height / 2)
            Rectangle {
                objectName: "tracking.link." + (target.slot + 1)
                readonly property point from: overlay.mapToItem(null, target.start.x, target.start.y)
                readonly property point to: overlay.mapToItem(null, target.end.x, target.end.y)
                readonly property real length: Math.hypot(target.end.x - target.start.x, target.end.y - target.start.y)
                visible: dot.visible && length > 1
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

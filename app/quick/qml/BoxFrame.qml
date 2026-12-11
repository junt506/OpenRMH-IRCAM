// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// A movable, resizable rectangle over the image (ROIs and the dual-palette box): drag the body to move it, any of the
// four corners to resize it from the opposite corner, never below the minimum size. It asks for changes through
// changeRequested(rect) in image pixels; the owner clamps and stores them.
import QtQuick
import IrcamUi

Item {
    id: box
    property ThermalImageItem image
    property rect area                 // image pixels
    property size minimumSize: Qt.size(1, 1)
    property color colour: "white"
    property string title
    property MeasurementModel measurements
    signal grabbed()
    signal changeRequested(rect area)

    readonly property point topLeft: { image.imageRect; return image.imageToItem(area.x, area.y); }
    readonly property point bottomRight: { image.imageRect; return image.imageToItem(area.x + area.width, area.y + area.height); }
    x: topLeft.x
    y: topLeft.y
    width: bottomRight.x - topLeft.x
    height: bottomRight.y - topLeft.y

    function toImage(item, mouse) { const q = item.mapToItem(image, mouse.x, mouse.y); return image.itemToImage(q.x, q.y); }

    Rectangle { anchors.fill: parent; anchors.margins: -1.5; color: "transparent"; border.width: 4; border.color: Qt.rgba(0, 0, 0, 0.55) }
    Rectangle { anchors.fill: parent; color: "transparent"; border.width: 1.5; border.color: box.colour }
    ElementLabel {
        x: Math.min(0, box.image.overlayRight - box.x - width)
        y: -height - 3
        text: box.title
        textColour: box.colour
        measurements: box.measurements
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.SizeAllCursor
        preventStealing: true
        property point grab
        property rect start
        onPressed: (mouse) => { box.grabbed(); grab = box.toImage(this, mouse); start = box.area; }
        onPositionChanged: (mouse) => {
            const p = box.toImage(this, mouse);
            box.changeRequested(Qt.rect(Math.round(start.x + p.x - grab.x), Math.round(start.y + p.y - grab.y), start.width, start.height));
        }
    }

    Repeater {
        model: [{ name: "tl", left: true, top: true }, { name: "tr", left: false, top: true },
                { name: "bl", left: true, top: false }, { name: "br", left: false, top: false }]
        Rectangle {
            id: corner
            required property var modelData
            objectName: box.objectName + ".corner." + modelData.name
            width: 10
            height: 10
            x: (modelData.left ? 0 : box.width) - width / 2
            y: (modelData.top ? 0 : box.height) - height / 2
            color: Qt.rgba(0, 0, 0, 0.55)
            border.width: 1.5
            border.color: box.colour
            MouseArea {
                anchors.fill: parent
                anchors.margins: -4
                cursorShape: corner.modelData.left === corner.modelData.top ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                preventStealing: true
                property point grab
                property rect start
                onPressed: (mouse) => { box.grabbed(); grab = box.toImage(this, mouse); start = box.area; }
                onPositionChanged: (mouse) => {
                    const p = box.toImage(this, mouse);
                    const dx = Math.round(p.x - grab.x), dy = Math.round(p.y - grab.y);
                    const frame = box.image.frameSize;
                    let l = start.x, t = start.y, r = start.x + start.width, b = start.y + start.height;
                    // The dragged corner moves; the opposite one stays, at least the minimum size away.
                    if (corner.modelData.left) l = Math.max(0, Math.min(l + dx, r - box.minimumSize.width));
                    else r = Math.min(frame.width, Math.max(r + dx, l + box.minimumSize.width));
                    if (corner.modelData.top) t = Math.max(0, Math.min(t + dy, b - box.minimumSize.height));
                    else b = Math.min(frame.height, Math.max(b + dy, t + box.minimumSize.height));
                    box.changeRequested(Qt.rect(l, t, r - l, b - t));
                }
            }
        }
    }
}

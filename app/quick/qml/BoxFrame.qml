// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// A movable, resizable rectangle over the image (ROIs and the dual-palette box): drag the body to move it, an edge to
// move that side (RMH_OpenGL_GetSellectedRectangelSizableSide) or a corner to move two sides, never below the minimum
// size. It asks for changes through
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

    // The rectangle with the chosen sides moved by (dx, dy) image pixels: the others stay, the moved ones keep at least
    // the minimum size away and stay on the image.
    function resized(start, dx, dy, left, right, top, bottom) {
        const frame = image.frameSize;
        let l = start.x, t = start.y, r = start.x + start.width, b = start.y + start.height;
        if (left) l = Math.max(0, Math.min(l + dx, r - minimumSize.width));
        if (right) r = Math.min(frame.width, Math.max(r + dx, l + minimumSize.width));
        if (top) t = Math.max(0, Math.min(t + dy, b - minimumSize.height));
        if (bottom) b = Math.min(frame.height, Math.max(b + dy, t + minimumSize.height));
        return Qt.rect(l, t, r - l, b - t);
    }

    Rectangle { anchors.fill: parent; anchors.margins: -1.5; color: "transparent"; border.width: 4; border.color: Qt.rgba(0, 0, 0, 0.55) }
    Rectangle { anchors.fill: parent; color: "transparent"; border.width: 1.5; border.color: box.colour }
    ElementLabel {
        x: Math.min(0, box.image.overlayRight - box.x - width)
        y: box.y - height - 3 < box.image.imageRect.y ? 3 : -height - 3   // inside the top edge at the image's top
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
        model: [{ name: "l", side: "left" }, { name: "r", side: "right" }, { name: "t", side: "top" }, { name: "b", side: "bottom" }]
        Item {
            id: edge
            required property var modelData
            readonly property bool vertical: modelData.side === "left" || modelData.side === "right"
            objectName: box.objectName + ".edge." + modelData.name
            x: vertical ? (modelData.side === "left" ? 0 : box.width) - 4 : 6
            y: vertical ? 6 : (modelData.side === "top" ? 0 : box.height) - 4
            width: vertical ? 8 : Math.max(box.width - 12, 0)
            height: vertical ? Math.max(box.height - 12, 0) : 8
            MouseArea {
                anchors.fill: parent
                cursorShape: edge.vertical ? Qt.SizeHorCursor : Qt.SizeVerCursor
                preventStealing: true
                property point grab
                property rect start
                onPressed: (mouse) => { box.grabbed(); grab = box.toImage(this, mouse); start = box.area; }
                onPositionChanged: (mouse) => {
                    const p = box.toImage(this, mouse);
                    const side = edge.modelData.side;
                    box.changeRequested(box.resized(start, Math.round(p.x - grab.x), Math.round(p.y - grab.y),
                                                    side === "left", side === "right", side === "top", side === "bottom"));
                }
            }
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
                    const m = corner.modelData;
                    box.changeRequested(box.resized(start, Math.round(p.x - grab.x), Math.round(p.y - grab.y), m.left, !m.left, m.top, !m.top));
                }
            }
        }
    }
}

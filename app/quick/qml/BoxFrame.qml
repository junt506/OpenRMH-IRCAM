// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// A movable, resizable rectangle over the image (ROIs and the dual-palette box): drag the body to move it, an edge to
// move that side (RMH_OpenGL_GetSellectedRectangelSizableSide) or a corner to move two sides, never below the minimum
// size. It asks for changes through
// changeRequested(rect, fromHeight, leftMoved, topMoved) in image pixels; the owner clamps and stores them.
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
    // `fromHeight`: the drag set the height (a top or bottom edge, or a mostly vertical corner drag), for boxes that
    // keep their aspect (the zoom box).
    // `leftMoved` / `topMoved`: the image's left or top side was dragged (so its opposite side is the anchor).
    signal changeRequested(rect area, bool fromHeight, bool leftMoved, bool topMoved)

    // Two opposite corners on the view; which is which depends on the rotation.
    readonly property point cornerA: { image.imageRect; return image.imageToItem(area.x, area.y); }
    readonly property point cornerB: { image.imageRect; return image.imageToItem(area.x + area.width, area.y + area.height); }
    x: Math.min(cornerA.x, cornerB.x)
    y: Math.min(cornerA.y, cornerB.y)
    width: Math.abs(cornerB.x - cornerA.x)
    height: Math.abs(cornerB.y - cornerA.y)

    // The image side ("left", "right", "top", "bottom") under a side of the view, for the view's rotation:
    // 90 shows the image's top on the left, its right side on top; 180 swaps opposites; 270 is the inverse of 90.
    function imageSide(viewSide) {
        const order = ["left", "top", "right", "bottom"];  // clockwise
        const i = order.indexOf(viewSide);
        return order[(i + image.rotation / 90) % 4];
    }
    // Resizes by the view sides moved (dx, dy in image pixels).
    function resizedOnView(start, dx, dy, viewSides) {
        const sides = viewSides.map(imageSide);
        return resized(start, dx, dy, sides.includes("left"), sides.includes("right"), sides.includes("top"), sides.includes("bottom"));
    }
    function movesSide(viewSides, imageSideName) { return viewSides.map(imageSide).includes(imageSideName); }
    // Whether a drag of these view sides by (dx, dy) image pixels sets the height.
    function setsHeight(viewSides, dx, dy) {
        const sides = viewSides.map(imageSide);
        const vertical = sides.includes("top") || sides.includes("bottom");
        const horizontal = sides.includes("left") || sides.includes("right");
        return vertical && (!horizontal || Math.abs(dy) > Math.abs(dx));
    }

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
            box.changeRequested(Qt.rect(Math.round(start.x + p.x - grab.x), Math.round(start.y + p.y - grab.y), start.width, start.height), false, false, false);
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
                    const dx = Math.round(p.x - grab.x), dy = Math.round(p.y - grab.y);
                    box.changeRequested(box.resizedOnView(start, dx, dy, [side]), box.setsHeight([side], dx, dy),
                                        box.movesSide([side], "left"), box.movesSide([side], "top"));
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
                    const dx = Math.round(p.x - grab.x), dy = Math.round(p.y - grab.y);
                    const sides = [m.left ? "left" : "right", m.top ? "top" : "bottom"];
                    box.changeRequested(box.resizedOnView(start, dx, dy, sides), box.setsHeight(sides, dx, dy),
                                        box.movesSide(sides, "left"), box.movesSide(sides, "top"));
                }
            }
        }
    }
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// One temperature line (LV-04): drag either end handle to move that end, or the body to move the whole line; its
// hottest and coldest pixels are marked with their Max/Min labels. Grabbing it brings it to the front.
import QtQuick
import IrcamUi

Item {
    id: line
    required property int index
    property MeasurementModel measurements
    property ThermalImageItem image

    readonly property var info: { measurements.revision; return measurements.line(index); }
    readonly property color colour: info.colour !== undefined ? info.colour : "white"
    readonly property point a: { image.imageRect; return image.imageToItem(info.p0.x + 0.5, info.p0.y + 0.5); }
    readonly property point b: { image.imageRect; return image.imageToItem(info.p1.x + 0.5, info.p1.y + 0.5); }
    visible: info.active === true
    z: { measurements.revision; return measurements.order(1).indexOf(index); }

    function toImage(item, mouse) { const q = item.mapToItem(image, mouse.x, mouse.y); return image.itemToImage(q.x, q.y); }

    Item {
        id: body
        objectName: "line." + (line.index + 1)
        width: Math.max(Math.hypot(line.b.x - line.a.x, line.b.y - line.a.y), 1)
        height: 14
        x: (line.a.x + line.b.x) / 2 - width / 2
        y: (line.a.y + line.b.y) / 2 - height / 2
        rotation: Math.atan2(line.b.y - line.a.y, line.b.x - line.a.x) * 180 / Math.PI
        Rectangle { anchors.centerIn: parent; width: parent.width; height: 5; radius: 2; color: Qt.rgba(0, 0, 0, 0.6); antialiasing: true }
        Rectangle { anchors.centerIn: parent; width: parent.width; height: 2; color: line.colour; antialiasing: true }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.SizeAllCursor
            preventStealing: true
            property point grab
            property point s0
            property point s1
            onPressed: (mouse) => {
                line.measurements.checkpoint("move Line " + (line.index + 1));
                line.measurements.bringToFront(1, line.index);
                grab = line.toImage(this, mouse);
                s0 = line.info.p0;
                s1 = line.info.p1;
            }
            onPositionChanged: (mouse) => {
                const p = line.toImage(this, mouse);
                const dx = Math.round(p.x - grab.x), dy = Math.round(p.y - grab.y);
                line.measurements.moveLine(line.index, Qt.point(s0.x + dx, s0.y + dy), Qt.point(s1.x + dx, s1.y + dy));
            }
        }
    }

    Repeater {
        model: 2
        Rectangle {
            id: handle
            required property int index
            objectName: "line." + (line.index + 1) + ".handle." + index
            readonly property point at: index === 0 ? line.a : line.b
            width: 12
            height: 12
            radius: 2
            x: at.x - width / 2
            y: at.y - height / 2
            color: Qt.rgba(0, 0, 0, 0.55)
            border.width: 2
            border.color: line.colour
            MouseArea {
                anchors.fill: parent
                anchors.margins: -4
                cursorShape: Qt.CrossCursor
                preventStealing: true
                property point grab
                property point start
                onPressed: (mouse) => {
                    line.measurements.checkpoint("move Line " + (line.index + 1));
                line.measurements.bringToFront(1, line.index);
                    grab = line.toImage(this, mouse);
                    start = handle.index === 0 ? line.info.p0 : line.info.p1;
                }
                onPositionChanged: (mouse) => {
                    const p = line.toImage(this, mouse);
                    const moved = Qt.point(Math.round(start.x + p.x - grab.x), Math.round(start.y + p.y - grab.y));
                    if (handle.index === 0) line.measurements.moveLine(line.index, moved, line.info.p1);
                    else line.measurements.moveLine(line.index, line.info.p0, moved);
                }
            }
        }
    }

    ExtremeMark {
        objectName: "line." + (line.index + 1) + ".max"
        image: line.image
        pixel: line.info.maxPos !== undefined ? line.info.maxPos : Qt.point(0, 0)
        colour: line.measurements.maxColour
        text: line.info.maxLabel !== undefined ? line.info.maxLabel : ""
        measurements: line.measurements
    }
    ExtremeMark {
        objectName: "line." + (line.index + 1) + ".min"
        image: line.image
        pixel: line.info.minPos !== undefined ? line.info.minPos : Qt.point(0, 0)
        colour: line.measurements.minColour
        text: line.info.minLabel !== undefined ? line.info.minLabel : ""
        measurements: line.measurements
    }
}

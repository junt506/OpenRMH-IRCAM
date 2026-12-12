// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// One movable spot TM<n> (LV-03): a crosshair in the selected or passive colour with its reading. Drag it with the
// left button; grabbing it selects it (the original's selected colour) and brings it to the front (the port's choice).
import QtQuick
import IrcamUi

Item {
    id: spot
    required property int index
    property MeasurementModel measurements
    property ThermalImageItem image

    objectName: "spot." + (index + 1)
    readonly property var info: { measurements.revision; return measurements.spot(index); }
    readonly property color colour: info.colour !== undefined ? info.colour : "white"
    readonly property bool selected: info.selected === true
    readonly property bool distinct: !measurements.classicColours
    readonly property point at: { image.imageRect; return image.imageToItem(info.pos.x + 0.5, info.pos.y + 0.5); }
    visible: info.active === true
    z: { measurements.revision; return measurements.order(0).indexOf(index); }
    width: 30
    height: 30
    x: at.x - width / 2
    y: at.y - height / 2

    // The grabbed spot's highlight ring (with distinct colours, colour no longer marks the selection).
    Rectangle {
        objectName: "spot." + (spot.index + 1) + ".ring"
        anchors.centerIn: parent
        width: 28
        height: 28
        radius: 14
        color: "transparent"
        border.width: 2
        border.color: spot.colour
        visible: spot.selected && spot.distinct
        Rectangle { anchors.fill: parent; anchors.margins: -2; radius: width / 2; color: "transparent"; border.width: 1.5; border.color: Qt.rgba(0, 0, 0, 0.6) }
    }
    CrossMark { anchors.centerIn: parent; colour: spot.colour }
    ElementLabel {
        x: spot.x + spot.width - 4 + width > spot.image.overlayRight ? 4 - width : spot.width - 4
        y: spot.y + spot.height - 6 + height > spot.image.imageRect.y + spot.image.imageRect.height ? 6 - height : spot.height - 6
        text: spot.info.label !== undefined ? spot.info.label : ""
        accent: spot.distinct ? spot.colour : "transparent"
        measurements: spot.measurements
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.SizeAllCursor
        preventStealing: true
        property point grab
        property point start
        function toImage(mouse) { const q = mapToItem(spot.image, mouse.x, mouse.y); return spot.image.itemToImage(q.x, q.y); }
        onPressed: (mouse) => {
            spot.measurements.checkpoint("move TM" + (spot.index + 1));
            spot.measurements.bringToFront(0, spot.index);
            grab = toImage(mouse);
            start = spot.info.pos;
        }
        onPositionChanged: (mouse) => {
            const p = toImage(mouse);
            spot.measurements.moveSpot(spot.index, Qt.point(Math.round(start.x + p.x - grab.x), Math.round(start.y + p.y - grab.y)));
        }
    }
}

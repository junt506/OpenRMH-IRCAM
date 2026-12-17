// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The 3D Surface screen (surface design 2026-12-14): the original's SurfacePlotGUI, docked from the rail
// (SurfacePlotMenuButton) or in its own window (SurfacePlotUndockButton). The mouse as the original: left drag rotates,
// middle drag moves, right drag turns, the wheel brings it nearer or further; a right click without a drag opens the
// menu ("3D Surface Plot:"). Fed while the screen or its window is shown.
import QtQuick
import QtQuick.Controls
import QtQuick.Window
import IrcamUi

Item {
    id: screen
    objectName: "surfaceScreen"
    property SurfaceModel surface
    property CaptureController captures

    Binding {
        target: screen.surface
        property: "active"
        value: screen.visible || popOut.visible
        when: screen.surface !== null
    }

    component LegendText: Text {
        color: Theme.text
        font.family: Theme.numberFont
        font.pixelSize: 12
        style: Text.Outline
        styleColor: "#000000"
    }

    component SurfacePanel: Item {
        id: panel
        property SurfaceModel surface
        property string prefix: "surface."
        readonly property string menuName: prefix === "surface." ? "surfaceMenu." : "surfaceWindowMenu."
        function openMenu() { menu.popup() }
        SurfaceView {
            id: view
            objectName: panel.prefix + "view"
            anchors.fill: parent
            model: panel.surface
        }
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true  // the read-out
            onExited: view.hoverPoint = Qt.point(-1, -1)
            acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
            property point down
            property bool dragged: false
            onPressed: (mouse) => { down = Qt.point(mouse.x, mouse.y); dragged = false; panel.surface.setPanelSize(width, height); panel.surface.press(mouse.button, mouse.x, mouse.y) }
            onPositionChanged: (mouse) => {
                view.hoverPoint = Qt.point(mouse.x, mouse.y);
                if (!pressed) return;
                if (Math.abs(mouse.x - down.x) + Math.abs(mouse.y - down.y) > 3) dragged = true;
                panel.surface.move(mouse.x, mouse.y);
            }
            onReleased: (mouse) => {
                panel.surface.release();
                if (mouse.button === Qt.RightButton && !dragged) menu.popup();  // the ContextMenuStrip
            }
            onWheel: (wheel) => panel.surface.wheel(wheel.angleDelta.y)
        }
        // Max / min markers (2026-12-15): the frame's hottest and coldest pixels, where the surface draws them.
        property int revision: 0  // a new frame or view: place the markers again
        Connections {
            target: panel.surface
            function onUpdated() { panel.revision++ }
        }
        Repeater {
            model: [{name: "max", tag: "MAX", colour: "#ff5a3c"}, {name: "min", tag: "MIN", colour: "#3cb4ff"}]
            delegate: Item {
                id: marker
                required property var modelData
                objectName: panel.prefix + "marker." + modelData.name
                readonly property point pixel: panel.surface ? (modelData.name === "max" ? panel.surface.maxPixel : panel.surface.minPixel)
                                                               : Qt.point(-1, -1)
                readonly property point at: {
                    panel.revision;
                    return panel.surface ? panel.surface.screenPoint(pixel.x, pixel.y, view.width, view.height) : Qt.point(NaN, NaN);
                }
                readonly property string label: {
                    if (!panel.surface) return "";
                    const t = modelData.name === "max" ? panel.surface.frameMax : panel.surface.frameMin;
                    return modelData.tag + " " + t.toFixed(2) + " " + panel.surface.unit;
                }
                // Off the view (the surface reaches past it in perspective): pinned to the nearest edge, with an arrow
                // pointing where it is.
                readonly property bool offView: !(at.x >= 0 && at.y >= 0 && at.x <= view.width && at.y <= view.height)
                readonly property string arrow: {
                    if (!offView) return "";
                    const right = at.x > view.width, left = at.x < 0, up = at.y < 0, down = at.y > view.height;
                    if (up && right) return " \u2197";
                    if (down && right) return " \u2198";
                    if (up && left) return " \u2196";
                    if (down && left) return " \u2199";
                    return right ? " \u2192" : left ? " \u2190" : up ? " \u2191" : " \u2193";
                }
                x: isNaN(at.x) ? 0 : Math.max(10, Math.min(view.width - 10, at.x))
                y: isNaN(at.y) ? 0 : Math.max(26, Math.min(view.height - (offView ? 34 : 10), at.y))  // pinned: above the read-out
                z: 1  // over the legend and the read-out
                width: 0
                height: 0
                visible: panel.surface !== null && panel.surface.showMarkers && pixel.x >= 0 && !isNaN(at.x) && !isNaN(at.y)
                Rectangle {
                    visible: !marker.offView
                    x: -7
                    y: -7
                    width: 14
                    height: 14
                    radius: 7
                    color: "transparent"
                    border.color: marker.modelData.colour
                    border.width: 2
                }
                Rectangle {
                    // To the left of a point near the right edge, so the label stays inside.
                    x: marker.x + 10 + width > view.width ? -10 - width : 10
                    y: -22
                    width: markerText.implicitWidth + 10
                    height: markerText.implicitHeight + 4
                    radius: 3
                    color: Qt.rgba(0, 0, 0, 0.7)
                    border.color: marker.modelData.colour
                    Text {
                        id: markerText
                        anchors.centerIn: parent
                        text: marker.label + marker.arrow
                        color: marker.modelData.colour
                        font.family: Theme.numberFont
                        font.pixelSize: 12
                    }
                }
            }
        }
        // The temperature under the mouse (2026-12-15), for the frame shown.
        Text {
            objectName: panel.prefix + "readout"
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 10
            text: {
                if (!panel.surface) return "";
                panel.surface.shownHigh;  // a new frame: read again
                const p = view.pickedPixel;
                return p.x >= 0 ? panel.surface.readout(p.x, p.y) : "";
            }
            visible: text !== ""
            color: Theme.lime
            font.family: Theme.numberFont
            font.pixelSize: 14
            style: Text.Outline
            styleColor: "#000000"
        }
        // What the heights mean: the temperatures at the top, middle and bottom of the range (held or the frame's).
        Column {
            objectName: panel.prefix + "legend"
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 10
            spacing: 4
            visible: panel.surface !== null && panel.surface.shownHigh > panel.surface.shownLow
            LegendText { text: "HEIGHT"; color: Theme.dim; font.family: Theme.labelFont; font.letterSpacing: 1 }
            LegendText {
                objectName: panel.prefix + "legend.held"
                visible: panel.surface !== null && panel.surface.holdRange
                text: "HELD"
                color: Theme.lime
                font.family: Theme.labelFont
            }
            Row {
                spacing: 6
                Rectangle {
                    width: 6
                    height: 90
                    gradient: Gradient {
                        GradientStop { position: 0; color: Theme.lime }
                        GradientStop { position: 1; color: "#2a2a2a" }
                    }
                }
                Item {
                    width: Math.max(legendHigh.implicitWidth, legendMid.implicitWidth, legendLow.implicitWidth)
                    height: 90
                    LegendText {
                        id: legendHigh
                        objectName: panel.prefix + "legend.high"
                        anchors.top: parent.top
                        anchors.topMargin: -6
                        text: panel.surface ? panel.surface.shownHigh.toFixed(2) + " " + panel.surface.unit : ""
                    }
                    LegendText {
                        id: legendMid
                        anchors.verticalCenter: parent.verticalCenter
                        text: panel.surface ? ((panel.surface.shownHigh + panel.surface.shownLow) / 2).toFixed(2) + " " + panel.surface.unit : ""
                        color: Theme.dim
                    }
                    LegendText {
                        id: legendLow
                        objectName: panel.prefix + "legend.low"
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: -6
                        text: panel.surface ? panel.surface.shownLow.toFixed(2) + " " + panel.surface.unit : ""
                    }
                }
            }
        }
        Menu {
            id: menu
            objectName: panel.prefix === "surface." ? "surfaceMenu" : "surfaceWindowMenu"
            MenuItem { text: "3D Surface Plot:"; enabled: false }
            MenuSeparator {}
            Menu {
                title: "Polygon Mode"
                MenuItem { objectName: panel.menuName + "pointModeToolStripMenuItem"; text: "Point Mode"; font.bold: panel.surface && panel.surface.polygonMode === 0; onTriggered: panel.surface.polygonMode = 0 }
                MenuItem { objectName: panel.menuName + "lineModeToolStripMenuItem"; text: "Line Mode"; font.bold: panel.surface && panel.surface.polygonMode === 1; onTriggered: panel.surface.polygonMode = 1 }
                MenuItem { objectName: panel.menuName + "fillModeToolStripMenuItem"; text: "Fill Mode"; font.bold: panel.surface && panel.surface.polygonMode === 2; onTriggered: panel.surface.polygonMode = 2 }
            }
            MenuItem {
                objectName: panel.menuName + "smoothSurface"
                text: "Smooth Surface"
                checkable: true
                checked: panel.surface ? panel.surface.smooth : true
                onTriggered: {
                    panel.surface.smooth = !panel.surface.smooth;
                    checked = Qt.binding(() => panel.surface ? panel.surface.smooth : true);  // a click toggled it too
                }
            }
            MenuItem {
                objectName: panel.menuName + "steadySurface"
                text: "Steady Surface"
                checkable: true
                checked: panel.surface ? panel.surface.steady : false
                onTriggered: {
                    panel.surface.steady = !panel.surface.steady;
                    checked = Qt.binding(() => panel.surface ? panel.surface.steady : false);  // a click toggled it too
                }
            }
            MenuItem {
                objectName: panel.menuName + "showMarkers"
                text: "Show Max / Min Markers"
                checkable: true
                checked: panel.surface ? panel.surface.showMarkers : true
                onTriggered: {
                    panel.surface.showMarkers = !panel.surface.showMarkers;
                    checked = Qt.binding(() => panel.surface ? panel.surface.showMarkers : true);  // a click toggled it too
                }
            }
            MenuItem {
                objectName: panel.menuName + "holdHeightRange"
                text: "Hold Height Range"
                checkable: true
                checked: panel.surface ? panel.surface.holdRange : false
                onTriggered: {
                    panel.surface.holdRange = !panel.surface.holdRange;
                    checked = Qt.binding(() => panel.surface ? panel.surface.holdRange : false);  // a click toggled it too
                }
            }
            Menu {
                title: "Point Mode Size"
            MenuItem { objectName: panel.menuName + "toolStripMenuItem2"; text: "Size: 1"; font.bold: panel.surface && panel.surface.pointSize === 1; onTriggered: panel.surface.pointSize = 1 }
            MenuItem { objectName: panel.menuName + "toolStripMenuItem3"; text: "Size: 2"; font.bold: panel.surface && panel.surface.pointSize === 2; onTriggered: panel.surface.pointSize = 2 }
            MenuItem { objectName: panel.menuName + "size3ToolStripMenuItem"; text: "Size: 3"; font.bold: panel.surface && panel.surface.pointSize === 3; onTriggered: panel.surface.pointSize = 3 }
            MenuItem { objectName: panel.menuName + "size4ToolStripMenuItem"; text: "Size: 4"; font.bold: panel.surface && panel.surface.pointSize === 4; onTriggered: panel.surface.pointSize = 4 }
            MenuItem { objectName: panel.menuName + "size5ToolStripMenuItem"; text: "Size: 5"; font.bold: panel.surface && panel.surface.pointSize === 5; onTriggered: panel.surface.pointSize = 5 }
            }
            Menu {
                title: "Line Mode Size"
            MenuItem { objectName: panel.menuName + "size1ToolStripMenuItem"; text: "Size: 1"; font.bold: panel.surface && panel.surface.lineSize === 1; onTriggered: panel.surface.lineSize = 1 }
            MenuItem { objectName: panel.menuName + "size2ToolStripMenuItem"; text: "Size: 2"; font.bold: panel.surface && panel.surface.lineSize === 2; onTriggered: panel.surface.lineSize = 2 }
            MenuItem { objectName: panel.menuName + "size3ToolStripMenuItem1"; text: "Size: 3"; font.bold: panel.surface && panel.surface.lineSize === 3; onTriggered: panel.surface.lineSize = 3 }
            MenuItem { objectName: panel.menuName + "size4ToolStripMenuItem1"; text: "Size: 4"; font.bold: panel.surface && panel.surface.lineSize === 4; onTriggered: panel.surface.lineSize = 4 }
            MenuItem { objectName: panel.menuName + "size5ToolStripMenuItem1"; text: "Size: 5"; font.bold: panel.surface && panel.surface.lineSize === 5; onTriggered: panel.surface.lineSize = 5 }
            }
            MenuSeparator {}
            MenuItem { objectName: panel.menuName + "resetToDefaultViewToolStripMenuItem"; text: "Reset To Default View"; onTriggered: panel.surface.reset() }
            MenuSeparator {}
            MenuItem {
                objectName: panel.menuName + "saveSnapshotToolStripMenuItem"
                text: "Save Snapshot"
                // A grab that cannot start (the window not shown) still gives the original's error line.
                onTriggered: if (!view.grabToImage((result) => screen.captures.saveSnapshotImage(result.image))) screen.captures.saveSnapshotImage(undefined)
            }
            MenuItem {
                objectName: panel.menuName + "saveSurfaceStl"
                text: "Save Surface As STL"
                onTriggered: screen.captures.saveSurfaceStl(panel.surface ? panel.surface.stl() : new ArrayBuffer(0))
            }
            MenuSeparator {}
            Menu {
                title: "Surface Z Height Scale"
            MenuItem { objectName: panel.menuName + "toolStripMenuItem8"; text: "-90%"; font.bold: panel.surface && panel.surface.zScaleIndex === 0; onTriggered: panel.surface.zScaleIndex = 0 }
            MenuItem { objectName: panel.menuName + "toolStripMenuItem7"; text: "-80%"; font.bold: panel.surface && panel.surface.zScaleIndex === 1; onTriggered: panel.surface.zScaleIndex = 1 }
            MenuItem { objectName: panel.menuName + "toolStripMenuItem6"; text: "-70%"; font.bold: panel.surface && panel.surface.zScaleIndex === 2; onTriggered: panel.surface.zScaleIndex = 2 }
            MenuItem { objectName: panel.menuName + "toolStripMenuItem4"; text: "-60%"; font.bold: panel.surface && panel.surface.zScaleIndex === 3; onTriggered: panel.surface.zScaleIndex = 3 }
            MenuItem { objectName: panel.menuName + "toolStripMenuItem5"; text: "-50% - Default"; font.bold: panel.surface && panel.surface.zScaleIndex === 4; onTriggered: panel.surface.zScaleIndex = 4 }
            MenuItem { objectName: panel.menuName + "ZDataScaleMenuItem2"; text: "-40%"; font.bold: panel.surface && panel.surface.zScaleIndex === 5; onTriggered: panel.surface.zScaleIndex = 5 }
            MenuItem { objectName: panel.menuName + "ZDataScaleMenuItem3"; text: "-30%"; font.bold: panel.surface && panel.surface.zScaleIndex === 6; onTriggered: panel.surface.zScaleIndex = 6 }
            MenuItem { objectName: panel.menuName + "ZDataScaleMenuItem4"; text: "-20%"; font.bold: panel.surface && panel.surface.zScaleIndex === 7; onTriggered: panel.surface.zScaleIndex = 7 }
            MenuItem { objectName: panel.menuName + "ZDataScaleMenuItem5"; text: "-10%"; font.bold: panel.surface && panel.surface.zScaleIndex === 8; onTriggered: panel.surface.zScaleIndex = 8 }
            MenuItem { objectName: panel.menuName + "ZDataScaleMenuItem6"; text: "-5%"; font.bold: panel.surface && panel.surface.zScaleIndex === 9; onTriggered: panel.surface.zScaleIndex = 9 }
            MenuItem { objectName: panel.menuName + "ZDataScaleMenuItem7"; text: "0%"; font.bold: panel.surface && panel.surface.zScaleIndex === 10; onTriggered: panel.surface.zScaleIndex = 10 }
            MenuItem { objectName: panel.menuName + "xToolStripMenuItem"; text: "+5%"; font.bold: panel.surface && panel.surface.zScaleIndex === 11; onTriggered: panel.surface.zScaleIndex = 11 }
            MenuItem { objectName: panel.menuName + "xToolStripMenuItem1"; text: "+10%"; font.bold: panel.surface && panel.surface.zScaleIndex === 12; onTriggered: panel.surface.zScaleIndex = 12 }
            MenuItem { objectName: panel.menuName + "xToolStripMenuItem2"; text: "+20%"; font.bold: panel.surface && panel.surface.zScaleIndex === 13; onTriggered: panel.surface.zScaleIndex = 13 }
            MenuItem { objectName: panel.menuName + "xToolStripMenuItem3"; text: "+30%"; font.bold: panel.surface && panel.surface.zScaleIndex === 14; onTriggered: panel.surface.zScaleIndex = 14 }
            MenuItem { objectName: panel.menuName + "ZDataScaleMenuItem8"; text: "+40%"; font.bold: panel.surface && panel.surface.zScaleIndex === 15; onTriggered: panel.surface.zScaleIndex = 15 }
            MenuItem { objectName: panel.menuName + "ZDataScaleMenuItem9"; text: "+50%"; font.bold: panel.surface && panel.surface.zScaleIndex === 16; onTriggered: panel.surface.zScaleIndex = 16 }
            MenuItem { objectName: panel.menuName + "toolStripMenuItem9"; text: "+60%"; font.bold: panel.surface && panel.surface.zScaleIndex === 17; onTriggered: panel.surface.zScaleIndex = 17 }
            MenuItem { objectName: panel.menuName + "toolStripMenuItem10"; text: "+70%"; font.bold: panel.surface && panel.surface.zScaleIndex === 18; onTriggered: panel.surface.zScaleIndex = 18 }
            MenuItem { objectName: panel.menuName + "toolStripMenuItem11"; text: "+80%"; font.bold: panel.surface && panel.surface.zScaleIndex === 19; onTriggered: panel.surface.zScaleIndex = 19 }
            MenuItem { objectName: panel.menuName + "toolStripMenuItem12"; text: "+90%"; font.bold: panel.surface && panel.surface.zScaleIndex === 20; onTriggered: panel.surface.zScaleIndex = 20 }
            }
        }
    }

    Row {
        id: header
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: 28
        spacing: 18
        Text {
            text: "3D SURFACE"
            color: Theme.lime
            font.family: Theme.labelFont
            font.pixelSize: 28
            font.weight: Font.Bold
            font.letterSpacing: 2
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: !(screen.surface && screen.surface.holdRange)
            text: "Drag: rotate (left), move (middle), turn (right). Wheel: nearer."
            color: Theme.dim
            font.family: Theme.numberFont
            font.pixelSize: 12
        }
        // Hold Height Range: the low and high it holds, editable.
        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            visible: screen.surface !== null && screen.surface.holdRange
            component RangeLabel: Text {
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.dim
                font.family: Theme.labelFont
                font.pixelSize: 13
                font.letterSpacing: 1
            }
            RangeLabel { text: "HEIGHT LOW" }
            DecimalSpin {
                objectName: "surface.heightLow"
                from: -100000
                to: 300000
                stepSize: 50
                width: 130
                suffix: screen.surface ? " " + screen.surface.unit : ""
                value: screen.surface ? Math.round(screen.surface.heightLow * 100) : 0
                onCommitted: (v) => screen.surface.setHeightRange(v, screen.surface.heightHigh)
            }
            RangeLabel { text: "HIGH" }
            DecimalSpin {
                objectName: "surface.heightHigh"
                from: -100000
                to: 300000
                stepSize: 50
                width: 130
                suffix: screen.surface ? " " + screen.surface.unit : ""
                value: screen.surface ? Math.round(screen.surface.heightHigh * 100) : 0
                onCommitted: (v) => screen.surface.setHeightRange(screen.surface.heightLow, v)
            }
        }
    }
    Row {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 28
        spacing: 10
        Button { objectName: "surface.options"; text: "OPTIONS"; onClicked: panel.openMenu() }
        Button { objectName: "surface.popOut"; text: "POP OUT"; onClicked: { popOut.show(); popOut.raise(); } }
    }
    SurfacePanel {
        id: panel
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        anchors.margins: 18
        surface: screen.surface
        prefix: "surface."
    }
    Window {
        palette: Theme.controls
        id: popOut
        objectName: "surface.window"
        title: "3D Surface Plot"
        width: 900
        height: 620
        color: "#232323"
        SurfacePanel {
            anchors.fill: parent
            surface: screen.surface
            prefix: "surfaceWindow."
        }
    }
}

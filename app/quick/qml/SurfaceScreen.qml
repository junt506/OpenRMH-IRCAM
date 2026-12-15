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
            acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
            property point down
            property bool dragged: false
            onPressed: (mouse) => { down = Qt.point(mouse.x, mouse.y); dragged = false; panel.surface.setPanelSize(width, height); panel.surface.press(mouse.button, mouse.x, mouse.y) }
            onPositionChanged: (mouse) => {
                if (Math.abs(mouse.x - down.x) + Math.abs(mouse.y - down.y) > 3) dragged = true;
                panel.surface.move(mouse.x, mouse.y);
            }
            onReleased: (mouse) => {
                panel.surface.release();
                if (mouse.button === Qt.RightButton && !dragged) menu.popup();  // the ContextMenuStrip
            }
            onWheel: (wheel) => panel.surface.wheel(wheel.angleDelta.y)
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
            text: "Drag: rotate (left), move (middle), turn (right). Wheel: nearer."
            color: Theme.dim
            font.family: Theme.numberFont
            font.pixelSize: 12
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

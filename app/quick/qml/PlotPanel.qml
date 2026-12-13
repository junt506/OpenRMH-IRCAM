// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The original's TempMeasGUI content (plots design 2026-12-13): the 2D plot, its legend (one label per ticked data set
// in its colour, LegendLabel1-10) and its context menu (TempMeasContextMenu). A left click toggles the cursor readout;
// a right click opens the menu. Used by the Plots screen and by its own window, each with its own objectName prefix.
import QtQuick
import QtQuick.Controls
import IrcamUi

Item {
    id: panel
    property PlotModel plots
    property DataLogger logger
    property string prefix: "plots."

    function openMenu() { plotMenu.popup() }

    PlotView {
        id: view
        objectName: panel.prefix + "view"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: legend.top
        anchors.bottomMargin: 4
        model: panel.plots
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPositionChanged: (mouse) => view.pointer = Qt.point(mouse.x, mouse.y)
            onEntered: view.pointerInside = true
            onExited: view.pointerInside = false
            onClicked: (mouse) => {
                if (mouse.button === Qt.RightButton) plotMenu.popup();
                else if (panel.plots) panel.plots.cursorReadout = !panel.plots.cursorReadout;
            }
        }
    }

    Row {
        id: legend
        objectName: panel.prefix + "legend"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        height: 22
        Repeater {
            id: legendLabels
            model: panel.plots ? panel.plots.legend : []
            // 148 px each, as the original's labels, narrower when the sets do not fit (the original's columns
            // shared the window's width).
            Text {
                required property var modelData
                width: Math.min(148, panel.width / Math.max(1, legendLabels.count))
                elide: Text.ElideRight
                height: 22
                text: modelData.name
                color: modelData.color
                font.family: "Arial"
                font.pixelSize: 11
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    // TempMeasContextMenu, with the original's texts. The current choice is shown in bold.
    Menu {
        id: plotMenu
        objectName: panel.prefix + "menu"
        MenuItem { text: "2D Measurement Plot:"; enabled: false }
        MenuSeparator {}
        Menu {
            title: "X-Axis Number Of Ticks"
            MenuItem { objectName: panel.prefix + "xTicks5"; text: "5 Ticks"; font.bold: panel.plots && panel.plots.xTicks === 5; onTriggered: panel.plots.xTicks = 5 }
            MenuItem { objectName: panel.prefix + "xTicks10"; text: "10 Ticks"; font.bold: panel.plots && panel.plots.xTicks === 10; onTriggered: panel.plots.xTicks = 10 }
            MenuItem { objectName: panel.prefix + "xTicks20"; text: "20 Ticks"; font.bold: panel.plots && panel.plots.xTicks === 20; onTriggered: panel.plots.xTicks = 20 }
            MenuItem { objectName: panel.prefix + "xTicks25"; text: "25 Ticks"; font.bold: panel.plots && panel.plots.xTicks === 25; onTriggered: panel.plots.xTicks = 25 }
            MenuItem { objectName: panel.prefix + "xTicks50"; text: "50 Ticks"; font.bold: panel.plots && panel.plots.xTicks === 50; onTriggered: panel.plots.xTicks = 50 }
        }
        Menu {
            title: "Y-Axis Number Of Ticks"
            MenuItem { objectName: panel.prefix + "yTicks5"; text: "5 Ticks"; font.bold: panel.plots && panel.plots.yTicks === 5; onTriggered: panel.plots.yTicks = 5 }
            MenuItem { objectName: panel.prefix + "yTicks10"; text: "10 Ticks"; font.bold: panel.plots && panel.plots.yTicks === 10; onTriggered: panel.plots.yTicks = 10 }
            MenuItem { objectName: panel.prefix + "yTicks15"; text: "15 Ticks"; font.bold: panel.plots && panel.plots.yTicks === 15; onTriggered: panel.plots.yTicks = 15 }
            MenuItem { objectName: panel.prefix + "yTicks20"; text: "20 Ticks"; font.bold: panel.plots && panel.plots.yTicks === 20; onTriggered: panel.plots.yTicks = 20 }
            MenuItem { objectName: panel.prefix + "yTicks25"; text: "25 Ticks"; font.bold: panel.plots && panel.plots.yTicks === 25; onTriggered: panel.plots.yTicks = 25 }
            MenuItem { objectName: panel.prefix + "yTicks30"; text: "30 Ticks"; font.bold: panel.plots && panel.plots.yTicks === 30; onTriggered: panel.plots.yTicks = 30 }
        }
        Menu {
            title: "Show Plot Border Box "
            MenuItem { objectName: panel.prefix + "showBox"; text: "Show Box"; font.bold: panel.plots && panel.plots.showBox; onTriggered: panel.plots.showBox = true }
            MenuItem { objectName: panel.prefix + "hideBox"; text: "HIde Box"; font.bold: panel.plots && !panel.plots.showBox; onTriggered: panel.plots.showBox = false }
        }
        Menu {
            title: "Show Plot Grid"
            MenuItem { objectName: panel.prefix + "showGrid"; text: "Show Grid"; font.bold: panel.plots && panel.plots.showGrid; onTriggered: panel.plots.showGrid = true }
            MenuItem { objectName: panel.prefix + "hideGrid"; text: "Hide Grid"; font.bold: panel.plots && !panel.plots.showGrid; onTriggered: panel.plots.showGrid = false }
        }
        MenuSeparator {}
        MenuItem { objectName: panel.prefix + "clear"; text: "Clear Plot Data"; onTriggered: panel.plots.clear() }
        MenuSeparator {}
        MenuItem { objectName: panel.prefix + "startLogging"; text: "Start Data Logging Session"; onTriggered: panel.logger.start() }
        MenuItem { objectName: panel.prefix + "stopLogging"; text: "Stop Data Logging Session"; onTriggered: panel.logger.stop() }
    }
}

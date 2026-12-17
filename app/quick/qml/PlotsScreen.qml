// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The Plots screen (plots design 2026-12-13): the original's "Temperature Measurements Plot" window (TempMeasGUI),
// docked here from the rail (TempMeasMenuButton), or in its own window (TempMeasUndockButton). The plot is fed while
// either is shown, as the original fed it while its form was docked or undocked; closing the window only hides it.
import QtQuick
import QtQuick.Controls
import QtQuick.Window
import IrcamUi

Item {
    id: screen
    objectName: "plotsScreen"
    property PlotModel plots
    property DataLogger logger

    Binding {
        target: screen.plots
        property: "active"
        value: screen.visible || popOut.visible
        when: screen.plots !== null
    }

    Row {
        id: header
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: 28
        spacing: 18
        Text {
            text: "PLOTS"
            color: Theme.lime
            font.family: Theme.labelFont
            font.pixelSize: 28
            font.weight: Font.Bold
            font.letterSpacing: 2
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Left click: temperature at the pointer.  Right click: options."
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
        Button {
            objectName: "plots.options"
            text: "OPTIONS"
            onClicked: panel.openMenu()
        }
        Button {
            objectName: "plots.popOut"
            text: "POP OUT"
            onClicked: { popOut.show(); popOut.raise(); }
        }
    }

    PlotPanel {
        id: panel
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        anchors.margins: 18
        plots: screen.plots
        logger: screen.logger
        prefix: "plots."
    }

    Window {
        palette: Theme.controls
        id: popOut
        objectName: "plots.window"
        title: "Temperature Measurements Plot"
        width: 1000
        height: 560
        color: "#232323"
        PlotPanel {
            anchors.fill: parent
            anchors.margins: 10
            plots: screen.plots
            logger: screen.logger
            prefix: "plotsWindow."
        }
    }
}

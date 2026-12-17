// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The Emissivity screen (camera-config design 2026-12-13): the original's "Emissivity Material Loop-Up Table"
// (EmissivityTableGUI), docked from the rail (EmissivityMenuButton) or in its own window (EmissivityUndockButton).
// A double click (or Enter) on a row loads its emissivity into the camera configuration and applies it
// (RMH_ThermalViewer_LoadEmissivisyTableValueToThermalCamera). The search field is new: the table has 77 rows.
import QtQuick
import QtQuick.Controls
import QtQuick.Window
import IrcamUi

Item {
    id: screen
    objectName: "emissivityScreen"
    property CameraConfigModel cameraConfig

    component Table: Item {
        id: tableRoot
        property string prefix: "emissivity."
        property alias count: list.count
        property string lastLoaded: ""
        function load(row) {
            const m = list.model[row];
            if (!m) return;
            screen.cameraConfig.loadMaterial(m.index);
            lastLoaded = m.name;
        }
        Text {
            id: hint
            anchors.top: parent.top
            text: "Double Click On A Emissivity Value, Material Or Type, To Load The Selected Value To The Camera."
            color: Theme.text
            font.family: Theme.numberFont
            font.pixelSize: 12
        }
        TextField {
            id: search
            objectName: tableRoot.prefix + "search"
            anchors.top: hint.bottom
            anchors.topMargin: 8
            width: 320
            placeholderText: "Search materials"
            font.family: Theme.numberFont
            font.pixelSize: 12
        }
        Row {
            id: header
            anchors.top: search.bottom
            anchors.topMargin: 10
            Text { width: 420; text: "Type Of Material:"; color: Theme.lime; font.family: Theme.labelFont; font.pixelSize: 16 }
            Text { width: 160; text: "Emissivity Value:"; color: Theme.lime; font.family: Theme.labelFont; font.pixelSize: 16 }
        }
        ListView {
            id: list
            objectName: tableRoot.prefix + "table"
            property alias count: list.count
            property alias lastLoaded: tableRoot.lastLoaded
            function load(row) { tableRoot.load(row) }
            anchors.top: header.bottom
            anchors.topMargin: 4
            anchors.bottom: parent.bottom
            width: 600
            clip: true
            focus: true
            keyNavigationEnabled: true
            ScrollBar.vertical: ScrollBar {}
            model: {
                const all = screen.cameraConfig ? screen.cameraConfig.materials : [];
                const q = search.text.trim().toLowerCase();
                const out = [];
                for (let i = 0; i < all.length; i++)
                    if (q.length === 0 || all[i].name.toLowerCase().indexOf(q) >= 0)
                        out.push({index: i, name: all[i].name, value: all[i].value});
                return out;
            }
            Keys.onReturnPressed: tableRoot.load(currentIndex)
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: list.width
                height: 24
                color: ListView.isCurrentItem ? "#3a3a3a" : (index % 2 ? "#262626" : "#202020")  // the grid's (32,32,32)
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    Text { width: 420; text: modelData.name; color: "white"; font.family: Theme.numberFont; font.pixelSize: 12; elide: Text.ElideRight }
                    Text { width: 160; text: Number(modelData.value).toFixed(2); color: "white"; font.family: Theme.numberFont; font.pixelSize: 12 }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: list.currentIndex = index
                    onDoubleClicked: tableRoot.load(index)
                }
            }
        }
    }

    Row {
        id: title
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: 28
        spacing: 18
        Text {
            text: "EMISSIVITY"
            color: Theme.lime
            font.family: Theme.labelFont
            font.pixelSize: 28
            font.weight: Font.Bold
            font.letterSpacing: 2
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: screen.cameraConfig ? "Current: " + Number(screen.cameraConfig.emissivity).toFixed(2) : ""
            color: Theme.dim
            font.family: Theme.numberFont
            font.pixelSize: 12
        }
    }
    Button {
        objectName: "emissivity.popOut"
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 28
        text: "POP OUT"
        onClicked: { popOut.show(); popOut.raise(); }
    }
    Table {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: title.bottom
        anchors.bottom: parent.bottom
        anchors.margins: 28
        prefix: "emissivity."
    }

    Window {
        palette: Theme.controls
        id: popOut
        objectName: "emissivity.window"
        title: "Emissivity Material Loop-Up Table"
        width: 660
        height: 620
        color: "#232323"
        Table {
            anchors.fill: parent
            anchors.margins: 14
            prefix: "emissivityWindow."
        }
    }
}

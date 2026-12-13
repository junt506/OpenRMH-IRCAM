// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The Captures screen (playback design 2026-12-13): what the app saved in the snapshot and recording folders, newest
// first. A RAW snapshot or recording opens for analysis in the live view (a recording with the playback bar); any
// file opens in the desktop's app, or in its folder.
import QtQuick
import QtQuick.Controls
import IrcamUi

Item {
    id: screen
    objectName: "capturesScreen"
    property CapturesModel files
    property CaptureController captures
    property SourceCatalog sources
    property LiveSession session
    property StatusLog statusLog
    signal liveRequested()

    onVisibleChanged: if (visible && files) files.refresh()

    // A RAW file: open it as the source, then show it live (as Open RAW + Connect); anything else: the desktop's app.
    function openRow(row) {
        const f = files.get(row);
        if (!f.path) return;
        if (f.raw) {
            if (sources.openFile(f.path, session, statusLog)) liveRequested();
        } else {
            files.openExternally(f.path);
        }
    }

    readonly property var kindNames: ({snapshot: "SNAPSHOT", rawSnapshot: "RAW SNAPSHOT", recording: "VIDEO",
                                       rawRecording: "RAW RECORDING", temperatures: "TEMPERATURES"})

    Column {
        anchors.fill: parent
        anchors.margins: 28
        spacing: 12
        Text {
            text: "CAPTURES"
            color: Theme.lime
            font.family: Theme.labelFont
            font.pixelSize: 28
            font.weight: Font.Bold
            font.letterSpacing: 2
        }
        Text {
            text: screen.captures ? "Snapshots: " + screen.captures.snapshotFolder + "      Recordings: " + screen.captures.recordingFolder : ""
            color: Theme.dim
            font.family: Theme.numberFont
            font.pixelSize: 12
        }
        Text {
            visible: screen.files !== null && screen.files.count === 0
            text: "Nothing saved yet. Press S for a snapshot, or use the recording tool."
            color: Theme.text
            font.family: Theme.numberFont
            font.pixelSize: 13
        }
        ListView {
            objectName: "captures.list"
            width: parent.width
            height: parent.height - y
            clip: true
            spacing: 4
            model: screen.files
            delegate: Rectangle {
                id: row
                required property int index
                required property string name
                required property string path
                required property string kind
                required property bool raw
                required property string size
                required property string modified
                width: ListView.view.width
                height: 40
                radius: 6
                color: hover.hovered ? Theme.line : Theme.panel
                HoverHandler { id: hover }
                Row {
                    anchors.left: parent.left
                    anchors.leftMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 14
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 130
                        height: 22
                        radius: 4
                        color: row.raw ? Theme.lime : Theme.charcoal
                        border.color: Theme.lime
                        Text {
                            anchors.centerIn: parent
                            text: screen.kindNames[row.kind] || row.kind
                            color: row.raw ? Theme.charcoal : Theme.lime
                            font.family: Theme.labelFont
                            font.pixelSize: 12
                            font.letterSpacing: 1
                        }
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 420
                        elide: Text.ElideMiddle
                        text: row.name
                        color: Theme.text
                        font.family: Theme.numberFont
                        font.pixelSize: 13
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 170
                        text: row.modified
                        color: Theme.dim
                        font.family: Theme.numberFont
                        font.pixelSize: 12
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 90
                        text: row.size
                        color: Theme.dim
                        font.family: Theme.numberFont
                        font.pixelSize: 12
                    }
                }
                Row {
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    Button {
                        objectName: "captures.open." + row.index
                        text: row.raw ? "ANALYSE" : "OPEN"
                        font.family: Theme.labelFont
                        font.pixelSize: 12
                        onClicked: screen.openRow(row.index)
                    }
                    Button {
                        text: "FOLDER"
                        font.family: Theme.labelFont
                        font.pixelSize: 12
                        onClicked: screen.files.showInFolder(row.path)
                    }
                }
                TapHandler { onDoubleTapped: screen.openRow(row.index) }
            }
        }
    }
}

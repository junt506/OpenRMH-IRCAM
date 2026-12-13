// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The original's Video Playback Controls (VideoPlayBackTools) for a RAW recording, along the bottom of the live view
// (playback design 2026-12-13): step back, Play / Stop, step forward, the frame slider, the frame and the elapsed /
// remaining time, the ⓘ information labels, and "Keep on top" (the original's Top most: otherwise the bar fades after
// three seconds without the mouse while playing).
import QtQuick
import QtQuick.Controls
import IrcamUi

Rectangle {
    id: bar
    objectName: "playbackBar"
    property PlaybackModel playback
    visible: playback !== null && playback.active
    height: 44
    radius: 10
    color: Qt.rgba(0.078, 0.082, 0.075, 0.88)
    border.color: Theme.line
    // Faded while playing and untouched (never while paused, or kept on top).
    property bool awake: true
    property bool showInfo: false
    opacity: awake || !playback || !playback.playing || playback.keepShown ? 1.0 : 0.15
    Behavior on opacity { NumberAnimation { duration: 250 } }
    Timer { id: sleep; interval: 3000; onTriggered: if (!hover.hovered) bar.awake = false }  // never under the cursor
    HoverHandler { id: hover; onHoveredChanged: { bar.awake = true; if (!hovered) sleep.restart(); else sleep.stop(); } }
    onVisibleChanged: if (visible) { awake = true; sleep.restart(); }

    component BarButton: Button {
        height: 30
        font.family: Theme.labelFont
        font.pixelSize: 13
        font.letterSpacing: 1
        palette.button: checked ? Theme.lime : Theme.panel
        palette.buttonText: checked ? Theme.charcoal : Theme.text
    }
    component BarText: Text {
        anchors.verticalCenter: parent.verticalCenter
        color: Theme.text
        font.family: Theme.numberFont
        font.pixelSize: 11
    }

    Row {
        id: controls
        anchors.left: parent.left
        anchors.leftMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        spacing: 4
        BarButton {
            objectName: "playback.backward"
            text: "◀|"
            width: 36
            onClicked: bar.playback.stepBackward()
        }
        BarButton {
            objectName: "playback.playStop"
            text: bar.playback && bar.playback.playing ? "STOP" : "PLAY"
            width: 64
            checked: bar.playback !== null && bar.playback.playing
            checkable: false
            onClicked: bar.playback.playStop()
        }
        BarButton {
            objectName: "playback.forward"
            text: "|▶"
            width: 36
            onClicked: bar.playback.stepForward()
        }
    }
    Slider {
        id: slider
        objectName: "playback.slider"
        anchors.left: controls.right
        anchors.leftMargin: 10
        anchors.right: times.left
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        from: 0
        to: bar.playback ? Math.max(0, bar.playback.frameCount - 1) : 0
        stepSize: 1
        snapMode: Slider.SnapAlways
        // Follows the playback, except while the mouse holds it (frames arriving must not pull it away).
        Binding on value {
            when: !slider.pressed
            value: bar.playback ? bar.playback.position : 0
            restoreMode: Binding.RestoreNone
        }
        onMoved: bar.playback.seek(Math.round(value))
    }
    Row {
        id: times
        anchors.right: extras.left
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10
        BarText {
            objectName: "playback.frame"
            text: bar.playback ? bar.playback.position + " / " + bar.playback.frameCount + " Frames" : ""
        }
        BarText {
            objectName: "playback.elapsed"
            text: bar.playback ? bar.playback.elapsedText : ""
        }
        BarText {
            objectName: "playback.remaining"
            text: bar.playback ? "-" + bar.playback.remainingText : ""
            opacity: 0.7
        }
    }
    Row {
        id: extras
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        spacing: 4
        BarButton {
            objectName: "playback.keepShown"
            text: "PIN"
            width: 44
            checked: bar.playback !== null && bar.playback.keepShown
            ToolTip.visible: hovered
            ToolTip.text: "Keep on top: the bar stays shown while playing"
            onClicked: bar.playback.keepShown = !bar.playback.keepShown
        }
        BarButton {
            objectName: "playback.info"
            text: "ⓘ"
            width: 36
            checked: bar.showInfo
            onClicked: bar.showInfo = !bar.showInfo
        }
    }
    // The original's information labels, above the bar.
    Rectangle {
        objectName: "playback.infoPanel"
        visible: bar.showInfo
        anchors.right: parent.right
        anchors.bottom: parent.top
        anchors.bottomMargin: 6
        width: infoColumn.implicitWidth + 24
        height: infoColumn.implicitHeight + 16
        radius: 8
        color: Qt.rgba(0.078, 0.082, 0.075, 0.92)
        border.color: Theme.line
        Column {
            id: infoColumn
            x: 12
            y: 8
            spacing: 2
            Repeater {
                model: [["Duration", "duration"], ["Frames", "frames"], ["Frame rate", "frameRate"], ["Frame width", "frameWidth"],
                        ["Frame height", "frameHeight"], ["Temperature correction", "correction"], ["Ambient temperature", "ambient"],
                        ["Reflected temperature", "reflected"], ["Humidity", "humidity"], ["Emissivity", "emissivity"],
                        ["Distance", "distance"]]
                Text {
                    required property var modelData
                    text: modelData[0] + ": " + (bar.playback ? bar.playback.info[modelData[1]] || "" : "")
                    color: Theme.text
                    font.family: Theme.numberFont
                    font.pixelSize: 11
                }
            }
        }
    }
}

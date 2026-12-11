// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The live screen: the image is the screen (A1 Viewfinder); overlays sit on top of it.
import QtQuick
import IrcamUi

Item {
    id: viewfinder
    property LiveSession session
    property StatusLog statusLog
    property TrackerModel trackers
    property alias image: image

    ThermalImageItem {
        id: image
        objectName: "thermalImage"
        anchors.fill: parent
        session: viewfinder.session
    }

    // Trackers glide at the display rate.
    FrameAnimation {
        running: viewfinder.trackers !== null
        onTriggered: viewfinder.trackers.advance(frameTime)
    }
    TrackerCrosshair { objectName: "tracker.maximum"; tracker: viewfinder.trackers.maximum; image: image }
    TrackerCrosshair { objectName: "tracker.minimum"; tracker: viewfinder.trackers.minimum; image: image }
    TrackerCrosshair { objectName: "tracker.centre"; tracker: viewfinder.trackers.centre; image: image }

    Brackets { anchors.fill: parent }

    TemperatureTape {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.rightMargin: 30
        anchors.topMargin: 46
        anchors.bottomMargin: 46
        session: viewfinder.session
    }

    // Camera · port · rate · lost, top centre on its own dark pill (clear of the rail, the tape and the labels).
    Rectangle {
        id: statusPill
        objectName: "statusPill"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 14
        width: Math.min(statusLine.implicitWidth + 28, parent.width / 2 - 20)
        height: statusLine.implicitHeight + 12
        radius: height / 2
        color: Qt.rgba(0.078, 0.082, 0.075, 0.82)
        border.color: Theme.line
        StatusLine {
            id: statusLine
            anchors.centerIn: parent
            width: parent.width - 28
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideMiddle
            session: viewfinder.session
        }
    }

    Toasts {
        anchors.fill: parent
        statusLog: viewfinder.statusLog
    }
}

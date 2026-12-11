// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
import QtQuick
import QtQuick.Window
import IrcamUi

Window {
    id: root
    required property LiveSession session
    required property StatusLog statusLog
    required property SourceCatalog sources
    required property ToolController tools
    required property TrackerModel trackers

    width: 1280
    height: 800
    color: Theme.charcoal
    title: qsTr("IRCAM Thermal Viewer")

    Viewfinder {
        anchors.fill: parent
        session: root.session
        statusLog: root.statusLog
        trackers: root.trackers
    }
}

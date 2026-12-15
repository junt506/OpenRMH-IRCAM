// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// Camera access (Phase 8, handover §12: the first-run permission check): the camera was found but Linux did not let
// this user open it. FIX CAMERA ACCESS installs the camera rule (it asks for the password); with the rule already
// installed, the camera only needs plugging in again.
import QtQuick
import QtQuick.Controls
import IrcamUi

Dialog {
    id: notice
    objectName: "cameraAccessNotice"
    property CameraAccess access
    readonly property string detail: access ? access.detail : ""
    title: "Camera Access"
    modal: true
    anchors.centerIn: parent
    closePolicy: Popup.NoAutoClose
    visible: access !== null && access.needed
    Column {
        spacing: 12
        width: 460
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            color: Theme.text
            font.family: Theme.numberFont
            font.pixelSize: 13
            text: notice.access && notice.access.ruleInstalled
                  ? "The thermal camera was found, but this user may not open it yet. The camera rule is installed: "
                    + "unplug the camera, plug it in again and press Connect."
                  : "The thermal camera was found, but this user may not open it. Fixing it installs the camera rule "
                    + "(once; it asks for your password). Then unplug the camera, plug it in again and press Connect."
        }
        Text {
            width: parent.width
            wrapMode: Text.WrapAnywhere
            color: Theme.dim
            font.family: Theme.numberFont
            font.pixelSize: 11
            text: notice.detail
        }
        Row {
            spacing: 10
            Button {
                objectName: "cameraAccessNotice.fix"
                visible: Qt.platform.os === "linux" && notice.access !== null && !notice.access.ruleInstalled
                enabled: !notice.access.busy
                text: notice.access.busy ? "WAITING FOR THE PASSWORD…" : "FIX CAMERA ACCESS"
                onClicked: notice.access.fix()
            }
            Button {
                objectName: "cameraAccessNotice.close"
                text: "CLOSE"
                onClicked: notice.access.dismiss()
            }
        }
    }
}

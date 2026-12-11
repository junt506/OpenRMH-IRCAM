// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// Camera · USB port · frame rate · lost frames, along the top of the viewfinder.
import QtQuick
import IrcamUi

Text {
    id: line
    objectName: "statusLine"
    property LiveSession session
    text: session ? session.statusText : "NO CAMERA"
    color: Theme.text
    font.family: Theme.numberFont
    font.pixelSize: 12
    font.letterSpacing: 1.2
    opacity: session && session.open ? 0.95 : 0.6
    Behavior on opacity { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
}

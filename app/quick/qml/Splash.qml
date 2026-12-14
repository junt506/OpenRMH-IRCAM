// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The original's SplashScreen: the author's picture, borderless and centred, for 3 s at start (SplashTimer).
import QtQuick
import QtQuick.Window

Window {
    id: splash
    objectName: "splash"
    flags: Qt.SplashScreen | Qt.FramelessWindowHint
    width: Math.min(1400, Screen.width * 0.8)
    height: width * 800 / 1400
    x: (Screen.width - width) / 2
    y: (Screen.height - height) / 2
    color: "black"
    visible: true
    Image {
        anchors.fill: parent
        source: "qrc:/images/splash.png"
        fillMode: Image.PreserveAspectFit
    }
    Timer { interval: 3000; running: true; onTriggered: splash.close() }
}

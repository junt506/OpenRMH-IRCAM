// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// Status messages (the legacy status box) as short toasts at the bottom, in the legacy colours. At most 4 are shown;
// each stays 4 s. The full history stays in StatusLog (Settings screen).
import QtQuick
import IrcamUi

Item {
    id: toasts
    objectName: "toasts"
    property StatusLog statusLog
    readonly property int maxShown: 4
    readonly property int lifetimeMs: 4000
    property var texts: []
    property var colours: []

    function sync() {
        const t = [], c = [];
        for (let i = 0; i < model.count; i++) { t.push(model.get(i).message); c.push(model.get(i).colour); }
        texts = t;
        colours = c;
    }

    ListModel { id: model }

    Connections {
        target: toasts.statusLog
        function onLineWritten(text, type) {
            // ListModel cannot hold a color value: keep its name ("#ffffff").
            model.append({ message: text, colour: String(toasts.statusLog.colourOf(type)), born: Date.now() });
            while (model.count > toasts.maxShown) model.remove(0);
            toasts.sync();
        }
    }

    Timer {
        interval: 250
        repeat: true
        running: model.count > 0
        onTriggered: {
            const now = Date.now();
            let changed = false;
            while (model.count > 0 && now - model.get(0).born > toasts.lifetimeMs) { model.remove(0); changed = true; }
            if (changed) toasts.sync();
        }
    }

    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 28
        spacing: 6
        Repeater {
            model: model
            delegate: Rectangle {
                id: toast
                required property string message
                required property color colour
                width: label.implicitWidth + 28
                height: label.implicitHeight + 14
                radius: 2
                color: Qt.rgba(0.08, 0.08, 0.075, 0.88)
                border.color: Qt.rgba(colour.r, colour.g, colour.b, 0.55)
                anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
                Rectangle { width: 3; height: parent.height; color: toast.colour }
                Text {
                    id: label
                    anchors.centerIn: parent
                    text: toast.message
                    color: toast.colour
                    font.family: Theme.numberFont
                    font.pixelSize: 12
                }
                // Springs in from below (<= 300 ms).
                transform: Translate { id: shift; y: 18 }
                opacity: 0
                Component.onCompleted: { enter.start(); }
                ParallelAnimation {
                    id: enter
                    SpringAnimation { target: shift; property: "y"; to: 0; spring: 6; damping: 0.42; epsilon: 0.5 }
                    NumberAnimation { target: toast; property: "opacity"; to: 1; duration: Theme.fast; easing.type: Easing.OutCubic }
                }
            }
        }
    }
}

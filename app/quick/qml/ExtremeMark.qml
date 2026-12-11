// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The hottest or coldest pixel of a line or ROI: a small cross in the Max/Min colour and its label.
import QtQuick
import IrcamUi

Item {
    id: extreme
    property ThermalImageItem image
    property point pixel            // image pixels
    property color colour: "red"
    property string text
    property bool labelBackground: true
    readonly property point at: { image.imageRect; return image.imageToItem(pixel.x + 0.5, pixel.y + 0.5); }
    visible: text.length > 0
    x: at.x
    y: at.y
    CrossMark { x: -width / 2; y: -height / 2; colour: extreme.colour; arm: 12 }
    ElementLabel {
        x: 9
        y: -height - 3
        text: extreme.text
        labelBackground: extreme.labelBackground
    }
}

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
    property MeasurementModel measurements
    readonly property point at: { image.imageRect; return image.imageToItem(pixel.x + 0.5, pixel.y + 0.5); }
    visible: text.length > 0
    x: at.x
    y: at.y
    CrossMark { x: -width / 2; y: -height / 2; colour: extreme.colour; arm: 12 }
    ElementLabel {
        x: extreme.x + 9 + width > extreme.image.overlayRight ? -width - 9 : 9
        y: extreme.y - height - 3 < extreme.image.imageRect.y ? 3 : -height - 3   // below the mark at the image's top
        text: extreme.text
        measurements: extreme.measurements
    }
}

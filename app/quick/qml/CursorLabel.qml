// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The mouse-cursor temperature (LV-06): "Temp: …" beside the pointer while the cursor tool is on.
import QtQuick
import IrcamUi

ElementLabel {
    id: cursor
    property MeasurementModel measurements
    property ThermalImageItem image
    objectName: "cursorLabel"
    readonly property point at: { image.imageRect; return image.imageToItem(measurements.cursorPos.x + 0.5, measurements.cursorPos.y + 0.5); }
    text: measurements.cursorLabel
    labelBackground: measurements.labelBackground
    visible: measurements.cursorEnabled && text.length > 0
    // Beside the pointer, flipped to stay on the image near the right and bottom edges.
    x: at.x + 14 + width > image.width ? at.x - width - 10 : at.x + 14
    y: at.y + 16 + height > image.height ? at.y - height - 10 : at.y + 16
}

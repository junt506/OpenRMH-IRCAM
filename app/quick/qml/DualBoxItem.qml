// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The dual-palette box (LV-07): the area drawn with the second palette. Moves and resizes like an ROI, no readings.
import QtQuick
import IrcamUi

BoxFrame {
    id: dual
    property LiveSession session
    property MeasurementModel measurements
    objectName: "dualBox"
    visible: session !== null && session.dualPaletteEnabled
    area: session ? session.dualBox : Qt.rect(0, 0, 0, 0)
    minimumSize: { measurements.revision; return measurements.minimumRoiSize(); }
    colour: Theme.lime
    title: "Palette"
    labelBackground: measurements.labelBackground
    onChangeRequested: (area) => { dual.session.dualBox = area; }
}

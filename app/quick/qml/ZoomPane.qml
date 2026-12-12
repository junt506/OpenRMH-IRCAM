// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The split view's zoom window (RMH_LiveView_ZoomWindow): the zoom box's region of the same palette-mapped frame,
// interpolated (GL_LINEAR), at the live view's rotation and fixed-aspect setting, on the (0.1, 0.1, 0.1) background.
// The region's hottest and coldest pixels are marked, which the original computed but never drew (ADR-018).
import QtQuick
import IrcamUi

Item {
    id: pane
    property LiveSession session
    property MeasurementModel measurements
    clip: true

    ThermalImageItem {
        id: zoomImage
        objectName: "zoomImage"
        anchors.fill: parent
        session: pane.session
        sourceRect: pane.session ? pane.session.zoomBox : Qt.rect(0, 0, 0, 0)
        forceLinear: true
    }
    ExtremeMark {
        objectName: "zoom.max"
        image: zoomImage
        measurements: pane.measurements
        pixel: pane.measurements && pane.measurements.zoom.maxPos !== undefined ? pane.measurements.zoom.maxPos : Qt.point(0, 0)
        colour: pane.measurements ? pane.measurements.maxColour : "red"
        text: pane.measurements && pane.measurements.zoom.maxLabel !== undefined ? pane.measurements.zoom.maxLabel : ""
    }
    ExtremeMark {
        objectName: "zoom.min"
        image: zoomImage
        measurements: pane.measurements
        pixel: pane.measurements && pane.measurements.zoom.minPos !== undefined ? pane.measurements.zoom.minPos : Qt.point(0, 0)
        colour: pane.measurements ? pane.measurements.minColour : "blue"
        text: pane.measurements && pane.measurements.zoom.minLabel !== undefined ? pane.measurements.zoom.minLabel : ""
    }
}

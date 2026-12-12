// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// One region of interest "ROI <n>" (LV-05): move and resize it like the original, with its hottest and coldest
// pixels marked by their Max/Min labels. Grabbing it brings it to the front.
import QtQuick
import IrcamUi

Item {
    id: roi
    required property int index
    property MeasurementModel measurements
    property ThermalImageItem image

    readonly property var info: { measurements.revision; return measurements.roi(index); }
    visible: info.active === true
    z: { measurements.revision; return measurements.order(2).indexOf(index); }

    BoxFrame {
        objectName: "roi." + (roi.index + 1)
        image: roi.image
        area: roi.info.rect !== undefined ? roi.info.rect : Qt.rect(0, 0, 0, 0)
        minimumSize: { roi.measurements.revision; return roi.measurements.minimumRoiSize(); }
        colour: roi.info.colour !== undefined ? roi.info.colour : "white"
        title: roi.info.title !== undefined ? roi.info.title : ""
        measurements: roi.measurements
        onGrabbed: {
            roi.measurements.checkpoint("change ROI " + (roi.index + 1));
            roi.measurements.bringToFront(2, roi.index);
        }
        onChangeRequested: (area) => roi.measurements.setRoi(roi.index, area)
    }
    ExtremeMark {
        objectName: "roi." + (roi.index + 1) + ".max"
        image: roi.image
        pixel: roi.info.maxPos !== undefined ? roi.info.maxPos : Qt.point(0, 0)
        colour: roi.measurements.maxColour
        text: roi.info.maxLabel !== undefined ? roi.info.maxLabel : ""
        measurements: roi.measurements
    }
    ExtremeMark {
        objectName: "roi." + (roi.index + 1) + ".min"
        image: roi.image
        pixel: roi.info.minPos !== undefined ? roi.info.minPos : Qt.point(0, 0)
        colour: roi.measurements.minColour
        text: roi.info.minLabel !== undefined ? roi.info.minLabel : ""
        measurements: roi.measurements
    }
}

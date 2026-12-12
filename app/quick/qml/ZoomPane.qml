// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The split view's zoom window (RMH_LiveView_ZoomWindow): the zoom box's region of the same palette-mapped frame,
// interpolated (GL_LINEAR), at the live view's rotation and fixed-aspect setting, on the (0.1, 0.1, 0.1) background.
// The region's hottest and coldest pixels are marked, which the original computed but never drew (ADR-018), with
// the main trackers' motion; right-click "Show Max/Min" hides them.
import QtQuick
import QtQuick.Controls
import IrcamUi

Item {
    id: pane
    property LiveSession session
    property MeasurementModel measurements
    property TrackerModel trackers
    clip: true

    ThermalImageItem {
        id: zoomImage
        objectName: "zoomImage"
        anchors.fill: parent
        session: pane.session
        sourceRect: pane.session ? pane.session.zoomBox : Qt.rect(0, 0, 0, 0)
        forceLinear: true
    }
    // The region's Max and Min, gliding like the main trackers (design 2026-12-12 Part A); right-click to hide them.
    TrackerCrosshair {
        objectName: "zoom.max"
        tracker: pane.trackers.zoomMaximum
        image: zoomImage
        colour: pane.measurements ? pane.measurements.maxColour : tracker.colour
        labelBackground: pane.measurements ? pane.measurements.labelBackground : true
        labelColour: pane.measurements ? pane.measurements.labelColour : "white"
        labelBackgroundColour: pane.measurements ? pane.measurements.labelBackgroundColour : Qt.rgba(35 / 255, 35 / 255, 35 / 255, 1)
    }
    TrackerCrosshair {
        objectName: "zoom.min"
        tracker: pane.trackers.zoomMinimum
        image: zoomImage
        colour: pane.measurements ? pane.measurements.minColour : tracker.colour
        labelBackground: pane.measurements ? pane.measurements.labelBackground : true
        labelColour: pane.measurements ? pane.measurements.labelColour : "white"
        labelBackgroundColour: pane.measurements ? pane.measurements.labelBackgroundColour : Qt.rgba(35 / 255, 35 / 255, 35 / 255, 1)
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.RightButton
        onClicked: zoomMenu.popup()
    }
    Menu {
        id: zoomMenu
        objectName: "zoomMenu"
        palette.window: Theme.panel
        palette.base: Theme.panel
        palette.windowText: Theme.text
        palette.text: Theme.text
        palette.buttonText: Theme.text
        palette.highlight: Theme.lime
        palette.highlightedText: Theme.charcoal
        font.family: Theme.numberFont
        font.pixelSize: 12
        MenuItem {
            objectName: "menu.zoomShowMarks"
            text: "Show Max/Min"
            checkable: true
            checked: pane.trackers ? pane.trackers.zoomMarks : true
            onTriggered: {
                pane.trackers.zoomMarks = !pane.trackers.zoomMarks;
                checked = Qt.binding(() => pane.trackers.zoomMarks);  // a click toggles `checked` itself: follow the setting
            }
        }
    }
}

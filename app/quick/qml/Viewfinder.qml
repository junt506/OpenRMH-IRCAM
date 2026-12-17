// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The live screen: the image is the screen (A1 Viewfinder); overlays sit on top of it.
import QtQuick
import IrcamUi

Item {
    id: viewfinder
    property LiveSession session
    property StatusLog statusLog
    property TrackerModel trackers
    property MeasurementModel measurements
    property TrackingModel tracking
    property CaptureController captures
    property PlaybackModel playback
    property AlarmsModel alarms
    property DataLogger logger
    property ViewOptions viewOptions
    property HistogramModel histogram
    property alias image: image

    // The split view (LiveViewSplitContainer): the live view, and the zoom window beside it while split view is on,
    // with a draggable 3 px border (SplitterWidth). Every toggle sets the border to half the width
    // (_LiveViewStream_DefaultSplitterDistanceRatio); the live view keeps 385 px and the zoom window 200 px
    // (Panel1MinSize, Panel2MinSize) where the window allows.
    Item {
        id: split
        objectName: "liveScreen"
        anchors.fill: parent
        readonly property bool zoomOn: viewfinder.session !== null && viewfinder.session.splitView
        property real zoomWidth: width * 0.5
        // Where the window cannot hold both minimums, the zoom window gives way.
        readonly property real room: width - 385 - 3
        readonly property real shownZoomWidth: zoomOn && room >= 200 ? Math.min(Math.max(zoomWidth, 200), room) : 0
        onZoomOnChanged: if (zoomOn) zoomWidth = width * 0.5
        // Smart tracking's panel (design 2026-12-12 Part B): a fixed width while tracking is on (one column, or two
        // from the fifth target), never leaving the live view under 385 px; with split view it shares the zoom
        // window's width, the zoom window on top.
        readonly property bool trackingOn: viewfinder.tracking !== null && viewfinder.tracking.enabled
        readonly property real oneColumn: Math.max(160, Math.min(280, width * 0.2))
        readonly property real trackingWidth: {
            if (!trackingOn) return 0;
            const wanted = trackingPanel.columns === 2 ? Math.min(width / 3, 2 * oneColumn) : oneColumn;
            const w = Math.min(wanted, Math.max(0, width - 385 - 3));
            return w >= 160 ? w : 0;  // no room for tiles of a usable size: no panel
        }
        readonly property real panelWidth: shownZoomWidth > 0 ? shownZoomWidth : trackingWidth

        Item {
            id: liveArea
            objectName: "liveArea"
            x: 0
            width: split.panelWidth > 0 ? split.width - split.panelWidth - 3 : split.width
            height: split.height

            // What a snapshot holds: the image, the elements and the colour bar, without the badge and the status pill.
            Item {
                id: livePicture
                objectName: "livePicture"
                anchors.fill: parent

                ThermalImageItem {
                    id: image
                    objectName: "thermalImage"
                    anchors.fill: parent
                    session: viewfinder.session
                    coveredRight: tapeSlot.visible ? width - tapeSlot.x : 0
                    overlayRight: tapeSlot.x - 8   // labels stay clear of the temperature tape
                }

                // Trackers glide at the display rate.
                FrameAnimation {
                    running: viewfinder.trackers !== null
                    onTriggered: viewfinder.trackers.advance(frameTime)
                }
                component Crosshair: TrackerCrosshair {
                    image: viewfinder.image
                    labelBackground: viewfinder.measurements ? viewfinder.measurements.labelBackground : true
                    labelColour: viewfinder.measurements ? viewfinder.measurements.labelColour : "white"
                    labelBackgroundColour: viewfinder.measurements ? viewfinder.measurements.labelBackgroundColour : Qt.rgba(35 / 255, 35 / 255, 35 / 255, 1)
                }
                Crosshair {
                    objectName: "tracker.maximum"
                    tracker: viewfinder.trackers.maximum
                    colour: viewfinder.measurements ? viewfinder.measurements.maxColour : tracker.colour
                }
                Crosshair {
                    objectName: "tracker.minimum"
                    tracker: viewfinder.trackers.minimum
                    colour: viewfinder.measurements ? viewfinder.measurements.minColour : tracker.colour
                }
                Crosshair {
                    objectName: "tracker.centre"
                    tracker: viewfinder.trackers.centre
                    colour: viewfinder.measurements ? viewfinder.measurements.centreColour : tracker.colour
                }

                // The cursor tool reads the pixel under the pointer (on the image only, not the bars beside it); the right button
                // opens the context menu there. Under the temperature tape, so the tape keeps its own clicks and wheel.
                MouseArea {
                    anchors.fill: image
                    acceptedButtons: Qt.RightButton
                    hoverEnabled: viewfinder.measurements !== null && viewfinder.measurements.cursorEnabled
                    onPositionChanged: (mouse) => {
                        if (!viewfinder.measurements.cursorEnabled) return;
                        const r = image.imageRect;
                        if (mouse.x >= r.x && mouse.x < r.x + r.width && mouse.y >= r.y && mouse.y < r.y + r.height)
                            viewfinder.measurements.setCursor(image.itemToImage(mouse.x, mouse.y));
                        else
                            viewfinder.measurements.clearCursor();
                    }
                    onExited: viewfinder.measurements.clearCursor()
                    onClicked: contextMenu.popup()
                    // TexturePanel_MouseWheel: with "Live View Mouse Wheel Rotation" enabled, down turns clockwise, up
                    // counter-clockwise; otherwise the wheel passes on.
                    // One quarter turn per notch (120): high-resolution wheels and touchpads send parts of a notch; an
                    // empty or sideways scroll turns nothing, as WinForms' MouseWheel fires only for a vertical, non-zero
                    // delta.
                    property int wheelRest: 0
                    onWheel: (wheel) => {
                        if (!viewfinder.session || !viewfinder.session.wheelRotation) {
                            wheel.accepted = false;
                            return;
                        }
                        const dy = wheel.angleDelta.y;
                        if (dy === 0) return;
                        if (wheelRest !== 0 && (dy < 0) !== (wheelRest < 0)) wheelRest = 0;  // a change of direction starts over
                        wheelRest += dy;
                        while (Math.abs(wheelRest) >= 120) {
                            if (wheelRest < 0) {
                                viewfinder.session.rotateCw();
                                wheelRest += 120;
                            } else {
                                viewfinder.session.rotateCcw();
                                wheelRest -= 120;
                            }
                        }
                    }
                }
                LiveContextMenu {
                    id: contextMenu
                    session: viewfinder.session
                    measurements: viewfinder.measurements
                    options: viewfinder.viewOptions
                    valueDialog: valueDialog
                }
                ValueDialog { id: valueDialog }
                ColorBarRangeDialog { id: rangeDialog; options: viewfinder.viewOptions; session: viewfinder.session }

                // The measurement elements, in front of the trackers and the temperature tape (so one dropped under the tape can
                // still be grabbed): the dual box, then ROIs, lines and spots stacked as "Change Drawing Order" says
                // (MovableObjectsRenderZOrder), then the cursor reading. Within a kind the last grabbed is on top (the port's
                // choice; the original draws by index).
                Item {
                    id: elements
                    anchors.fill: image
                    z: 1
                    visible: viewfinder.measurements !== null

                    // The rank of each kind: 0 crosshairs in front, 1 rectangles in front (the default), 2 lines in front.
                    readonly property int zOrder: viewfinder.measurements ? viewfinder.measurements.zOrder : 1
                    DualBoxItem { image: viewfinder.image; session: viewfinder.session; measurements: viewfinder.measurements }
                    // Drawn over the other elements, as the original draws "Zoom" last.
                    ZoomBoxItem {
                        z: 3.5
                        image: viewfinder.image
                        session: viewfinder.session
                        measurements: viewfinder.measurements
                        paneShown: split.shownZoomWidth > 0
                    }
                    Item {
                        anchors.fill: parent
                        z: elements.zOrder === 1 ? 3 : 2
                        Repeater {
                            model: 10   // MeasurementModel::kMaxRois
                            RoiItem { anchors.fill: parent; measurements: viewfinder.measurements; image: viewfinder.image }
                        }
                    }
                    Item {
                        anchors.fill: parent
                        z: elements.zOrder === 2 ? 3 : 1
                        Repeater {
                            model: 5    // kMaxLines
                            LineItem { anchors.fill: parent; measurements: viewfinder.measurements; image: viewfinder.image }
                        }
                    }
                    Item {
                        anchors.fill: parent
                        z: elements.zOrder === 0 ? 3 : elements.zOrder === 1 ? 2 : 1
                        Repeater {
                            model: 10   // kMaxSpots
                            SpotItem { measurements: viewfinder.measurements; image: viewfinder.image }
                        }
                    }
                    CursorLabel { z: 4; measurements: viewfinder.measurements; image: viewfinder.image }
                }

                Brackets { anchors.fill: parent }

                // The live view histogram (ShowLineHistButton, hotkey 6): the original's 100 px panel beside the colour bar;
                // right click: its menu.
                Item {
                    objectName: "histogramPanel"
                    z: 1.5  // above the measurement elements (z 1): its bars and its right click stay its own
                    visible: viewfinder.histogram !== null && viewfinder.histogram.enabled
                    width: 100
                    anchors.right: tapeSlot.visible ? tapeSlot.left : parent.right
                    anchors.top: tapeSlot.top
                    anchors.bottom: tapeSlot.bottom
                    anchors.rightMargin: 6
                    HistogramView {
                        anchors.fill: parent
                        model: viewfinder.histogram
                    }
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.RightButton
                        onClicked: histogramMenu.popup()
                    }
                    HistogramMenu {
                        id: histogramMenu
                        model: viewfinder.histogram
                        measurements: viewfinder.measurements
                        session: viewfinder.session
                    }
                }

                // The colour bar's place. The bar itself is in it, or, while a snapshot or an As seen recording leaves the bar
                // out, in the overlay on the same spot (liveOverlay.holdsTape): still on screen, not in the picture.
                Item {
                    id: tapeSlot
                    width: tape.width
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.rightMargin: 30
                    anchors.topMargin: 46
                    anchors.bottomMargin: 46
                    visible: !viewfinder.viewOptions || viewfinder.viewOptions.colorBarVisible  // Toggle ColorBar Visibility
                }
                TemperatureTape {
                    id: tape
                    parent: liveOverlay.holdsTape ? overlayTapeSlot : tapeSlot
                    height: parent ? parent.height : 0
                    session: viewfinder.session
                    minorTicks: viewfinder.viewOptions ? viewfinder.viewOptions.colorBarTicks : 15
                    centreArrow: viewfinder.viewOptions !== null && viewfinder.viewOptions.centreTrack
                    // The colour bar's own right-click menu (ColorBarContextStrip); the left button and the wheel stay the
                    // tape's (the tags, the wheel offsets).
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.RightButton
                        onClicked: colorBarMenu.popup()
                    }
                    ColorBarMenu {
                        id: colorBarMenu
                        options: viewfinder.viewOptions
                        onRangeDialogRequested: {
                            if (rangeDialog.visible) { viewfinder.viewOptions.rangeDialogAlreadyOpen(); return; }
                            const f = viewfinder.session;
                            rangeDialog.openWith(viewfinder.viewOptions.frameMaximum(), viewfinder.viewOptions.frameMinimum(), f ? f.unit : "°C");
                        }
                    }
                }

            }  // livePicture

            // While B is held: the original processing, labelled.
            Rectangle {
                objectName: "compareBadge"
                z: 2
                visible: viewfinder.session !== null && viewfinder.session.compareOriginal
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: 52
                width: badgeText.implicitWidth + 24
                height: badgeText.implicitHeight + 8
                radius: height / 2
                color: Theme.lime
                Text {
                    id: badgeText
                    anchors.centerIn: parent
                    text: "ORIGINAL"
                    color: Theme.charcoal
                    font.family: Theme.labelFont
                    font.pixelSize: 14
                    font.letterSpacing: 2
                }
            }

            // Camera · port · rate · lost, top centre on its own dark pill (clear of the rail, the tape and the labels).
            Rectangle {
                id: statusPill
                objectName: "statusPill"
                z: 2
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: 14
                readonly property real chipsWidth: (recIndicator.visible ? recIndicator.width + 8 : 0) + (alarmChip.visible ? alarmChip.width + 8 : 0) +
                                                   (logChip.visible ? logChip.width + 8 : 0)
                width: Math.min(statusLine.implicitWidth + 28 + chipsWidth, parent.width / 2 - 20)
                height: statusLine.implicitHeight + 12
                radius: height / 2
                color: Qt.rgba(0.078, 0.082, 0.075, 0.82)
                border.color: Theme.line
                // Recording (captures design 2026-12-12): a pulsing red dot and the elapsed time.
                Row {
                    id: recIndicator
                    objectName: "recIndicator"
                    visible: viewfinder.captures !== null && viewfinder.captures.recording
                    anchors.left: parent.left
                    anchors.leftMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 5
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 9
                        height: 9
                        radius: 4.5
                        color: "#ff3030"
                        SequentialAnimation on opacity {
                            running: recIndicator.visible
                            loops: Animation.Infinite
                            NumberAnimation { to: 0.3; duration: 600 }
                            NumberAnimation { to: 1.0; duration: 600 }
                        }
                    }
                    Text {
                        readonly property int seconds: viewfinder.captures ? Math.floor(viewfinder.captures.recordingSeconds) : 0
                        text: "REC " + Math.floor(seconds / 60) + ":" + String(seconds % 60).padStart(2, "0")
                        color: "#ff6060"
                        font.family: Theme.numberFont
                        font.pixelSize: 12
                        font.letterSpacing: 1.2
                    }
                }
                // A triggered alarm (red) and a running data-logging session (alarms-logging design 2026-12-13).
                Row {
                    anchors.left: recIndicator.visible ? recIndicator.right : parent.left
                    anchors.leftMargin: recIndicator.visible ? 8 : 12
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    Rectangle {
                        id: alarmChip
                        objectName: "alarmChip"
                        visible: viewfinder.alarms !== null && viewfinder.alarms.triggeredText !== ""
                        width: alarmText.implicitWidth + 12
                        height: alarmText.implicitHeight + 4
                        radius: 4
                        color: "#ff3030"
                        Text {
                            id: alarmText
                            anchors.centerIn: parent
                            text: viewfinder.alarms ? viewfinder.alarms.triggeredText : ""
                            color: "white"
                            font.family: Theme.numberFont
                            font.pixelSize: 11
                            font.bold: true
                        }
                    }
                    Text {
                        id: logChip
                        objectName: "logChip"
                        visible: viewfinder.logger !== null && viewfinder.logger.running
                        readonly property int seconds: viewfinder.logger ? Math.floor(viewfinder.logger.elapsedSeconds) : 0
                        text: "LOG " + Math.floor(seconds / 60) + ":" + String(seconds % 60).padStart(2, "0")
                        color: Theme.lime
                        font.family: Theme.numberFont
                        font.pixelSize: 12
                        font.letterSpacing: 1.2
                    }
                }
                StatusLine {
                    id: statusLine
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: statusPill.chipsWidth / 2
                    width: parent.width - 28 - statusPill.chipsWidth
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideMiddle
                    session: viewfinder.session
                }
            }

        }

        Rectangle {
            id: splitHandle
            objectName: "splitHandle"
            visible: split.shownZoomWidth > 0  // only the zoom window's width can be dragged
            x: liveArea.width
            width: 3
            height: split.height
            color: handleArea.pressed || handleArea.containsMouse ? Theme.lime : Theme.line
            MouseArea {
                id: handleArea
                anchors.fill: parent
                anchors.margins: -3
                hoverEnabled: true
                cursorShape: Qt.SplitHCursor
                preventStealing: true
                onPositionChanged: (mouse) => {
                    if (!pressed) return;
                    const x = mapToItem(split, mouse.x, mouse.y).x;
                    split.zoomWidth = Math.max(200, Math.min(split.width - x - 3, split.width - 385 - 3));
                }
            }
        }

        ZoomPane {
            id: zoomPane
            z: 2
            visible: split.zoomOn && width > 0
            x: liveArea.width + 3
            width: split.shownZoomWidth
            height: split.trackingOn && trackingPanel.visible ? Math.round(split.height * 0.45) : split.height
            session: viewfinder.session
            measurements: viewfinder.measurements
            trackers: viewfinder.trackers
        }

        TrackingPanel {
            id: trackingPanel
            z: 2
            visible: split.trackingOn && split.panelWidth > 0
            x: liveArea.width + 3
            y: zoomPane.visible ? zoomPane.height + 3 : 0
            width: Math.max(0, split.panelWidth - 6)  // clear of the window's edge (cut on a HiDPI laptop)
            height: split.height - y
            tracking: viewfinder.tracking
            session: viewfinder.session
        }
        TrackingOverlay {
            anchors.fill: parent
            z: 1  // over the live view, under the panel: links end at the panel's edge, never over the tiles
            visible: trackingPanel.visible
            image: viewfinder.image
            panel: trackingPanel
            liveArea: liveArea
        }
    }

    // Over the live view but never in a capture: snapshots and As seen recordings render liveScreen / livePicture off
    // screen (ViewfinderApp::grab), so what is only for the person at the screen lives here, outside both.
    Item {
        id: liveOverlay
        objectName: "liveOverlay"
        property bool holdsTape: false
        width: liveArea.width
        height: liveArea.height

        Item {
            id: overlayTapeSlot
            x: tapeSlot.x
            y: tapeSlot.y
            width: tapeSlot.width
            height: tapeSlot.height
            visible: tapeSlot.visible
        }
        PlaybackBar {
            z: 3
            playback: viewfinder.playback
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 70
            anchors.rightMargin: parent.width - tapeSlot.x + 16
            anchors.bottomMargin: 14
        }
        Toasts {
            objectName: "toasts"
            z: 2
            anchors.fill: parent
            statusLog: viewfinder.statusLog
        }
    }
}

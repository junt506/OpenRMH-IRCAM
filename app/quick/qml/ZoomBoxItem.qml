// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The split view's "Zoom" box on the live view (RMH_OpenGL_RenderMovableRectangle slot 2, ROI colours, aspect locked):
// move it or resize it like an ROI; the zoom window beside the view shows what it covers.
import QtQuick
import IrcamUi

BoxFrame {
    id: zoomBox
    property LiveSession session
    property bool paneShown: true   // the zoom window is on screen (a narrow window may leave no room for it)
    objectName: "zoomBox"
    visible: session !== null && session.splitView && paneShown
    area: session ? session.zoomBox : Qt.rect(0, 0, 0, 0)
    minimumSize: { measurements.revision; return measurements.minimumRoiSize(); }
    colour: measurements.roiPassive
    title: "Zoom"
    onGrabbed: measurements.checkpoint("change zoom box")
    onChangeRequested: (area, fromHeight, leftMoved, topMoved) => zoomBox.session.setZoomBox(area, fromHeight, leftMoved, topMoved)

    // "Fit" while the zoom box overlaps the shown palette box: the zoom box then wraps the palette box and follows it
    // ("Linked") until it is dragged or "Linked" is clicked.
    readonly property rect dualArea: session ? session.dualBox : Qt.rect(0, 0, 0, 0)
    readonly property bool overlapsDual: session !== null && session.dualPaletteEnabled &&
                                         area.x < dualArea.x + dualArea.width && dualArea.x < area.x + area.width &&
                                         area.y < dualArea.y + dualArea.height && dualArea.y < area.y + area.height
    Rectangle {
        id: fitChip
        objectName: "zoomBox.fit"
        readonly property bool linked: zoomBox.session !== null && zoomBox.session.zoomLinked
        property string text: linked ? "Linked" : "Fit"
        visible: zoomBox.overlapsDual || linked
        z: 10
        // Above the box's top-right corner (clear of its resize handle), or below it, or inside, whichever is on the image.
        readonly property real imageTop: zoomBox.image.imageRect.y
        readonly property real imageBottom: zoomBox.image.imageRect.y + zoomBox.image.imageRect.height
        x: zoomBox.width - width - 12
        y: zoomBox.y - height - 3 >= imageTop ? -height - 3
                                              : zoomBox.y + zoomBox.height + 3 + height <= imageBottom ? zoomBox.height + 3 : 4
        width: chipText.implicitWidth + 14
        height: chipText.implicitHeight + 6
        radius: height / 2
        color: linked ? Theme.lime : Qt.rgba(0.078, 0.082, 0.075, 0.85)
        border.width: 1
        border.color: Theme.lime
        Text {
            id: chipText
            anchors.centerIn: parent
            text: fitChip.text
            color: fitChip.linked ? Theme.charcoal : Theme.lime
            font.family: Theme.labelFont
            font.pixelSize: 12
            font.letterSpacing: 1
        }
        MouseArea {
            anchors.fill: parent
            anchors.margins: -3
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                if (fitChip.linked) {
                    zoomBox.session.zoomLinked = false;
                } else {
                    zoomBox.measurements.checkpoint("fit zoom box");
                    zoomBox.session.fitZoomToDualBox();
                }
            }
        }
    }
}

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
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The split view's "Zoom" box on the live view (RMH_OpenGL_RenderMovableRectangle slot 2, ROI colours, aspect locked):
// move it or resize it like an ROI; the zoom window beside the view shows what it covers.
import QtQuick
import IrcamUi

BoxFrame {
    id: zoomBox
    property LiveSession session
    objectName: "zoomBox"
    visible: session !== null && session.splitView
    area: session ? session.zoomBox : Qt.rect(0, 0, 0, 0)
    minimumSize: { measurements.revision; return measurements.minimumRoiSize(); }
    colour: measurements.roiPassive
    title: "Zoom"
    onChangeRequested: (area, fromHeight) => zoomBox.session.setZoomBox(area, fromHeight)
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The live screen: the image is the screen (A1 Viewfinder); overlays sit on top of it.
import QtQuick
import IrcamUi

Item {
    id: viewfinder
    property LiveSession session
    property alias image: image

    ThermalImageItem {
        id: image
        objectName: "thermalImage"
        anchors.fill: parent
        session: viewfinder.session
    }
}

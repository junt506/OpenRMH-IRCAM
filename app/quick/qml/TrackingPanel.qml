// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The smart-tracking panel (design 2026-12-12 Part B): the preset and sensitivity, and up to ten tiles in one column
// (1-4 targets) or two (from the fifth, back to one after three seconds at four or fewer). Tiles keep their place by
// track; new ones slide in, the others make room, an ended one fades out over a second.
import QtQuick
import QtQuick.Controls
import IrcamUi

Item {
    id: panel
    objectName: "trackingPanel"
    property TrackingModel tracking
    property LiveSession session
    property int columns: 1
    readonly property int count: tracking ? tracking.count : 0
    readonly property alias rows: rowModel
    readonly property real spacing: 4
    readonly property real tileWidth: Math.max(0, (width - (columns - 1) * spacing) / columns)
    readonly property real tileHeight: tileWidth * 0.75 + 22
    onCountChanged: {
        if (count >= 5) {
            columns = 2;
            narrow.stop();
        } else if (columns === 2) {
            narrow.restart();
        }
    }
    Timer { id: narrow; interval: 3000; onTriggered: if (panel.count <= 4) panel.columns = 1 }

    ListModel { id: rowModel }
    Connections {
        target: panel.tracking
        function onTracksChanged() { panel.sync(); }
        function onSettingsChanged() { if (!panel.tracking.enabled) rowModel.clear(); }
    }
    // Rows follow the tracks by id: updated in place, new ones inserted by slot, ended ones fade then go.
    function sync() {
        const tracks = tracking ? tracking.tracks : [];
        const seen = {};
        for (const t of tracks) {
            seen[t.id] = true;
            const fields = {trackId: t.id, slot: t.slot, colour: String(t.colour), bx: t.box.x, by: t.box.y, bw: t.box.width,
                            bh: t.box.height, cx: t.centre.x, cy: t.centre.y, label: t.label, pinned: t.pinned, lost: t.lost,
                            ending: false, endedAt: 0};
            let found = -1;
            for (let i = 0; i < rowModel.count; i++)
                if (rowModel.get(i).trackId === t.id) { found = i; break; }
            if (found >= 0) {
                rowModel.set(found, fields);
            } else {
                let at = rowModel.count;
                for (let i = 0; i < rowModel.count; i++)
                    if (rowModel.get(i).slot > t.slot) { at = i; break; }
                rowModel.insert(at, fields);
            }
        }
        for (let i = 0; i < rowModel.count; i++) {
            const r = rowModel.get(i);
            if (!seen[r.trackId] && !r.ending) {
                rowModel.setProperty(i, "ending", true);
                rowModel.setProperty(i, "endedAt", Date.now());
            }
        }
        sweep.start();
    }
    Timer {
        id: sweep
        interval: 250
        repeat: true
        onTriggered: {
            let any = false;
            for (let i = rowModel.count - 1; i >= 0; i--) {
                const r = rowModel.get(i);
                if (r.ending && Date.now() - r.endedAt >= 1000) rowModel.remove(i);
                else if (r.ending) any = true;
            }
            if (!any) stop();
        }
    }
    // A tile's rectangle in the panel's coordinates (the links aim at it).
    function tileRect(index) {
        const col = index % columns, row = Math.floor(index / columns);
        return Qt.rect(col * (tileWidth + spacing), flick.y + row * (tileHeight + spacing) - flick.contentY, tileWidth, tileHeight);
    }

    Rectangle { anchors.fill: parent; color: Theme.charcoal }
    Row {
        id: header
        width: parent.width
        height: 30
        spacing: 4
        ComboBox {
            objectName: "trackingPanel.preset"
            width: Math.min(120, header.width * 0.45)
            height: 28
            font.pixelSize: 11
            model: panel.tracking ? panel.tracking.presetNames : []
            currentIndex: panel.tracking ? panel.tracking.preset : 0
            onActivated: (index) => panel.tracking.preset = index
        }
        Slider {
            objectName: "trackingPanel.sensitivity"
            width: header.width - 124
            height: 28
            from: 0.3
            to: 10.0
            stepSize: 0.1
            value: panel.tracking ? (panel.tracking.sensitivity > 0 ? panel.tracking.sensitivity : panel.tracking.presetWarmth) : 1.5
            onMoved: panel.tracking.sensitivity = value
            ToolTip.visible: hovered
            ToolTip.text: "Warmer than the surroundings by " + value.toFixed(1) + " °C"
        }
    }
    Flickable {
        id: flick
        y: header.height + 4
        width: parent.width
        height: parent.height - y
        clip: true
        contentWidth: width
        contentHeight: Math.ceil(rowModel.count / panel.columns) * (panel.tileHeight + panel.spacing)
        Repeater {
            model: rowModel
            TrackingTile {
                x: (index % panel.columns) * (panel.tileWidth + panel.spacing)
                y: Math.floor(index / panel.columns) * (panel.tileHeight + panel.spacing)
                width: panel.tileWidth
                height: panel.tileHeight
                session: panel.session
                tracking: panel.tracking
                Behavior on x { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                Behavior on y { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
            }
        }
    }
}

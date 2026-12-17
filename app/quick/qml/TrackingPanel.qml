// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The smart-tracking panel (design 2026-12-12 Part B, tracking lock): the mode, the preset and sensitivity, and up to
// ten tiles (one in Hottest) in one column
// (1-4 targets) or two (from the fifth, back to one after three seconds at four or fewer). Tiles keep their place by
// track; new ones slide in, the others make room, an ended one fades out.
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
    // The tiles fill the panel without running off it: for the tiles shown, the column count (at least `columns`,
    // at most 3 for a wide, short panel) that gives the largest tiles, each sized by width and by height.
    readonly property int shown: Math.max(1, rowModel.count)
    readonly property real gridHeight: Math.max(0, height - header.y - header.height - 4 - (hint.visible ? hint.height + 4 : 0))
    function tileSizeFor(c) {
        const rowsNeeded = Math.ceil(shown / c);
        const byWidth = (width - (c - 1) * spacing) / c;
        const byHeight = ((gridHeight - (rowsNeeded - 1) * spacing) / rowsNeeded - 22) / 0.75;
        return Math.max(0, Math.min(byWidth, byHeight));
    }
    readonly property int fitColumns: {
        let best = columns, size = tileSizeFor(columns);
        for (let c = columns + 1; c <= 3; c++)
            if (tileSizeFor(c) > size + 1) { best = c; size = tileSizeFor(c); }
        return best;
    }
    // Never under 80 px: where everything cannot fit at that size, tiles of at least 80 px and the panel scrolls.
    readonly property bool scrolls: tileSizeFor(fitColumns) < 80
    readonly property int layoutColumns: scrolls ? Math.max(1, Math.min(3, Math.floor((width + spacing) / (80 + spacing)))) : fitColumns
    readonly property real tileWidth: scrolls ? (width - (layoutColumns - 1) * spacing) / layoutColumns : tileSizeFor(fitColumns)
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
                            bh: t.box.height, kx: t.core ? t.core.x : t.box.x, ky: t.core ? t.core.y : t.box.y,
                            kw: t.core ? t.core.width : t.box.width, kh: t.core ? t.core.height : t.box.height, cx: t.centre.x, cy: t.centre.y, label: t.label, pinned: t.pinned, lost: t.lost,
                            locked: t.locked === true, seen: t.seen !== false, ending: false, endedAt: 0};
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
        interval: 100
        repeat: true
        onTriggered: {
            let any = false;
            for (let i = rowModel.count - 1; i >= 0; i--) {
                const r = rowModel.get(i);
                if (r.ending && Date.now() - r.endedAt >= 400) rowModel.remove(i);
                else if (r.ending) any = true;
            }
            if (!any) stop();
        }
    }
    // A tile's rectangle in the panel's coordinates (the links aim at it).
    function tileRect(index) {
        const col = index % layoutColumns, row = Math.floor(index / layoutColumns);
        return Qt.rect(col * (tileWidth + spacing), flick.y + row * (tileHeight + spacing) - flick.contentY, tileWidth, tileHeight);
    }

    Rectangle { anchors.fill: parent; color: Theme.charcoal }
    // The mode: HOTTEST (one target, locked until it leaves), ALL (up to ten), MOVING (only moving things start).
    Item {
        id: modes
        width: parent.width
        height: 28
        Repeater {
            model: [["HOTTEST", "hottest"], ["ALL", "all"], ["MOVING", "moving"]]
            Button {
                required property int index
                required property var modelData
                objectName: "trackingPanel.mode." + modelData[1]
                text: modelData[0]
                x: index * (width + 2)
                width: Math.max(0, (modes.width - 4) / 3)
                height: 26
                checkable: true
                checked: panel.tracking ? panel.tracking.mode === index : index === 0
                onClicked: {
                    panel.tracking.mode = index;
                    checked = Qt.binding(() => panel.tracking.mode === index);
                }
                font.family: Theme.labelFont
                font.pixelSize: 12
                font.letterSpacing: 1
                palette.button: checked ? Theme.lime : Theme.panel
                palette.buttonText: checked ? Theme.charcoal : Theme.text
            }
        }
    }
    Row {
        id: header
        y: modes.height + 2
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
            ToolTip.text: "Warmer than the room by " + value.toFixed(1) + " °C"
        }
    }
    // Movement waits while the camera itself moves.
    Rectangle {
        id: hint
        objectName: "trackingPanel.hint"
        readonly property alias text: hintText.text
        visible: panel.tracking !== null && panel.tracking.mode === 2 && panel.tracking.movementPaused
        y: header.y + header.height + 4
        width: parent.width
        height: hintText.implicitHeight + 8
        radius: 4
        color: Qt.rgba(0.83, 1.0, 0.23, 0.15)
        border.color: Theme.lime
        Text {
            id: hintText
            anchors.centerIn: parent
            width: parent.width - 12
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            text: "Moving too fast for MOVING: hold the camera steadier"
            color: Theme.lime
            font.family: Theme.numberFont
            font.pixelSize: 11
        }
    }
    Flickable {
        id: flick
        y: header.y + header.height + 4 + (hint.visible ? hint.height + 4 : 0)
        width: parent.width
        height: parent.height - y
        clip: true
        contentWidth: width
        contentHeight: Math.ceil(rowModel.count / panel.layoutColumns) * (panel.tileHeight + panel.spacing)
        Repeater {
            model: rowModel
            TrackingTile {
                x: (index % panel.layoutColumns) * (panel.tileWidth + panel.spacing)
                y: Math.floor(index / panel.layoutColumns) * (panel.tileHeight + panel.spacing)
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

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The slide-out rail (design §5.2): appears when the pointer reaches the left edge or Tab is pressed, and tucks away
// autoHideMs after the pointer leaves it. Holds the screens and the full tool grid.
import QtQuick
import QtQuick.Controls
import QtQuick.Window
import IrcamUi

Item {
    id: rail
    objectName: "rail"
    property bool open: false
    // Docked (every screen but Live): always shown, beside the page rather than over it.
    property bool docked: false
    // Back on the live screen it slides away at once, unless the pointer is on it.
    onDockedChanged: { hide.stop(); open = docked || panelHover.hovered; if (open && !docked) hide.restart(); }
    property int autoHideMs: 3000
    property string currentScreen: "live"
    property ToolController tools
    property LiveSession session
    property TrackingModel tracking
    property ViewOptions options
    signal screenChosen(string name)

    function toggle() { if (docked) return; open = !open; if (open) hide.restart(); }

    width: 250

    // The hot zone along the left edge.
    MouseArea {
        width: 6
        height: parent.height
        hoverEnabled: true
        onEntered: { rail.open = true; hide.stop(); }
        // Leaving the edge starts the countdown; the panel's own hover stops it if the pointer is over the rail.
        onExited: hide.restart()
    }

    Timer {
        id: hide
        interval: rail.autoHideMs
        onTriggered: if (!panelHover.hovered && !rail.docked) rail.open = false
    }

    Rectangle {
        id: panel
        width: rail.width
        height: rail.height
        x: rail.open ? 0 : -width - 8
        color: Qt.rgba(0.078, 0.082, 0.075, 0.96)
        Behavior on x { SpringAnimation { spring: 7; damping: 0.55; epsilon: 0.5 } }
        Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.line }

        HoverHandler {
            id: panelHover
            onHoveredChanged: hovered || rail.docked ? hide.stop() : hide.restart()
        }

        Column {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 4

            Text {
                text: "IRCAM"
                color: Theme.lime
                font.family: Theme.labelFont
                font.pixelSize: 28
                font.weight: Font.ExtraBold
                font.letterSpacing: 2
            }
            Item { width: 1; height: 10 }

            Repeater {
                model: [
                    { name: "live", label: "LIVE" },
                    { name: "3d", label: "3D SURFACE" },
                    { name: "plots", label: "PLOTS" },
                    { name: "captures", label: "CAPTURES" },
                    { name: "emissivity", label: "EMISSIVITY" },
                    { name: "settings", label: "SETTINGS" },
                    { name: "about", label: "ABOUT" }
                ]
                delegate: Item {
                    id: entry
                    required property var modelData
                    objectName: "screen." + modelData.name
                    readonly property bool current: rail.currentScreen === modelData.name
                    width: parent.width
                    height: 32
                    Rectangle { width: 2; height: parent.height; color: entry.current ? Theme.lime : "transparent" }
                    Image {
                        x: 12
                        anchors.verticalCenter: parent.verticalCenter
                        source: "qrc:/icons/screen-" + entry.modelData.name + ".svg"
                        sourceSize: Qt.size(18, 18)
                        opacity: entry.current ? 1.0 : 0.55
                    }
                    Text {
                        x: 40
                        anchors.verticalCenter: parent.verticalCenter
                        text: entry.modelData.label
                        color: entry.current ? Theme.lime : Theme.text
                        opacity: entry.current ? 1.0 : 0.75
                        font.family: Theme.labelFont
                        font.pixelSize: 17
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1.5
                    }
                    MouseArea { anchors.fill: parent; onClicked: rail.screenChosen(entry.modelData.name) }
                    // LiveViewUndockButton / ThermalCAMUndockButton: the screen in its own window.
                    Button {
                        objectName: "screen." + entry.modelData.name + ".undock"
                        visible: entry.modelData.name === "live" || entry.modelData.name === "settings"
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        height: 24
                        text: "POP OUT"
                        font.family: Theme.labelFont
                        font.pixelSize: 11
                        onClicked: {
                            if (!rail.options) return;
                            if (entry.modelData.name === "live") rail.options.liveUndocked = true;
                            else rail.options.settingsUndocked = true;
                        }
                    }
                }
            }

            Item { width: 1; height: 12 }
            Text {
                text: "TOOLS"
                color: Theme.dim
                font.family: Theme.labelFont
                font.pixelSize: 13
                font.letterSpacing: 2
            }
            // Toggle Tools Panel Visibility / Undock Tools Panel (the live menu): hidden, or in its own window.
            ToolGrid {
                objectName: "toolGrid"
                width: parent.width
                tools: rail.tools
                session: rail.session
                visible: !rail.options || (rail.options.toolsVisible && !rail.options.toolsUndocked)
            }
            Item { width: 1; height: 12 }
            // Smart tracking: on / off (G); the mode (Hottest, All, Moving) is chosen in the tracking panel.
            Row {
                spacing: 8
                component Toggle: Button {
                    checkable: true
                    width: 96
                    height: 30
                    font.family: Theme.labelFont
                    font.pixelSize: 14
                    font.letterSpacing: 2
                    palette.button: checked ? Theme.lime : Theme.panel
                    palette.buttonText: checked ? Theme.charcoal : Theme.text
                }
                Toggle {
                    objectName: "rail.track"
                    text: "TRACK"
                    checked: rail.tracking ? rail.tracking.enabled : false
                    onClicked: {
                        rail.tracking.enabled = !rail.tracking.enabled;
                        checked = Qt.binding(() => rail.tracking.enabled);
                    }
                }
            }
        }
    }

    Window {
        id: toolsWindow
        objectName: "toolsWindow"
        title: "Live View Tools"
        width: 300
        height: toolsGrid.implicitHeight + 24
        color: Theme.charcoal
        visible: rail.options !== null && rail.options.toolsUndocked
        transientParent: null
        onClosing: (close) => rail.options.toolsWindowClosed()
        ToolGrid {
            id: toolsGrid
            objectName: "toolsWindow.grid"
            anchors.fill: parent
            anchors.margins: 12
            tools: rail.tools
            session: rail.session
        }
    }
}

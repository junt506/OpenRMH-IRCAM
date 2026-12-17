// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
import QtQuick
import QtQuick.Controls
import QtQuick.Window
import IrcamUi

Window {
    palette: Theme.controls
    id: root
    required property LiveSession session
    required property StatusLog statusLog
    required property SourceCatalog sources
    required property ToolController tools
    required property TrackerModel trackers
    required property MeasurementModel measurements
    required property TrackingModel tracking
    required property CaptureController captures
    required property PlaybackModel playback
    required property CapturesModel captureFiles
    required property AlarmsModel alarms
    required property PeriodicTriggers periodic
    required property DataLogger logger
    required property PlotModel plots
    required property CameraConfigModel cameraConfig
    required property StatisticsModel statistics
    required property ViewOptions viewOptions
    required property HistogramModel histogram
    required property SurfaceModel surface
    required property HelpController help
    required property CalibrationController calibration
    required property ReferenceCheck referenceCheck
    required property CameraAccess cameraAccess
    property bool showSplash: false  // set by main() only; cleared 3 s after the window is shown
    // "live", "3d", "plots", "captures", "emissivity", "settings" or "about". Settings first until a camera is connected;
    // connecting shows the live screen, as the legacy app shows the stream.
    property string currentScreen: "settings"

    width: 1280
    height: 800
    color: Theme.charcoal
    title: qsTr("IRCAM Thermal Viewer")

    // Closing the main window ends the program, as the original's: the independent windows (the undocked tools, the
    // statistics) close with it, so the last-window-closed quit is not held up by them.
    function closeSecondaryWindows() {
        if (root.viewOptions && root.viewOptions.toolsUndocked) root.viewOptions.toolsWindowClosed();
        if (root.statistics) root.statistics.shown = false;
        if (root.viewOptions) {
            root.viewOptions.liveUndocked = false;
            root.viewOptions.settingsUndocked = false;
        }
    }
    onClosing: closeSecondaryWindows()

    Connections {
        target: root.session
        property bool wasOpen: false
        function onStateChanged() {
            if (root.session.open && !wasOpen) root.currentScreen = "live";
            wasOpen = root.session.open;
        }
    }

    readonly property bool liveOut: root.viewOptions !== null && root.viewOptions.liveUndocked
    readonly property bool settingsOut: root.viewOptions !== null && root.viewOptions.settingsUndocked
    // MainGUI_KeyPress: the live view's hotkeys while it is open, here or popped out.
    readonly property string hotkeyScreen: root.liveOut ? "live" : root.currentScreen

    // The one live view: in the main window, or moved into its own window (LiveViewUndockButton).
    Viewfinder {
        parent: root.liveOut ? liveWindow.contentItem : root.contentItem
        anchors.fill: parent
        visible: root.liveOut || root.currentScreen === "live"
        session: root.session
        statusLog: root.statusLog
        trackers: root.trackers
        measurements: root.measurements
        tracking: root.tracking
        captures: root.captures
        playback: root.playback
        alarms: root.alarms
        logger: root.logger
        viewOptions: root.viewOptions
        histogram: root.histogram
    }

    // The one camera (settings) screen: in the main window, or in its own window (ThermalCAMUndockButton).
    SettingsScreen {
        objectName: "settingsScreen"
        parent: root.settingsOut ? settingsWindow.contentItem : root.contentItem
        anchors.fill: parent
        anchors.leftMargin: !root.settingsOut && rail.docked ? rail.width : 0
        visible: root.settingsOut || root.currentScreen === "settings"
        session: root.session
        statusLog: root.statusLog
        sources: root.sources
        trackers: root.trackers
        tracking: root.tracking
        captures: root.captures
        alarms: root.alarms
        periodic: root.periodic
        logger: root.logger
        cameraConfig: root.cameraConfig
        help: root.help
        calibration: root.calibration
        referenceCheck: root.referenceCheck
    }

    CapturesScreen {
        anchors.fill: parent
        anchors.leftMargin: rail.docked ? rail.width : 0
        visible: root.currentScreen === "captures"
        files: root.captureFiles
        captures: root.captures
        sources: root.sources
        session: root.session
        statusLog: root.statusLog
        onLiveRequested: root.currentScreen = "live"
    }

    PlotsScreen {
        anchors.fill: parent
        anchors.leftMargin: rail.docked ? rail.width : 0
        visible: root.currentScreen === "plots"
        plots: root.plots
        logger: root.logger
    }

    EmissivityScreen {
        anchors.fill: parent
        anchors.leftMargin: rail.docked ? rail.width : 0
        visible: root.currentScreen === "emissivity"
        cameraConfig: root.cameraConfig
    }

    SurfaceScreen {
        anchors.fill: parent
        anchors.leftMargin: rail.docked ? rail.width : 0
        visible: root.currentScreen === "3d"
        surface: root.surface
        captures: root.captures
    }

    AboutScreen {
        anchors.fill: parent
        anchors.leftMargin: rail.docked ? rail.width : 0
        visible: root.currentScreen === "about"
        help: root.help
    }

    // Where the live view or the settings went, with DOCK to bring them back.
    component UndockedNote: Rectangle {
        id: note
        property string what
        property string prefix
        signal dock()
        anchors.fill: parent
        anchors.leftMargin: rail.docked ? rail.width : 0
        color: Theme.charcoal
        Column {
            anchors.centerIn: parent
            spacing: 14
            Text {
                text: note.what + " IS IN ITS OWN WINDOW"
                color: Theme.text
                font.family: Theme.labelFont
                font.pixelSize: 22
                font.letterSpacing: 2
            }
            Button {
                objectName: note.prefix + ".dock"
                anchors.horizontalCenter: parent.horizontalCenter
                text: "DOCK"
                font.family: Theme.labelFont
                onClicked: note.dock()
            }
        }
    }
    UndockedNote {
        objectName: "live.undocked"
        what: "THE LIVE VIEW"
        prefix: "live"
        visible: root.liveOut && root.currentScreen === "live"
        onDock: root.viewOptions.liveUndocked = false
    }
    UndockedNote {
        objectName: "settings.undocked"
        what: "THE CAMERA SETTINGS"
        prefix: "settings"
        visible: root.settingsOut && root.currentScreen === "settings"
        onDock: root.viewOptions.settingsUndocked = false
    }

    Window {
        palette: Theme.controls
        id: liveWindow
        objectName: "liveWindow"
        readonly property string currentScreen: "live"  // the hotkeys act here, as in the original's live view form
        title: qsTr("IRCAM Thermal Viewer - Live View")
        width: 1000
        height: 700
        color: Theme.charcoal
        transientParent: null
        visible: root.liveOut
        // LiveViewStream_FormClosing: hidden, and the docking flags cleared: back in the main window.
        onClosing: root.viewOptions.liveUndocked = false
    }

    Window {
        palette: Theme.controls
        id: settingsWindow
        objectName: "settingsWindow"
        title: qsTr("IRCAM Thermal Viewer - Thermal Camera")
        width: 900
        height: 800
        color: Theme.charcoal
        transientParent: null
        visible: root.settingsOut
        onClosing: root.viewOptions.settingsUndocked = false  // ThermalCameraGUI_FormClosing
    }

    PendingScreen {
        anchors.fill: parent
        anchors.leftMargin: rail.docked ? rail.width : 0
        visible: root.currentScreen !== "live" && root.currentScreen !== "settings" && root.currentScreen !== "captures"
                 && root.currentScreen !== "plots" && root.currentScreen !== "emissivity"
                 && root.currentScreen !== "3d" && root.currentScreen !== "about"
        name: root.currentScreen === "3d" ? "3D Surface" : root.currentScreen
    }

    LiveViewStatistics {
        statistics: root.statistics
    }

    Rail {
        id: rail
        z: 10  // above the screens, also once one comes back from its own window (it is then the last child)
        height: parent.height
        docked: root.currentScreen !== "live"
        currentScreen: root.currentScreen
        tools: root.tools
        session: root.session
        tracking: root.tracking
        options: root.viewOptions
        onScreenChosen: (name) => root.currentScreen = name
        // Out already: the window is brought forward (it may be behind the main window).
        onPopOutRequested: (name) => {
            if (!root.viewOptions) return;
            const w = name === "live" ? liveWindow : settingsWindow;
            if (name === "live") root.viewOptions.liveUndocked = true;
            else root.viewOptions.settingsUndocked = true;
            w.raise();
            w.requestActivate();
        }
    }

    // The original's SplashScreen: the author's picture over the window for 3 s (SplashTimer), then gone. Inside the
    // main window, so no window manager can stack it behind (Wayland ignores a separate window's position).
    Rectangle {
        id: splash
        objectName: "splash"
        anchors.fill: parent
        z: 100
        color: "black"
        visible: root.showSplash  // cleared by the application 3 s after the window is shown (a wall-clock timer)
        Image {
            anchors.centerIn: parent
            width: Math.min(parent.width, 1400)
            height: Math.min(parent.height, 800)
            source: splash.visible ? "qrc:/images/splash.png" : ""
            sourceSize.width: 1400
            fillMode: Image.PreserveAspectFit
        }
        MouseArea { anchors.fill: parent }  // the window is not usable under it, as the original's start
    }
    // Camera access (Phase 8): a camera refused for lack of permission, and the fix.
    CameraAccessNotice {
        access: root.cameraAccess
    }
}

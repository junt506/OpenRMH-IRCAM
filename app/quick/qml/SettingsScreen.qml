// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// Settings: choose and connect a camera source (Connect / Refresh / Open RAW), the status message history (the
// legacy status box) and the tracking option. The rest of ThermalCameraGUI's sections come in plan 4.
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import IrcamUi

Rectangle {
    id: settings
    property LiveSession session
    property TrackingModel tracking
    property CaptureController captures
    property AlarmsModel alarms
    property PeriodicTriggers periodic
    property DataLogger logger
    property CameraConfigModel cameraConfig
    property HelpController help
    property CalibrationController calibration
    property ReferenceCheck referenceCheck
    property StatusLog statusLog
    property SourceCatalog sources
    property TrackerModel trackers
    color: Theme.charcoal

    component Heading: Text {
        color: Theme.lime
        font.family: Theme.labelFont
        font.pixelSize: 20
        font.weight: Font.Bold
        font.letterSpacing: 2
    }
    component Button2: Button {
        font.family: Theme.labelFont
        font.pixelSize: 15
        font.letterSpacing: 1
    }

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.topMargin: 56
        anchors.bottomMargin: 32
        contentWidth: width
        contentHeight: column.implicitHeight
        clip: true

        // Centred in the space beside the docked rail, at a readable width.
        Column {
            id: column
            objectName: "settingsContent"
            width: Math.min(flick.width - 48, 1000)
            x: (flick.width - width) / 2
            spacing: 16

            Text {
                text: "SETTINGS"
                color: Theme.text
                font.family: Theme.labelFont
                font.pixelSize: 40
                font.weight: Font.ExtraBold
                font.letterSpacing: 3
            }

            Heading { objectName: "settings.camera"; text: "CAMERA" }  // ConnectTCAMMenuButton: "Connect To A Thermal Camera"
            Row {
                spacing: 8
                ComboBox {
                    id: sourcesBox
                    objectName: "sources"
                    width: column.width - 260
                    model: settings.sources ? settings.sources.names : []
                    currentIndex: settings.sources ? settings.sources.preferredIndex : 0  // the last camera connected
                    font.family: Theme.numberFont
                    font.pixelSize: 12
                    // CameraSourceDropList_SelectedIndexChanged: choosing another source ends the connection (as
                    // Disconnect). Only another one: a ComboBox reports choosing the shown item again too.
                    property int heldIndex: -1
                    onCurrentIndexChanged: Qt.callLater(() => heldIndex = currentIndex)  // after any activated()
                    Component.onCompleted: heldIndex = currentIndex
                    onActivated: (index) => {
                        if (index !== heldIndex) settings.sources.disconnectFrom(settings.session, settings.statusLog);
                        heldIndex = index;
                    }
                }
                Button2 {
                    objectName: "connect"
                    text: "CONNECT"
                    // The original's PopUpDialog comes first (ConnectButton_Click), while not dismissed; OK connects.
                    onClicked: {
                        if (settings.help && settings.help.driverNoticeDue) driverNotice.open();
                        else settings.connectSource();
                    }
                }
                Button2 {
                    objectName: "disconnect"
                    text: "DISCONNECT"
                    enabled: settings.session !== null && settings.session.open
                    onClicked: settings.sources.disconnectFrom(settings.session, settings.statusLog)
                }
                Button2 {
                    objectName: "refresh"
                    text: "REFRESH"
                    onClicked: settings.sources.refresh()
                }
            }
            Text {
                objectName: "sourceProblem"
                visible: text.length > 0
                width: column.width
                wrapMode: Text.WordWrap
                text: settings.sources ? settings.sources.problem : ""
                color: "yellow"   // the legacy warning colour
                font.family: Theme.numberFont
                font.pixelSize: 12
            }
            Row {
                spacing: 8
                TextField {
                    id: rawPath
                    objectName: "rawPath"
                    width: column.width - 130
                    placeholderText: "RAW snapshot or recording (SnapShotRAW_*.png, RAWRecording_*.avi)"
                    font.family: Theme.numberFont
                    font.pixelSize: 12
                }
                Button2 {
                    objectName: "openRaw"
                    text: "OPEN RAW"
                    onClicked: rawPath.text.length > 0 ? settings.openFile(rawPath.text) : fileDialog.open()
                }
            }

            Heading { text: "DISPLAY" }
            Switch {
                objectName: "settings.clearView"
                text: "Clear view: less grain, crisp edges (display only: readings never change)"
                checked: settings.session ? settings.session.clearView : false
                onToggled: settings.session.clearView = checked
                font.family: Theme.numberFont
                font.pixelSize: 12
            }
            Row {
                spacing: 10
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Smoothing when Enhanced Resolution (X) is on"
                    color: Theme.text
                    font.family: Theme.numberFont
                    font.pixelSize: 12
                }
                ComboBox {
                    objectName: "smoothing"
                    width: 220
                    // index + 1 = render::Upscale (Bilinear, Bicubic, Lanczos3)
                    model: ["Bilinear (original)", "Bicubic", "Lanczos-3 (sharpest)"]
                    currentIndex: settings.session ? settings.session.smoothUpscaleMode - 1 : 0
                    onActivated: (index) => settings.session.smoothUpscaleMode = index + 1
                    font.family: Theme.numberFont
                    font.pixelSize: 12
                }
            }

            Heading { text: "TRACKING" }
            Switch {
                objectName: "exactTracking"
                text: "Exact tracking (original): no glide, no stickiness"
                checked: settings.trackers ? settings.trackers.exactTracking : false
                onToggled: settings.trackers.exactTracking = checked
                font.family: Theme.numberFont
                font.pixelSize: 12
            }

            Heading { text: "SMART TRACKING" }
            Row {
                spacing: 10
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Mode (Hottest: one target, locked until it leaves; All: up to ten; Moving: only moving things)"
                    color: Theme.text
                    font.family: Theme.numberFont
                    font.pixelSize: 12
                }
                ComboBox {
                    objectName: "settings.trackingMode"
                    model: ["Hottest", "All", "Moving"]
                    currentIndex: settings.tracking ? settings.tracking.mode : 0
                    onActivated: (index) => settings.tracking.mode = index
                }
            }
            Row {
                spacing: 10
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Preset (what counts as a target; no AI: it tunes, it does not recognise)"
                    color: Theme.text
                    font.family: Theme.numberFont
                    font.pixelSize: 12
                }
                ComboBox {
                    objectName: "settings.trackingPreset"
                    model: settings.tracking ? settings.tracking.presetNames : []
                    currentIndex: settings.tracking ? settings.tracking.preset : 0
                    onActivated: (index) => settings.tracking.preset = index
                }
            }
            Row {
                spacing: 10
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Sensitivity: warmer than the room by " +
                          (settings.tracking ? (settings.tracking.sensitivity > 0 ? settings.tracking.sensitivity : settings.tracking.presetWarmth).toFixed(1) : "-") + " °C"
                    color: Theme.text
                    font.family: Theme.numberFont
                    font.pixelSize: 12
                }
                Slider {
                    objectName: "settings.trackingSensitivity"
                    from: 0.3
                    to: 10.0
                    stepSize: 0.1
                    value: settings.tracking ? (settings.tracking.sensitivity > 0 ? settings.tracking.sensitivity : settings.tracking.presetWarmth) : 1.5
                    onMoved: settings.tracking.sensitivity = value
                }
            }
            // Custom's own limits (remembered between runs).
            Row {
                objectName: "settings.trackingCustom"
                visible: settings.tracking ? settings.tracking.preset === settings.tracking.customPreset : false
                spacing: 10
                component Field: Text {
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.text
                    font.family: Theme.numberFont
                    font.pixelSize: 12
                }
                function store() {
                    const t = settings.tracking;
                    t.setCustom(t.customWarmth, minArea.value, maxArea.value, minTemp.value, maxTemp.value);
                }
                Field { text: "Size (px)" }
                SpinBox {
                    id: minArea
                    objectName: "settings.customMinArea"
                    from: 1
                    to: 20000
                    value: settings.tracking ? settings.tracking.customMinArea : 4
                    editable: true
                    onValueModified: parent.store()
                }
                Field { text: "to" }
                SpinBox {
                    id: maxArea
                    objectName: "settings.customMaxArea"
                    from: 1
                    to: 50000
                    value: settings.tracking ? settings.tracking.customMaxArea : 8000
                    editable: true
                    onValueModified: parent.store()
                }
                Field { text: "Temperature (°C)" }
                SpinBox {
                    id: minTemp
                    objectName: "settings.customMinTemp"
                    from: -40
                    to: 600
                    value: settings.tracking ? Math.max(-40, settings.tracking.customMinTemp) : -40
                    editable: true
                    onValueModified: parent.store()
                }
                Field { text: "to" }
                SpinBox {
                    id: maxTemp
                    objectName: "settings.customMaxTemp"
                    from: -40
                    to: 600
                    value: settings.tracking ? Math.min(600, settings.tracking.customMaxTemp) : 600
                    editable: true
                    onValueModified: parent.store()
                }
            }

            // Snapshots, the temperature file and recording (the original's ThermalCameraGUI snapshot and recording
            // settings; captures design 2026-12-12).
            // ThermalCameraGUI's "Thermal Camera Configuration": enabled while a camera is connected
            // (RMH_ThermalViewer_EnableCameraConfigurationControls). The boxes are applied by SET only.
            Heading { objectName: "settings.cameraConfig"; text: "THERMAL CAMERA CONFIGURATION" }
            // ADR-045: the P2's emissivity, reflected temperature and atmosphere in the radiance domain (physics);
            // off, the original's formula (on the P2 a lower emissivity then lowers the reading).
            Switch {
                objectName: "settings.radiometricModel"
                text: "Physical temperature model (emissivity in radiance, as thermography does it). Off: the original's formula"
                checked: settings.session ? settings.session.radiometricModel : true
                onToggled: settings.session.radiometricModel = checked
                font.family: Theme.numberFont
                font.pixelSize: 12
            }
            Column {
                id: configGrid
                spacing: 6
                enabled: settings.cameraConfig !== null && settings.cameraConfig.enabled
                readonly property var cc: settings.cameraConfig
                readonly property string unit: cc ? cc.unit : "°C"
                Row {
                    spacing: 12
                    Small { text: "Temperature Correction [" + configGrid.unit + "]:"; width: 250 }
                    DecimalSpin {
                        objectName: "settings.cameraConfig.correction"
                        enabled: configGrid.enabled
                        from: -100000
                        to: 100000
                        stepSize: 50
                        width: 140
                        value: configGrid.cc ? Math.round(configGrid.cc.correction * 100) : 0
                        onCommitted: (v) => configGrid.cc.correction = v
                    }
                }
                Row {
                    spacing: 12
                    Small { text: "Ambient Temperature [" + configGrid.unit + "]:"; width: 250 }
                    DecimalSpin {
                        objectName: "settings.cameraConfig.ambient"
                        enabled: configGrid.enabled
                        from: configGrid.cc ? Math.round(configGrid.cc.temperatureMin * 100) : -2000
                        to: configGrid.cc ? Math.round(configGrid.cc.temperatureMax * 100) : 8500
                        stepSize: 50
                        width: 140
                        value: configGrid.cc ? Math.round(configGrid.cc.ambient * 100) : 2510
                        onCommitted: (v) => configGrid.cc.ambient = v
                    }
                }
                Row {
                    spacing: 12
                    Small { text: "Reflected Temperature [" + configGrid.unit + "]:"; width: 250 }
                    DecimalSpin {
                        objectName: "settings.cameraConfig.reflected"
                        enabled: configGrid.enabled
                        from: configGrid.cc ? Math.round(configGrid.cc.temperatureMin * 100) : -2000
                        to: configGrid.cc ? Math.round(configGrid.cc.temperatureMax * 100) : 8500
                        stepSize: 50
                        width: 140
                        value: configGrid.cc ? Math.round(configGrid.cc.reflected * 100) : 2510
                        onCommitted: (v) => configGrid.cc.reflected = v
                    }
                }
                Row {
                    spacing: 12
                    Small { text: "Surrounding Humidity [%];"; width: 250 }
                    DecimalSpin {
                        objectName: "settings.cameraConfig.humidity"
                        enabled: configGrid.enabled
                        from: 0
                        to: 100
                        stepSize: 1
                        width: 140
                        value: configGrid.cc ? Math.round(configGrid.cc.humidity * 100) : 45
                        onCommitted: (v) => configGrid.cc.humidity = v
                    }
                }
                Row {
                    spacing: 12
                    Small { text: "Object Surface Emissivity:"; width: 250 }
                    DecimalSpin {
                        objectName: "settings.cameraConfig.emissivity"
                        enabled: configGrid.enabled
                        from: 1
                        to: 100
                        stepSize: 1
                        width: 140
                        value: configGrid.cc ? Math.round(configGrid.cc.emissivity * 100) : 98
                        onCommitted: (v) => configGrid.cc.emissivity = v
                    }
                }
                Row {
                    spacing: 12
                    Small { text: "Surface Distance [Meters]:"; width: 250 }
                    DecimalSpin {  // 0.1 m steps: the physical model takes the distance as it is (D2)
                        objectName: "settings.cameraConfig.distance"
                        enabled: configGrid.enabled
                        decimals: 1
                        from: 1
                        to: 1000
                        stepSize: 1
                        width: 140
                        value: configGrid.cc ? Math.round(configGrid.cc.distance * 10) : 10
                        onCommitted: (v) => configGrid.cc.distance = v
                    }
                }
            }
            Row {
                spacing: 10
                Button2 {
                    objectName: "settings.cameraConfig.read"
                    text: "READ"
                    enabled: configGrid.enabled
                    onClicked: settings.cameraConfig.read()
                }
                Button2 {
                    objectName: "settings.cameraConfig.set"
                    text: "SET"
                    enabled: configGrid.enabled
                    onClicked: settings.cameraConfig.set()
                }
                Button2 {
                    objectName: "settings.cameraConfig.recover"
                    text: "RECOVER DEFAULTS"
                    enabled: configGrid.enabled
                    onClicked: settings.cameraConfig.recoverDefaults()
                }
            }

            // The camera checked against a thermometer (ADR-051): the port's own.
            Heading { objectName: "settings.reference"; text: "CHECK AGAINST A THERMOMETER" }
            Column {
                id: referenceColumn
                spacing: 8
                readonly property ReferenceCheck check: settings.referenceCheck
                component Note: Text {  // not Small: that one is for rows (it centres itself)
                    color: Theme.text
                    font.family: Theme.numberFont
                    font.pixelSize: 12
                }
                Note {
                    width: column.width
                    wrapMode: Text.WordWrap
                    lineHeight: 1.3
                    text: "Makes every reading more accurate. 1. Set the emissivity and distance above for what you look at (black tape: 0.95), press SET. " +
                          "2. Point the middle of the picture at it. 3. Type its true temperature and press ADD. " +
                          "Once is enough; a second one at least 15 °C hotter or colder is better still."
                }
                Row {
                    spacing: 10
                    Small { text: "The thermometer says" }
                    DecimalSpin {
                        id: thermometer
                        objectName: "settings.reference.thermometer"
                        property real typed: 37
                        from: -10000
                        to: 100000
                        stepSize: 10
                        width: 140
                        value: Math.round(typed * 100)
                        onCommitted: (v) => typed = v
                    }
                    Small { text: configGrid.unit }
                    Button2 {
                        objectName: "settings.reference.add"
                        text: referenceColumn.check && referenceColumn.check.measuring ? "MEASURING…" : "ADD"
                        enabled: referenceColumn.check !== null && referenceColumn.check.available && !referenceColumn.check.measuring
                        onClicked: referenceColumn.check.add(thermometer.typed)
                    }
                    Button2 {
                        objectName: "settings.reference.removeLast"
                        text: "REMOVE LAST"
                        enabled: referenceColumn.check !== null && referenceColumn.check.points.length > 0
                        onClicked: referenceColumn.check.removeLast()
                    }
                    Button2 {
                        objectName: "settings.reference.clear"
                        text: "CLEAR"
                        enabled: referenceColumn.check !== null && referenceColumn.check.points.length > 0
                        onClicked: referenceColumn.check.clear()
                    }
                }
                Repeater {
                    model: referenceColumn.check ? referenceColumn.check.points : []
                    Note {
                        required property int index
                        required property var modelData
                        objectName: "settings.reference.point." + (index + 1)
                        text: (index + 1) + ".  thermometer " + modelData.thermometer + ",  camera " + modelData.camera
                    }
                }
                Switch {
                    objectName: "settings.reference.enabled"
                    visible: referenceColumn.check !== null && referenceColumn.check.points.length > 0
                    text: "Use this correction"
                    checked: referenceColumn.check ? referenceColumn.check.enabled : true
                    onToggled: referenceColumn.check.enabled = checked
                    font.family: Theme.numberFont
                    font.pixelSize: 12
                }
                Note {
                    objectName: "settings.reference.summary"
                    color: Theme.lime
                    text: referenceColumn.check ? referenceColumn.check.summary : ""
                }
            }

            // ThermalCameraGUI's "Thermal Camera Calibration Settings" (AutoCalMenuButton): the automatic shutter and
            // temperature-drift-based calibrations (a camera connected) and the internal camera temperatures.
            Heading { objectName: "settings.calibration"; text: "THERMAL CAMERA CALIBRATION" }
            Column {
                id: calibrationColumn
                spacing: 6
                readonly property CalibrationController cal: settings.calibration
                readonly property bool connected: cal !== null && cal.connected
                component Toggle: Button2 {
                    property bool on: false
                    background: Rectangle {
                        implicitWidth: 260
                        implicitHeight: 34
                        color: Theme.panel
                        border.width: 2
                        border.color: parent.on ? "lime" : Theme.line
                        opacity: parent.enabled ? 1 : 0.4
                    }
                }
                Small { text: "Press The Button To Enable periodic Shutter Calibration."; width: 520; anchors.verticalCenter: undefined }
                Row {
                    spacing: 12
                    Toggle {
                        objectName: "settings.autoShutter"
                        text: "AUTO SHUTTER CALIBRATION"
                        enabled: calibrationColumn.connected
                        on: calibrationColumn.cal !== null && calibrationColumn.cal.autoShutter
                        onClicked: calibrationColumn.cal.toggleAutoShutter()
                    }
                    Small { text: "Auto Calibration Period [Sec]:"; width: 270; anchors.verticalCenter: parent.verticalCenter }
                    DecimalSpin {
                        objectName: "settings.autoShutterPeriod"
                        from: 500
                        to: 60000
                        stepSize: 50
                        width: 140
                        value: calibrationColumn.cal ? Math.round(calibrationColumn.cal.autoPeriod * 100) : 1000
                        onCommitted: (v) => calibrationColumn.cal.autoPeriod = v
                    }
                }
                Small {
                    text: "Press The Button To Enable Thermal Camera Sensor Drift Based Calibration."
                    width: 520
                    anchors.verticalCenter: undefined
                }
                Row {
                    spacing: 12
                    Toggle {
                        objectName: "settings.driftCalibration"
                        text: "DRIFT BASED CALIBRATION"
                        enabled: calibrationColumn.connected
                        on: calibrationColumn.cal !== null && calibrationColumn.cal.driftCalibration
                        onClicked: calibrationColumn.cal.toggleDriftCalibration()
                    }
                    Small {
                        text: "Maximum Drift Temperature [" + (settings.session ? settings.session.unit : "°C") + "]:"
                        width: 270
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    DecimalSpin {
                        objectName: "settings.driftSetPoint"
                        decimals: 3  // SensorDriftCalUpDown: DecimalPlaces 3, 0.05-1000, step 0.5
                        from: 50
                        to: 1000000
                        stepSize: 500
                        width: 140
                        value: calibrationColumn.cal ? Math.round(calibrationColumn.cal.driftSetPoint * 1000) : 1000
                        onCommitted: (v) => calibrationColumn.cal.driftSetPoint = v
                    }
                }
                Row {
                    spacing: 16
                    Button2 {
                        objectName: "settings.readInternalTemps"
                        text: "READ INTERNAL CAMERA TEMPERATURES"
                        enabled: settings.session !== null && settings.session.open
                        onClicked: calibrationColumn.cal.readInternalTemperatures()
                    }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        Small { anchors.verticalCenter: undefined; objectName: "settings.detectorTemp"; text: calibrationColumn.cal ? calibrationColumn.cal.detectorText : "" }
                        Small { anchors.verticalCenter: undefined; objectName: "settings.coreTemp"; text: calibrationColumn.cal ? calibrationColumn.cal.coreText : "" }
                        Small { anchors.verticalCenter: undefined; objectName: "settings.shutterTemp"; text: calibrationColumn.cal ? calibrationColumn.cal.shutterText : "" }
                    }
                }
            }

            Heading { objectName: "settings.captures"; text: "CAPTURES" }
            component CaptureField: Text {
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.text
                font.family: Theme.numberFont
                font.pixelSize: 12
            }
            Row {
                spacing: 10
                CaptureField {
                    objectName: "settings.snapshotFolder"
                    text: "Snapshots and temperature files: " + (settings.captures ? settings.captures.snapshotFolder : "-")
                }
                Button2 {
                    objectName: "settings.chooseSnapshotFolder"
                    text: "CHANGE"
                    onClicked: snapshotDialog.open()
                }
            }
            Row {
                spacing: 10
                CaptureField {
                    objectName: "settings.recordingFolder"
                    text: "Recordings: " + (settings.captures ? settings.captures.recordingFolder : "-")
                }
                Button2 {
                    objectName: "settings.chooseRecordingFolder"
                    text: "CHANGE"
                    onClicked: recordingDialog.open()
                }
            }
            FolderDialog {
                id: snapshotDialog
                title: "Snapshot folder"
                currentFolder: settings.captures ? settings.captures.folderUrl(settings.captures.snapshotFolder) : ""
                onAccepted: settings.captures.chooseSnapshotFolder(settings.captures.localPath(selectedFolder))
                onRejected: settings.captures.chooseSnapshotFolder("")
            }
            FolderDialog {
                id: recordingDialog
                title: "Recording folder"
                currentFolder: settings.captures ? settings.captures.folderUrl(settings.captures.recordingFolder) : ""
                onAccepted: settings.captures.chooseRecordingFolder(settings.captures.localPath(selectedFolder))
                onRejected: settings.captures.chooseRecordingFolder("")
            }
            Switch {
                objectName: "settings.includeColourBar"
                text: "Include the colour bar in snapshots and As seen recordings"
                checked: settings.captures ? settings.captures.includeColourBar : true
                onToggled: settings.captures.includeColourBar = checked
                font.family: Theme.numberFont
                font.pixelSize: 12
            }
            Switch {
                objectName: "settings.rawSnapshot"
                text: "Save a RAW sensor snapshot with each snapshot (opens for analysis later)"
                checked: settings.captures ? settings.captures.rawSnapshot : true
                onToggled: settings.captures.rawSnapshot = checked
                font.family: Theme.numberFont
                font.pixelSize: 12
            }
            Switch {
                objectName: "settings.rawRecording"
                text: "Save a RAW analysis recording with each recording"
                enabled: settings.captures ? !settings.captures.recording : true
                checked: settings.captures ? settings.captures.rawRecording : true
                onToggled: settings.captures.rawRecording = checked
                font.family: Theme.numberFont
                font.pixelSize: 12
            }
            Row {
                spacing: 10
                CaptureField { text: "Recording frame rate (frames per second)" }
                SpinBox {
                    objectName: "settings.recordingFps"
                    from: 1
                    to: 25
                    value: settings.captures ? settings.captures.recordingFps : 25
                    onValueModified: settings.captures.recordingFps = value
                }
            }
            Row {
                spacing: 10
                CaptureField { text: "Recorded video" }
                ComboBox {
                    objectName: "settings.recordedView"
                    width: 420
                    model: ["Clean: the thermal picture only (as the original)", "As seen: the live screen with its markers and boxes"]
                    currentIndex: settings.captures ? settings.captures.recordedView : 0
                    onActivated: (index) => settings.captures.recordedView = index
                }
            }
            Row {
                spacing: 10
                CaptureField { text: "Temperature file separator" }
                ComboBox {
                    objectName: "settings.csvDelimiter"
                    model: settings.captures ? settings.captures.csvDelimiterNames : []
                    currentIndex: settings.captures ? settings.captures.csvDelimiter : 0
                    onActivated: (index) => settings.captures.csvDelimiter = index
                }
            }
            Row {
                spacing: 10
                CaptureField {
                    text: settings.captures && settings.captures.screenRecorders.length > 0 ? "Screen recorder (V)"
                                                                                           : "Screen recorder (V): none installed, V names your desktop's shortcut"
                }
                ComboBox {
                    objectName: "settings.screenRecorder"
                    visible: settings.captures !== null && settings.captures.screenRecorders.length > 0
                    model: settings.captures ? settings.captures.screenRecorders : []
                    currentIndex: settings.captures ? settings.captures.screenRecorder : 0
                    onActivated: (index) => settings.captures.screenRecorder = index
                }
            }

            // Temperature alarms, periodic triggers and data logging (the original's ThermalCameraGUI sub-menus;
            // alarms-logging design 2026-12-13).
            component Small: Text {
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.text
                font.family: Theme.numberFont
                font.pixelSize: 12
            }
            component TempSpin: DecimalSpin {
                from: -20000
                to: 100000
                stepSize: 10
                width: 104
            }
            Heading { objectName: "settings.alarms"; text: "TEMPERATURE ALARMS" }
            Repeater {
                model: 5
                Row {
                    id: alarmRow
                    required property int index
                    readonly property var a: settings.alarms ? settings.alarms.alarms[index] : ({})
                    spacing: 8
                    CheckBox {
                        objectName: "settings.alarm" + alarmRow.index + ".enabled"
                        text: "Alarm " + (alarmRow.index + 1)
                        checked: alarmRow.a.enabled === true
                        onToggled: settings.alarms.set(alarmRow.index, "enabled", checked)
                        font.family: Theme.numberFont
                        font.pixelSize: 12
                    }
                    ComboBox {
                        objectName: "settings.alarm" + alarmRow.index + ".source"
                        width: 150
                        model: settings.alarms ? settings.alarms.sourceNames : []
                        currentIndex: alarmRow.a.source !== undefined ? alarmRow.a.source : 0
                        onActivated: (i) => settings.alarms.set(alarmRow.index, "source", i)
                    }
                    ComboBox {
                        objectName: "settings.alarm" + alarmRow.index + ".type"
                        width: 90
                        model: settings.alarms ? settings.alarms.typeNames : []
                        currentIndex: alarmRow.a.type !== undefined ? alarmRow.a.type : 0
                        onActivated: (i) => settings.alarms.set(alarmRow.index, "type", i)
                    }
                    Small { text: "Low" }
                    TempSpin {
                        objectName: "settings.alarm" + alarmRow.index + ".low"
                        value: Math.round((alarmRow.a.low !== undefined ? alarmRow.a.low : 10) * 100)
                        onCommitted: (v) => settings.alarms.set(alarmRow.index, "low", v)
                    }
                    Small { text: "High" }
                    TempSpin {
                        objectName: "settings.alarm" + alarmRow.index + ".high"
                        value: Math.round((alarmRow.a.high !== undefined ? alarmRow.a.high : 60) * 100)
                        onCommitted: (v) => settings.alarms.set(alarmRow.index, "high", v)
                    }
                    ComboBox {
                        objectName: "settings.alarm" + alarmRow.index + ".action"
                        width: 170
                        model: settings.alarms ? settings.alarms.actionNames : []
                        currentIndex: alarmRow.a.action !== undefined ? alarmRow.a.action : 0
                        onActivated: (i) => settings.alarms.set(alarmRow.index, "action", i)
                    }
                    Small {
                        objectName: "settings.alarm" + alarmRow.index + ".status"
                        width: 80
                        text: alarmRow.a.status || ""
                        color: alarmRow.a.triggered ? "#ff3030" : Theme.text
                    }
                    Button2 {
                        objectName: "settings.alarm" + alarmRow.index + ".reset"
                        text: "RESET"
                        width: 64
                        // Lit while its action has run (the original's lime border): RESET lets it run again.
                        highlighted: alarmRow.a.executed === true
                        onClicked: settings.alarms.reset(alarmRow.index)
                    }
                }
            }
            Row {
                spacing: 14
                CheckBox {
                    objectName: "settings.alarmSound"
                    text: "Sound while an alarm is triggered"
                    checked: settings.alarms ? settings.alarms.sound : false
                    onToggled: settings.alarms.sound = checked
                    font.family: Theme.numberFont
                    font.pixelSize: 12
                }
                Button2 {
                    objectName: "settings.alarmSoundTest"
                    text: "TEST SOUND"
                    onClicked: settings.alarms.testSound()
                }
                CheckBox {
                    objectName: "settings.alarmTriggerEvents"
                    text: "Run the alarms' actions, every"
                    checked: settings.alarms ? settings.alarms.triggerEvents : false
                    onToggled: settings.alarms.triggerEvents = checked
                    font.family: Theme.numberFont
                    font.pixelSize: 12
                }
                DecimalSpin {
                    objectName: "settings.alarmTriggerInterval"
                    from: 10
                    to: 720000
                    stepSize: 10
                    suffix: " s"
                    value: settings.alarms ? Math.round(settings.alarms.triggerInterval * 100) : 100
                    onCommitted: (v) => settings.alarms.triggerInterval = v
                }
            }

            Heading { objectName: "settings.periodic"; text: "PERIODIC TRIGGERS (P)" }
            Repeater {
                model: 5
                Row {
                    id: periodicRow
                    required property int index
                    readonly property var e: settings.periodic ? settings.periodic.events[index] : ({})
                    spacing: 8
                    CheckBox {
                        objectName: "settings.periodic" + periodicRow.index + ".enabled"
                        text: "Event " + (periodicRow.index + 1)
                        checked: periodicRow.e.enabled === true
                        onToggled: settings.periodic.set(periodicRow.index, "enabled", checked)
                        font.family: Theme.numberFont
                        font.pixelSize: 12
                    }
                    ComboBox {
                        objectName: "settings.periodic" + periodicRow.index + ".function"
                        width: 190
                        enabled: periodicRow.e.enabled !== true  // locked while enabled, as the original
                        model: settings.periodic ? settings.periodic.functionNames : []
                        currentIndex: periodicRow.e.function !== undefined ? periodicRow.e.function : 0
                        onActivated: (i) => settings.periodic.set(periodicRow.index, "function", i)
                    }
                    Small { text: "every" }
                    SpinBox {
                        objectName: "settings.periodic" + periodicRow.index + ".interval"
                        enabled: periodicRow.e.enabled !== true
                        from: 1
                        to: 100000
                        editable: true
                        value: periodicRow.e.interval !== undefined ? periodicRow.e.interval : 5
                        onValueModified: settings.periodic.set(periodicRow.index, "interval", value)
                    }
                    Small { text: "s" }
                    CheckBox {
                        objectName: "settings.periodic" + periodicRow.index + ".disableAfter"
                        enabled: periodicRow.e.enabled !== true
                        text: "Disable after triggering"
                        checked: periodicRow.e.disableAfter === true
                        onToggled: settings.periodic.set(periodicRow.index, "disableAfter", checked)
                        font.family: Theme.numberFont
                        font.pixelSize: 12
                    }
                }
            }
            Small {
                anchors.verticalCenter: undefined
                text: settings.periodic && settings.periodic.running ? "The periodic trigger timer is running (P to stop)."
                                                                      : "Start the timer with P or the Periodic Trigger tool (live view running)."
                color: Theme.dim
            }

            Heading { objectName: "settings.logging"; text: "DATA SETS AND LOGGING (the plot and the log share the ten sets; M start, N stop)" }
            Row {
                spacing: 10
                Small {
                    objectName: "settings.logFolder"
                    text: "Data logging files: " + (settings.logger ? settings.logger.folder : "-")
                }
                Button2 {
                    objectName: "settings.chooseLogFolder"
                    text: "CHANGE"
                    onClicked: logDialog.open()
                }
            }
            FolderDialog {
                id: logDialog
                title: "Data logging folder"
                currentFolder: settings.logger && settings.captures ? settings.captures.folderUrl(settings.logger.folder) : ""
                onAccepted: settings.logger.chooseFolder(settings.captures.localPath(selectedFolder))
                onRejected: settings.logger.chooseFolder("")
            }
            Row {
                spacing: 8
                Small { text: "Interval" }
                DecimalSpin {
                    objectName: "settings.logInterval"
                    from: 4
                    to: 720000
                    suffix: " s"
                    value: settings.logger ? Math.round(settings.logger.interval * 100) : 4
                    onCommitted: (v) => settings.logger.interval = v
                }
                Small { text: "Duration" }
                SpinBox {
                    objectName: "settings.logHours"
                    from: 0
                    to: 719
                    editable: true
                    value: settings.logger ? settings.logger.durationHours : 0
                    onValueModified: settings.logger.setDuration(value, settings.logger.durationMinutes, settings.logger.durationSeconds)
                }
                Small { text: "h" }
                SpinBox {
                    objectName: "settings.logMinutes"
                    from: 0
                    to: 59
                    editable: true
                    value: settings.logger ? settings.logger.durationMinutes : 1
                    onValueModified: settings.logger.setDuration(settings.logger.durationHours, value, settings.logger.durationSeconds)
                }
                Small { text: "m" }
                SpinBox {
                    objectName: "settings.logSeconds"
                    from: 0
                    to: 59
                    editable: true
                    value: settings.logger ? settings.logger.durationSeconds : 0
                    onValueModified: settings.logger.setDuration(settings.logger.durationHours, settings.logger.durationMinutes, value)
                }
                Small { text: "s     Separator" }
                ComboBox {
                    objectName: "settings.logDelimiter"
                    model: settings.captures ? settings.captures.csvDelimiterNames : []
                    currentIndex: settings.logger ? settings.logger.csvDelimiter : 0
                    onActivated: (i) => settings.logger.csvDelimiter = i
                }
            }
            Grid {
                columns: 2
                columnSpacing: 24
                rowSpacing: 4
                Repeater {
                    model: 10
                    Row {
                        id: setRow
                        required property int index
                        readonly property var d: settings.logger ? settings.logger.sets[index] : ({})
                        spacing: 8
                        CheckBox {
                            objectName: "settings.logSet" + setRow.index + ".enabled"
                            text: "Data set " + (setRow.index + 1)
                            checked: setRow.d.enabled === true
                            onToggled: settings.logger.setSet(setRow.index, "enabled", checked)
                            font.family: Theme.numberFont
                            font.pixelSize: 12
                        }
                        ComboBox {
                            objectName: "settings.logSet" + setRow.index + ".source"
                            width: 190
                            model: settings.logger ? settings.logger.sourceNames : []
                            currentIndex: setRow.d.source !== undefined ? setRow.d.source : 0
                            onActivated: (i) => settings.logger.setSet(setRow.index, "source", i)
                        }
                        // DataSetNColorPanel: the plot line's colour (a colour dialog), and DataSetNUpDown: its width.
                        Rectangle {
                            id: swatch
                            objectName: "settings.logSet" + setRow.index + ".color"
                            signal chosen(var c)
                            width: 34
                            height: 22
                            anchors.verticalCenter: parent.verticalCenter
                            color: setRow.d.color !== undefined ? setRow.d.color : "red"
                            border.color: Theme.dim
                            onChosen: (c) => settings.logger.setSet(setRow.index, "color", c)
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: colourDialog.open()
                            }
                            ColorDialog {
                                id: colourDialog
                                title: "Data set " + (setRow.index + 1) + " colour"
                                selectedColor: swatch.color
                                onAccepted: swatch.chosen(selectedColor)
                            }
                        }
                        SpinBox {
                            objectName: "settings.logSet" + setRow.index + ".width"
                            from: 1
                            to: 5
                            width: 90
                            value: setRow.d.width !== undefined ? setRow.d.width : 1
                            onValueModified: settings.logger.setSet(setRow.index, "width", value)
                        }
                    }
                }
            }
            Row {
                spacing: 10
                Button2 {
                    objectName: "settings.logStart"
                    text: "START LOGGING"
                    onClicked: settings.logger.start()
                }
                Button2 {
                    objectName: "settings.logStop"
                    text: "STOP"
                    onClicked: settings.logger.stop()
                }
                Small {
                    text: settings.logger && settings.logger.running ? "Logging: " + settings.logger.elapsedSeconds.toFixed(1) + " s" : ""
                    color: Theme.lime
                }
            }

            Heading { text: "STATUS" }
            Rectangle {
                width: column.width
                height: 260
                color: Theme.panel
                border.color: Theme.line
                ListView {
                    id: history
                    objectName: "statusHistory"
                    anchors.fill: parent
                    anchors.margins: 10
                    clip: true
                    model: ListModel { id: lines }
                    delegate: Text {
                        required property string message   // not "text": that would shadow Text.text
                        required property string colour
                        text: message
                        color: colour
                        font.family: Theme.numberFont
                        font.pixelSize: 12
                    }
                    onCountChanged: positionViewAtEnd()
                }
            }
        }
    }

    function openFile(path) {
        sources.setOpenedFile(path);
        sources.refresh();
        sources.connectTo(sources.names.length - 1, session, statusLog);
    }

    FileDialog {
        id: fileDialog
        title: "Open a RAW snapshot or recording"
        nameFilters: ["RAW files (SnapShotRAW_*.png RAWRecording_*.avi)", "All files (*)"]
        onAccepted: {
            settings.sources.setOpenedFileUrl(selectedFile);  // the path conversion is done in C++ (Windows drive letters)
            settings.sources.refresh();
            settings.sources.connectTo(settings.sources.names.length - 1, settings.session, settings.statusLog);
        }
    }

    function reload() {
        lines.clear();
        const all = statusLog.snapshot();
        for (let i = 0; i < all.length; i++) lines.append({ message: all[i].text, colour: all[i].colour });
    }
    Component.onCompleted: reload()
    Connections {
        target: settings.statusLog
        function onLineWritten(text, type) { lines.append({ message: text, colour: String(settings.statusLog.colourOf(type)) }); }
        function onCleared() { lines.clear(); }
    }

    function connectSource() { settings.sources.connectTo(sourcesBox.currentIndex, settings.session, settings.statusLog) }

    DriverNotice {
        id: driverNotice
        help: settings.help
        onAccepted: settings.connectSource()
    }
}

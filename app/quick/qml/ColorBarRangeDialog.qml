// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The original's ColorBarRangeDialog ("Set ColorBar Temperature Ranges:"): the colour bar's manual maximum and
// minimum (−1000..1000, 2 decimals, in the unit), Apply (keeps it open) and OK; both reset the wheel offsets and set
// the range (ViewOptions::setManualRange). Opened with the frame's current maximum and minimum.
import QtQuick
import QtQuick.Controls
import IrcamUi

Dialog {
    id: dialog
    objectName: "colorBarRangeDialog"
    title: "Set ColorBar Temperature Ranges:"
    modal: false
    anchors.centerIn: parent
    property ViewOptions options
    property LiveSession session
    property string unit: "°C"
    function openWith(maxT, minT, unitText) {
        unit = unitText;
        // UpdateColorBarTempRangeDialogValues: out of the boxes' range, the original's message and 50 / 20.
        if (maxT > 1000 || maxT < -1000 || minT > 1000 || minT < -1000) {
            if (options) options.rangeValuesOutOfRange();
            maxT = 50;
            minT = 20;
        }
        maxBox.value = Math.round(maxT * 100);
        minBox.value = Math.round(minT * 100);
        open();
    }
    // TempUnitCButton_Click (and F / K): while shown, the dialog takes the new unit's maximum and minimum.
    Connections {
        target: dialog.session
        function onStateChanged() {
            if (dialog.visible && dialog.session && dialog.session.unit !== dialog.unit && dialog.options)
                dialog.openWith(dialog.options.frameMaximum(), dialog.options.frameMinimum(), dialog.session.unit);
        }
    }
    function apply() { if (options) options.setManualRange(maxBox.value / 100, minBox.value / 100) }
    component Box: SpinBox {
        editable: true
        from: -100000
        to: 100000
        stepSize: 10
        width: 150
        validator: RegularExpressionValidator { regularExpression: /^\s*-?\d*([.,]\d{0,2})?\s*$/ }
        textFromValue: (v, locale) => (v / 100).toFixed(2)
        valueFromText: (t, locale) => { const n = parseFloat(String(t).replace(",", ".")); return isNaN(n) ? value : Math.round(n * 100) }
    }
    Column {
        spacing: 8
        Text { text: "Set The Desired Maximum And Minimum\nTemperature Ranges For The ColorBar"; color: Theme.text; font.family: Theme.numberFont; font.pixelSize: 13 }
        Row {
            spacing: 8
            Text { width: 230; anchors.verticalCenter: parent.verticalCenter; text: "ColorBar Max Temperature Range:"; color: Theme.text; font.family: Theme.numberFont; font.pixelSize: 12 }
            Box { id: maxBox; objectName: "colorBarRangeDialog.max" }
            Text { anchors.verticalCenter: parent.verticalCenter; text: dialog.unit; color: Theme.text; font.pixelSize: 12 }
        }
        Row {
            spacing: 8
            Text { width: 230; anchors.verticalCenter: parent.verticalCenter; text: "ColorBar Min Temperature Range:"; color: Theme.text; font.family: Theme.numberFont; font.pixelSize: 12 }
            Box { id: minBox; objectName: "colorBarRangeDialog.min" }
            Text { anchors.verticalCenter: parent.verticalCenter; text: dialog.unit; color: Theme.text; font.pixelSize: 12 }
        }
        Row {
            spacing: 10
            Button { objectName: "colorBarRangeDialog.apply"; text: "Apply"; onClicked: dialog.apply() }
            Button { objectName: "colorBarRangeDialog.ok"; text: "OK"; onClicked: { dialog.apply(); dialog.close(); } }
        }
    }
}

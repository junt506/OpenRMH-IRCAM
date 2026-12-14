// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The original's InputValueDialog ("Please Enter A Value"): two information lines, one value (2 decimals) within a
// range, Apply (keeps it open) and OK. openFor() fills it; `applied(value)` gives the value to the caller.
import QtQuick
import QtQuick.Controls
import IrcamUi

Dialog {
    id: dialog
    objectName: "valueDialog"
    title: "Please Enter A Value"
    modal: false
    anchors.centerIn: parent
    property var onValue: null  // function(value)
    function openFor(info1, info2, min, max, value, callback) {
        infoOne.text = info1;
        infoTwo.text = info2;
        spin.from = Math.round(min * 100);
        spin.to = Math.round(max * 100);
        spin.value = Math.round(value * 100);
        onValue = callback;
        open();
    }
    function apply() { if (onValue) onValue(spin.value / 100) }
    Column {
        spacing: 8
        Text { id: infoOne; objectName: "valueDialog.info1"; color: Theme.text; font.family: Theme.numberFont; font.pixelSize: 13 }
        Text { id: infoTwo; objectName: "valueDialog.info2"; color: Theme.dim; font.family: Theme.numberFont; font.pixelSize: 12 }
        SpinBox {
            id: spin
            objectName: "valueDialog.value"
            editable: true
            stepSize: 10  // InputValueUpDown->Increment 0.1
            width: 160
            validator: RegularExpressionValidator { regularExpression: /^\s*-?\d*([.,]\d{0,2})?\s*$/ }
            textFromValue: (v, locale) => (v / 100).toFixed(2)
            valueFromText: (t, locale) => { const n = parseFloat(String(t).replace(",", ".")); return isNaN(n) ? value : Math.round(n * 100) }
        }
        Row {
            spacing: 10
            Button { objectName: "valueDialog.apply"; text: "Apply"; onClicked: dialog.apply() }
            Button { objectName: "valueDialog.ok"; text: "OK"; onClicked: { dialog.apply(); dialog.close(); } }
        }
    }
}

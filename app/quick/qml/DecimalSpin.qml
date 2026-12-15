// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// Two decimals in an integer SpinBox (value x 100), as the original's NumericUpDowns. The text takes a '.' or
// a ',' and an optional unit suffix (the default integer validator refused the '.': "36.5" became 365).
// What is typed stays as typed while the field has focus, and is committed (committed()) on Enter or when
// the focus leaves; the arrows and the wheel commit at once. KDE's desktop style sets the value on every
// keystroke and would otherwise turn "3" into "3.00" before the "6" (and set the alarm to 3 meanwhile).
import QtQuick
import QtQuick.Controls

SpinBox {
    id: decimal
    property string suffix: ""
    property int decimals: 2  // value = number x 10^decimals
    readonly property real factor: Math.pow(10, decimals)  // not "scale": that is every Item's own
    signal committed(real v)
    readonly property bool typing: contentItem ? contentItem.activeFocus : false
    function parse(t) {
        const n = parseFloat(String(t).replace(",", ".").replace(/[^0-9.\-]/g, ""))
        return isNaN(n) ? NaN : Math.round(n * decimal.factor)
    }
    readonly property var formatted: (v, locale) => (v / decimal.factor).toFixed(decimal.decimals) + suffix
    readonly property var keepTyped: (v, locale) => decimal.parse(contentItem.text) === v ? contentItem.text : formatted(v, locale)
    editable: true
    validator: RegularExpressionValidator {
        // The number, then optionally the field's own suffix (" s", " °C"): what it shows must be acceptable as typed.
        regularExpression: new RegExp("^\\s*-?\\d*([.,]\\d{0," + decimal.decimals + "})?\\s*("
                                      + decimal.suffix.trim().replace(/[.*+?^${}()|[\]\\]/g, "\\$&") + ")?\\s*$")
    }
    textFromValue: typing ? keepTyped : formatted
    valueFromText: (t, locale) => {
        const n = decimal.parse(t)
        return isNaN(n) ? value : n
    }
    onValueModified: if (!typing || contentItem.text === formatted(value, locale)) committed(value / factor)
    Connections {
        target: decimal.contentItem
        function onEditingFinished() {
            const n = decimal.parse(decimal.contentItem.text)
            if (!isNaN(n)) decimal.committed(Math.min(Math.max(n, decimal.from), decimal.to) / decimal.factor)
        }
    }
}

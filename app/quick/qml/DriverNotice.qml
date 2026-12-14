// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The original's PopUpDialog ("Information"), shown before Connect while not dismissed: the TOPDON driver notice
// with OK and "Dont Show This Message Again". The TCView drivers exist on Windows only, so the port shows it there.
// `accepted` (OK) continues the connect.
import QtQuick
import QtQuick.Controls
import IrcamUi

Dialog {
    id: dialog
    objectName: "driverNotice"
    property HelpController help
    title: "Information"
    modal: true
    anchors.centerIn: parent
    closePolicy: Popup.NoAutoClose
    Column {
        spacing: 12
        Text {
            text: dialog.help ? dialog.help.driverNotice : ""
            color: Theme.text
            font.family: Theme.numberFont
            font.pixelSize: 13
        }
        CheckBox {
            objectName: "driverNotice.dontShow"
            text: "Dont Show This Message Again"
            checked: dialog.help ? dialog.help.driverNoticeDismissed : false
            onToggled: if (dialog.help) dialog.help.driverNoticeDismissed = checked
        }
        Button {
            objectName: "driverNotice.ok"
            text: "OK"
            onClicked: dialog.accept()
        }
    }
}

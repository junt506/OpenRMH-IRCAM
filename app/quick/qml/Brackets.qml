// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The lime viewfinder corner brackets.
import QtQuick
import IrcamUi

Item {
    id: brackets
    property int inset: 14
    property int size: 26
    property int thickness: 2

    component Corner: Item {
        property bool atRight: false
        property bool atBottom: false
        width: brackets.size
        height: brackets.size
        x: atRight ? brackets.width - brackets.inset - width : brackets.inset
        y: atBottom ? brackets.height - brackets.inset - height : brackets.inset
        Rectangle { width: parent.width; height: brackets.thickness; color: Theme.lime; y: parent.atBottom ? parent.height - height : 0 }
        Rectangle { width: brackets.thickness; height: parent.height; color: Theme.lime; x: parent.atRight ? parent.width - width : 0 }
    }
    Corner {}
    Corner { atRight: true }
    Corner { atBottom: true }
    Corner { atRight: true; atBottom: true }
}

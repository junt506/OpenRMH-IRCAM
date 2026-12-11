// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The A1 Viewfinder look (design §5.1): charcoal and lime, bundled fonts, short spring-style motion.
pragma Singleton
import QtQuick

QtObject {
    readonly property color charcoal: "#141513"
    readonly property color panel: "#1c1d1a"
    readonly property color line: "#2c2e29"
    readonly property color lime: "#d4ff3a"
    readonly property color text: "#e9ebe4"
    readonly property color dim: "#9aa08f"
    readonly property string labelFont: "Big Shoulders Display"
    readonly property string numberFont: "Martian Mono"
    readonly property int fast: 160     // every animation completes in <= 300 ms
    readonly property int normal: 260
}

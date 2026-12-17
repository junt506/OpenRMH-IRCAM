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

    // The controls' colours, on every window: Qt Quick Controls otherwise takes the desktop's, and on a light one the
    // switches' texts were dark on the dark pages.
    readonly property Palette controls: Palette {
        window: "#141513"
        windowText: "#e9ebe4"
        base: "#1c1d1a"
        alternateBase: "#2a2c27"
        text: "#e9ebe4"
        button: "#2a2c27"
        buttonText: "#e9ebe4"
        brightText: "#ffffff"
        placeholderText: "#9aa08f"
        toolTipBase: "#1c1d1a"
        toolTipText: "#e9ebe4"
        highlight: "#d4ff3a"
        highlightedText: "#141513"
        accent: "#d4ff3a"
        link: "#d4ff3a"
        light: "#3c3f38"
        midlight: "#3c3f38"
        mid: "#3c3f38"
        dark: "#0c0d0b"
        shadow: "#000000"
        disabled.windowText: "#6a6f62"
        disabled.text: "#6a6f62"
        disabled.buttonText: "#6a6f62"
    }
}

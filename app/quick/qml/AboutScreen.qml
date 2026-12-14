// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// The About screen (about design 2026-12-14): the original's WelcomeScreen ("About And General Information", docked
// from AboutMenuButton) with the author's splash picture, website and Discord links, and the user guide button
// (UserGuideButton: the manual PDF in the program folder, opened in the desktop's PDF viewer).
import QtQuick
import QtQuick.Controls
import IrcamUi

Item {
    id: screen
    objectName: "aboutScreen"
    property HelpController help

    Flickable {
        anchors.fill: parent
        anchors.margins: 24
        contentHeight: column.height
        clip: true
        Column {
            id: column
            width: parent.width
            spacing: 14
            Text {
                text: "ABOUT AND GENERAL INFORMATION"
                color: Theme.text
                font.family: Theme.labelFont
                font.pixelSize: 22
                font.letterSpacing: 3
            }
            Image {
                objectName: "about.splashImage"
                source: "qrc:/images/splash.png"
                sourceSize.width: 1000  // not the whole 2510 px picture
                width: Math.min(column.width, 1000)
                height: width * 1504 / 2510
                fillMode: Image.PreserveAspectFit
                asynchronous: true
            }
            Text {
                text: "Visit My Website: <a href=\"https://rmg-engineering.com/\">https://rmg-engineering.com/</a>"
                      + "<br>Any Questions Or Suggestions?<br>Visit My Discord Server:"
                textFormat: Text.StyledText
                linkColor: Theme.lime
                color: Theme.text
                font.family: Theme.numberFont
                font.pixelSize: 16
                onLinkActivated: (link) => screen.help.openLink(link)
                HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
            }
            Text {
                objectName: "about.discordLink"
                text: "<a href=\"https://discord.gg/3zq3zXFA8B\">https://discord.gg/3zq3zXFA8B</a>"
                textFormat: Text.StyledText
                linkColor: Theme.lime
                font.family: "Arial"
                font.pixelSize: 20
                font.bold: true
                onLinkActivated: (link) => screen.help.openLink(link)
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
            Button {
                objectName: "about.userGuide"
                text: "USER GUIDE"
                font.family: Theme.numberFont
                onClicked: screen.help.openUserGuide("")
            }
            Text {  // the status lines are not on this screen
                objectName: "about.guideMessage"
                visible: text.length > 0
                width: column.width
                wrapMode: Text.WordWrap
                text: screen.help ? screen.help.guideMessage : ""
                color: "yellow"  // the legacy warning colour
                font.family: Theme.numberFont
                font.pixelSize: 12
            }
            Text {
                width: column.width
                wrapMode: Text.WordWrap
                text: "IRCAM Thermal Viewer by Rune Mark Hansen. Cross-platform port: OpenRMH-IRCAM (MIT)."
                color: Theme.dim
                font.family: Theme.numberFont
                font.pixelSize: 12
            }
        }
    }
}

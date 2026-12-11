// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// ircam-viewfinder: the Qt Quick main interface.
#include <QGuiApplication>
#include <QQuickWindow>
#include <QtQml/qqmlextensionplugin.h>

#include "viewfinder_app.h"

Q_IMPORT_QML_PLUGIN(IrcamUiPlugin)

int main(int argc, char** argv) {
    ircam::app::ViewfinderApp::configureGraphics();
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("OpenRMH-IRCAM"));
    ircam::app::ViewfinderApp viewfinder;
    if (!viewfinder.load()) return 1;
    viewfinder.window()->showMaximized();
    return QGuiApplication::exec();
}

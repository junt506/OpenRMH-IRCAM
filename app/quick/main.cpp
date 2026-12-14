// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// ircam-viewfinder: the Qt Quick main interface.
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QtQml/qqmlextensionplugin.h>

#include "session_store.h"
#include "viewfinder_app.h"

Q_IMPORT_QML_PLUGIN(IrcamUiPlugin)

int main(int argc, char** argv) {
    ircam::app::ViewfinderApp::configureGraphics();
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("OpenRMH-IRCAM"));
    // The Windows original's saved session (Documents/IRCAMApplicationPreset.txt), before the app's parts read their
    // settings: only when the port has none of its own yet.
    ircam::app::SessionStore::importLegacy(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    // The original's splash (SplashScreen, 3 s), over the main window as it opens.
    QQmlApplicationEngine splash;
    splash.loadFromModule("IrcamUi", "Splash");
    ircam::app::ViewfinderApp viewfinder;
    if (!viewfinder.load()) return 1;
    viewfinder.window()->showMaximized();
    for (QObject* o : splash.rootObjects())
        if (auto* w = qobject_cast<QWindow*>(o)) w->raise();
    return QGuiApplication::exec();
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// ircam-viewer: the Qt application of the OpenRMH-IRCAM port (Phase 4).

#include <QApplication>
#include <QSurfaceFormat>

#include "main_window.h"

int main(int argc, char** argv) {
    QSurfaceFormat format;
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setSwapInterval(1);  // pace on vsync (handover §7)
    QSurfaceFormat::setDefaultFormat(format);
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("IRCAM Thermal Viewer"));
    QApplication::setOrganizationName(QStringLiteral("OpenRMH-IRCAM"));
    ircam::app::MainWindow window;
    window.showMaximized();  // MainGUI's WindowState::Maximized
    return app.exec();
}

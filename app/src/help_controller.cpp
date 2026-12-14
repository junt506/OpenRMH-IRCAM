// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "help_controller.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QUrl>

#include "status_log.h"

namespace ircam::app {

HelpController::HelpController(StatusLog* log, QObject* parent) : QObject(parent), log_(log) {
    dismissed_ = QSettings().value(QStringLiteral("help/driverNoticeDismissed"), false).toBool();
}

bool HelpController::openUserGuide(const QString& folder) {
    const QString dir = folder.isEmpty() ? QCoreApplication::applicationDirPath() : folder;
    const QString path = QDir(dir).filePath(QStringLiteral("IRCAMSoftwareManual.pdf"));
    if (QFileInfo::exists(path) && QDesktopServices::openUrl(QUrl::fromLocalFile(path))) return true;
    if (log_)
        log_->writeLine("Error: The User Manual (IRCAMSoftwareManual.pdf In The Program Folder) Could Not Be Opened - The File Is "
                        "Missing Or No PDF Viewer Is Installed.",
                        StatusType::Error);
    return false;
}

bool HelpController::openLink(const QString& url) { return QDesktopServices::openUrl(QUrl(url)); }

void HelpController::setDriverNoticeDismissed(bool on) {
    dismissed_ = on;
    QSettings().setValue(QStringLiteral("help/driverNoticeDismissed"), on);
    emit changed();
}

bool HelpController::showDriverNotice(bool windows, bool dismissed) { return windows && !dismissed; }

bool HelpController::driverNoticeDue() const {
#ifdef _WIN32
    return showDriverNotice(true, dismissed_);
#else
    return showDriverNotice(false, dismissed_);
#endif
}

QString HelpController::driverNoticeText() {  // GlobalVariables::TOPDONCameraInformationString
    return QStringLiteral(
        "PLEASE NOTE!\nIf You Are Connecting To A TOPDON Or P2/Pro Camera And Have The TCView\nSoftware Drivers Installed, You Will "
        "Need To Uninstall The TOPDON Drivers\nTo Use Your TOPDON Or P2/Pro Camera With This Software!\n The Driver Can Be Uninstalled "
        "From Windows Device Manager.");
}

}  // namespace ircam::app

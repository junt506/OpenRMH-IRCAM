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
    manualFolder_ = QCoreApplication::applicationDirPath();
}

bool HelpController::openUserGuide(const QString& folder) {
    const QString dir = folder.isEmpty() ? manualFolder_ : folder;
    const QString path = QDir(dir).filePath(QStringLiteral("IRCAMSoftwareManual.pdf"));
    if (QFileInfo::exists(path) && QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
        if (!guideMessage_.isEmpty()) {
            guideMessage_.clear();
            emit changed();
        }
        return true;
    }
    const QString error = QStringLiteral(
        "Error: The User Manual (IRCAMSoftwareManual.pdf In The Program Folder) Could Not Be Opened - The File Is Missing Or No PDF "
        "Viewer Is Installed.");
    const QString online =
        QStringLiteral("The User Manual Is Also Available At: https://github.com/Cyclotronic/OpenRMH-IRCAM/tree/main/docs/manual");
    if (log_) {
        log_->writeLine(error.toStdString(), StatusType::Error);
        log_->writeLine(online.toStdString(), StatusType::Normal);
    }
    guideMessage_ = error + QLatin1Char('\n') + online;
    emit changed();
    return false;
}

bool HelpController::openLink(const QString& url) { return QDesktopServices::openUrl(QUrl(url)); }

void HelpController::setDriverNoticeDismissed(bool on) {
    dismissed_ = on;
    QSettings().setValue(QStringLiteral("help/driverNoticeDismissed"), on);
    emit changed();
}

bool HelpController::showDriverNotice(bool windows, bool dismissed) { return windows && !dismissed; }

void HelpController::setWindowsPlatform(bool windows) {
    windows_ = windows;
    emit changed();
}

QString HelpController::driverNoticeText() {  // GlobalVariables::TOPDONCameraInformationString
    return QStringLiteral(
        "PLEASE NOTE!\nIf You Are Connecting To A TOPDON Or P2/Pro Camera And Have The TCView\nSoftware Drivers Installed, You Will "
        "Need To Uninstall The TOPDON Drivers\nTo Use Your TOPDON Or P2/Pro Camera With This Software!\n The Driver Can Be Uninstalled "
        "From Windows Device Manager.");
}

}  // namespace ircam::app

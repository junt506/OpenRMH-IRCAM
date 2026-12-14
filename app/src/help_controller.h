// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The original's about, user guide and driver notice (about design 2026-12-14): UserGuideButton_Click (the manual
// "IRCAMSoftwareManual.pdf" in the program folder, in the desktop's PDF viewer), the PopUpDialog shown before Connect
// (TOPDONCameraInformationString, "Dont Show This Message Again" remembered as the session's index 76) and the About
// screen's links. UI-neutral.
#pragma once

#include <QObject>
#include <QString>

namespace ircam::app {

class StatusLog;

class HelpController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool driverNoticeDismissed READ driverNoticeDismissed WRITE setDriverNoticeDismissed NOTIFY changed)
    Q_PROPERTY(bool driverNoticeDue READ driverNoticeDue NOTIFY changed)  // before Connect, on this platform
    Q_PROPERTY(QString driverNotice READ driverNoticeText CONSTANT)
    Q_PROPERTY(QString guideMessage READ guideMessage NOTIFY changed)  // the user guide's failure, for the About screen
public:
    explicit HelpController(StatusLog* log, QObject* parent = nullptr);

    // RMH_Winforms_OpenPDFWithDefaultViewer("IRCAMSoftwareManual.pdf") in folder (else manualFolder()).
    Q_INVOKABLE bool openUserGuide(const QString& folder = QString());
    QString manualFolder() const { return manualFolder_; }  // the program's folder by default
    void setManualFolder(const QString& folder) { manualFolder_ = folder; }
    QString guideMessage() const { return guideMessage_; }
    Q_INVOKABLE bool openLink(const QString& url);  // linkLabel1_LinkClicked

    bool driverNoticeDismissed() const { return dismissed_; }
    void setDriverNoticeDismissed(bool on);  // PopUpDontShowChechBox_CheckedChanged
    bool driverNoticeDue() const { return showDriverNotice(windows_, dismissed_); }
    void setWindowsPlatform(bool windows);  // the platform the notice is for (settable for tests)
    static bool showDriverNotice(bool windows, bool dismissed);  // the TCView drivers exist on Windows only
    static QString driverNoticeText();

signals:
    void changed();

private:
    StatusLog* log_;
    bool dismissed_ = false;
    QString manualFolder_;
    QString guideMessage_;
#ifdef _WIN32
    bool windows_ = true;
#else
    bool windows_ = false;
#endif
};

}  // namespace ircam::app

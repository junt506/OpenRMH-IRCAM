// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// About, the user guide and the driver notice (about design 2026-12-14).
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include "help_controller.h"
#include "status_log.h"

using ircam::app::HelpController;
using ircam::app::StatusLog;

class TestHelp : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("ircam-tests"));
        QCoreApplication::setApplicationName(QStringLiteral("help"));
    }
    void init() { QSettings().clear(); }

    void missingManualWritesTheOriginalError() {  // UserGuideButton_Click
        StatusLog log;
        HelpController h(&log);
        QTemporaryDir dir;  // no manual there
        QVERIFY(!h.openUserGuide(dir.path()));
        const auto lines = log.lines();
        QCOMPARE(lines[lines.size() - 2].text,
                 QStringLiteral("Error: The User Manual (IRCAMSoftwareManual.pdf In The Program Folder) Could Not Be Opened - The File Is "
                                "Missing Or No PDF Viewer Is Installed."));
        QCOMPARE(lines[lines.size() - 2].type, ircam::StatusType::Error);
    }

    // Final review fixes (2026-12-14).
    void missingManualGivesTheOnlineCopyAndAVisibleMessage() {  // MainGUI.h: the second line, Normal
        StatusLog log;
        HelpController h(&log);
        QTemporaryDir dir;
        h.setManualFolder(dir.path());
        QVERIFY(!h.openUserGuide());
        const auto lines = log.lines();
        QCOMPARE(lines[lines.size() - 2].text.left(27), QStringLiteral("Error: The User Manual (IRC"));
        QCOMPARE(lines.last().text,
                 QStringLiteral("The User Manual Is Also Available At: https://github.com/Cyclotronic/OpenRMH-IRCAM/tree/main/docs/manual"));
        QCOMPARE(lines.last().type, ircam::StatusType::Normal);
        // Shown on the About screen too (the status lines are not visible there).
        QVERIFY(h.guideMessage().startsWith(QStringLiteral("Error: The User Manual")));
        QVERIFY(h.guideMessage().contains(QStringLiteral("https://github.com/Cyclotronic/OpenRMH-IRCAM/tree/main/docs/manual")));
    }

    void theManualFolderDefaultsToTheProgramFolder() {
        StatusLog log;
        HelpController h(&log);
        QCOMPARE(h.manualFolder(), QCoreApplication::applicationDirPath());
    }

    void theNoticeIsDueOnWindowsUntilDismissed() {
        StatusLog log;
        HelpController h(&log);
        h.setWindowsPlatform(true);  // the platform, settable for tests
        QVERIFY(h.driverNoticeDue());
        h.setDriverNoticeDismissed(true);
        QVERIFY(!h.driverNoticeDue());
        h.setWindowsPlatform(false);
        h.setDriverNoticeDismissed(false);
        QVERIFY(!h.driverNoticeDue());
    }

    void driverNoticeAsTheOriginal() {  // ConnectButton_Click: PopUpDialogForm unless "Dont Show This Message Again"
        StatusLog log;
        HelpController h(&log);
        QCOMPARE(HelpController::driverNoticeText(),
                 QStringLiteral("PLEASE NOTE!\nIf You Are Connecting To A TOPDON Or P2/Pro Camera And Have The TCView\nSoftware Drivers "
                                "Installed, You Will Need To Uninstall The TOPDON Drivers\nTo Use Your TOPDON Or P2/Pro Camera With This "
                                "Software!\n The Driver Can Be Uninstalled From Windows Device Manager."));
        QVERIFY(HelpController::showDriverNotice(true, false));   // Windows, not dismissed
        QVERIFY(!HelpController::showDriverNotice(false, false)); // elsewhere: TCView drivers are Windows-only
        QVERIFY(!HelpController::showDriverNotice(true, true));
        QVERIFY(!h.driverNoticeDismissed());
        h.setDriverNoticeDismissed(true);
        HelpController again(&log);  // remembered (session index 76)
        QVERIFY(again.driverNoticeDismissed());
    }
};

QTEST_MAIN(TestHelp)
#include "test_help.moc"

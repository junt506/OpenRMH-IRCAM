// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Camera access (Phase 8, handover §12: the first-run permission check): a camera that cannot be opened for lack of
// permission raises a notice with a fix that installs the udev rule through pkexec. Tests never run pkexec.
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include "camera_access.h"
#include "status_log.h"

using ircam::app::CameraAccess;

class TestCameraAccess : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void permissionErrorsAreRecognised() {
        QVERIFY(CameraAccess::isPermissionError(QStringLiteral("open /dev/video2: Permission denied")));
        QVERIFY(CameraAccess::isPermissionError(QStringLiteral("libusb_open: LIBUSB_ERROR_ACCESS")));
        QVERIFY(!CameraAccess::isPermissionError(QStringLiteral("open /dev/video2: No such device")));
        QVERIFY(!CameraAccess::isPermissionError(QStringLiteral("Error: Could Not Connect To The Selected Thermal Camera!")));
    }

    void aPermissionFailureRaisesTheNotice() {
        ircam::app::StatusLog log;
        CameraAccess access(&log);
        QVERIFY(!access.needed());
        access.report(QStringLiteral("VIDIOC_QUERYCAP: No such device"));
        QVERIFY(!access.needed());  // another failure: no notice
        access.report(QStringLiteral("open /dev/video2: Permission denied"));
        QVERIFY(access.needed());
        QCOMPARE(access.detail(), QStringLiteral("open /dev/video2: Permission denied"));
        access.dismiss();
        QVERIFY(!access.needed());
    }

    void theFixInstallsTheRuleThroughPkexec() {
#ifndef __linux__
        QSKIP("the fix is for Linux");
#endif
        ircam::app::StatusLog log;
        CameraAccess access(&log);
        QString program;
        QStringList args;
        access.setRunnerForTest([&](const QString& p, const QStringList& a) {
            program = p;
            args = a;
            return 0;
        });
        access.report(QStringLiteral("libusb_open: LIBUSB_ERROR_ACCESS"));
        access.fix();
        QCOMPARE(program, QStringLiteral("/usr/bin/pkexec"));
        QVERIFY(args.join(QLatin1Char(' ')).contains(QStringLiteral("/etc/udev/rules.d/70-openrmh-ircam.rules")));
        QVERIFY(args.join(QLatin1Char(' ')).contains(QStringLiteral("udevadm control --reload-rules")));
        // The rule is in the command root runs (not a file another program could change before root reads it).
        QFile shipped(QStringLiteral(IRCAM_SOURCE_DIR "/packaging/linux/70-openrmh-ircam.rules"));
        QVERIFY(shipped.open(QIODevice::ReadOnly));
        QVERIFY(args.join(QLatin1Char(' ')).contains(QString::fromUtf8(shipped.readAll())));
        QCOMPARE(args.first(), QStringLiteral("/bin/sh"));
        // The script works: run as this user against a temporary folder instead of /etc/udev/rules.d (udevadm stubbed),
        // with a umask that would let others write: the rule is written whole, then moved in, 0644, nothing left over.
        QVERIFY(args.at(2).startsWith(QStringLiteral("umask 022")));
        QTemporaryDir dir;
        // Only the command line changes (the rule's own comments mention udevadm and /etc/udev/rules.d too).
        const QString full = args.at(2);
        QString command = full.section(QLatin1Char('\n'), 0, 0);
        const QString body = full.section(QLatin1Char('\n'), 1);
        command.replace(QStringLiteral("&& udevadm control --reload-rules && udevadm trigger --subsystem-match=usb --subsystem-match=video4linux"),
                        QStringLiteral("&& true"));
        QVERIFY(!command.contains(QStringLiteral("udevadm")));
        command.replace(QStringLiteral("/etc/udev/rules.d"), dir.path());
        const QString script = command + QLatin1Char('\n') + body;
        QCOMPARE(QProcess::execute(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), QStringLiteral("umask 000; ") + script}), 0);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden), QStringList{QStringLiteral("70-openrmh-ircam.rules")});
        QFile written(dir.filePath(QStringLiteral("70-openrmh-ircam.rules")));
        QCOMPARE(written.permissions() & (QFileDevice::WriteGroup | QFileDevice::WriteOther), QFileDevice::Permissions());
        QVERIFY(written.open(QIODevice::ReadOnly));
        shipped.seek(0);
        QCOMPARE(written.readAll(), shipped.readAll());
        QVERIFY(!access.needed());
        QVERIFY(log.lines().last().text.contains(QStringLiteral("Unplug")));
    }

    void aSecondFixWaitsForTheFirst() {
#ifndef __linux__
        QSKIP("the fix is for Linux");
#endif
        ircam::app::StatusLog log;
        CameraAccess access(&log);
        int runs = 0;
        bool busyMeanwhile = false;
        access.setRunnerForTest([&](const QString&, const QStringList&) {
            runs++;
            busyMeanwhile = access.busy();
            access.fix();  // a second click while the password is asked: ignored
            return 0;
        });
        access.report(QStringLiteral("open /dev/video0: Permission denied"));
        access.fix();
        QCOMPARE(runs, 1);
        QVERIFY(busyMeanwhile);
        QVERIFY(!access.busy());
    }

    void aCancelledFixKeepsTheNotice() {
#ifndef __linux__
        QSKIP("the fix is for Linux");
#endif
        ircam::app::StatusLog log;
        CameraAccess access(&log);
        access.setRunnerForTest([](const QString&, const QStringList&) { return 126; });  // pkexec: not authorised
        access.report(QStringLiteral("open /dev/video0: Permission denied"));
        access.fix();
        QVERIFY(access.needed());
        QVERIFY(log.lines().last().text.contains(QStringLiteral("Could Not")));
    }
};

QTEST_MAIN(TestCameraAccess)
#include "test_camera_access.moc"

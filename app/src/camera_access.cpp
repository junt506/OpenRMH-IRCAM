// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "camera_access.h"

#include <QFile>
#include <QProcess>

#include "status_log.h"

namespace ircam::app {
namespace {

const QString kInstalled = QStringLiteral("/etc/udev/rules.d/70-openrmh-ircam.rules");
const QString kPackaged = QStringLiteral("/usr/lib/udev/rules.d/70-openrmh-ircam.rules");  // the RPM's

}  // namespace

CameraAccess::CameraAccess(StatusLog* log, QObject* parent) : QObject(parent), log_(log) {}

bool CameraAccess::isPermissionError(const QString& error) {
    return error.contains(QLatin1String("Permission denied")) || error.contains(QLatin1String("LIBUSB_ERROR_ACCESS")) ||
           error.contains(QLatin1String("Operation not permitted"));
}

bool CameraAccess::ruleInstalled() const { return QFile::exists(kInstalled) || QFile::exists(kPackaged); }

void CameraAccess::report(const QString& error) {
    if (!isPermissionError(error)) return;
    needed_ = true;
    detail_ = error;
    emit changed();
}

void CameraAccess::dismiss() {
    if (!needed_) return;
    needed_ = false;
    emit changed();
}

void CameraAccess::fix() {
#ifdef __linux__
    QFile rule(QStringLiteral(":/packaging/70-openrmh-ircam.rules"));
    if (!rule.open(QIODevice::ReadOnly)) return;
    QString text = QString::fromUtf8(rule.readAll());
    if (!text.endsWith(QLatin1Char('\n'))) text += QLatin1Char('\n');  // the end marker on a line of its own
    // Root writes the rule from the command itself (a here-document), not from a file another program of the user's
    // could change before root reads it; then reloads the rules and replays the devices.
    const QString script = QStringLiteral("cat > %1 <<'OPENRMH_RULE_END'\n%2OPENRMH_RULE_END\n"
                                          "chmod 0644 %1 && udevadm control --reload-rules && udevadm trigger")
                               .arg(kInstalled, text);
    const QStringList args{QStringLiteral("/bin/sh"), QStringLiteral("-c"), script};
    const auto finished = [this](int code) {
        if (code == 0) {
            needed_ = false;
            emit changed();
            if (log_)
                log_->writeLine("Camera Access Has Been Fixed: Unplug The Thermal Camera, Plug It In Again And Press Connect.",
                                StatusType::Success);
        } else if (log_) {
            log_->writeLine("Could Not Install The Camera Rule (Cancelled Or Not Allowed).", StatusType::Error);
        }
    };
    if (runner_) {
        finished(runner_(QStringLiteral("pkexec"), args));
        return;
    }
    auto* process = new QProcess(this);
    connect(process, &QProcess::finished, this, [process, finished](int code, QProcess::ExitStatus status) {
        finished(status == QProcess::NormalExit ? code : -1);
        process->deleteLater();
    });
    connect(process, &QProcess::errorOccurred, this, [process, finished](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;  // pkexec missing
        finished(-1);
        process->deleteLater();
    });
    process->start(QStringLiteral("pkexec"), args);
#endif
}

}  // namespace ircam::app

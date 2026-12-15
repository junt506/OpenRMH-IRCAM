// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Camera access (Phase 8, handover §12: the first-run permission check). A camera that could not be opened for lack of
// permission (the video node, or libusb for the vendor-controlled models) raises a notice; its fix installs
// packaging/linux/70-openrmh-ircam.rules (built in) into /etc/udev/rules.d through pkexec, which asks for the user's
// password, then reloads the rules. When the rule is already installed the notice says to replug the camera instead.
#pragma once

#include <functional>

#include <QObject>
#include <QString>
#include <QStringList>

namespace ircam::app {

class StatusLog;

class CameraAccess : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool needed READ needed NOTIFY changed)
    Q_PROPERTY(QString detail READ detail NOTIFY changed)
    Q_PROPERTY(bool ruleInstalled READ ruleInstalled NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)  // the password is being asked
public:
    explicit CameraAccess(StatusLog* log, QObject* parent = nullptr);

    static bool isPermissionError(const QString& error);
    bool needed() const { return needed_; }
    QString detail() const { return detail_; }
    bool ruleInstalled() const;
    bool busy() const { return busy_; }

    Q_INVOKABLE void report(const QString& error);  // a failed connect: a notice when it was the permission
    Q_INVOKABLE void fix();                         // installs the rule through pkexec
    Q_INVOKABLE void dismiss();

    // Tests: runs the command instead of a process (program, arguments) -> exit code.
    using Runner = std::function<int(const QString&, const QStringList&)>;
    void setRunnerForTest(Runner runner) { runner_ = std::move(runner); }

signals:
    void changed();

private:
    StatusLog* log_;
    bool needed_ = false, busy_ = false;
    QString detail_;
    Runner runner_;
};

}  // namespace ircam::app

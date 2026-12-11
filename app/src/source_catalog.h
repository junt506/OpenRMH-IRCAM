// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The camera sources the Settings page offers (the synthetic P2, the cameras the platform backend finds, an opened
// RAW file) and connecting one to a LiveSession, with the legacy status messages.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

#include "live_session.h"
#include "status_log.h"

namespace ircam::app {

class SourceCatalog : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList names READ names NOTIFY changed)
public:
    explicit SourceCatalog(QObject* parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE void refresh();
    const QStringList& names() const { return names_; }
    const QStringList& keys() const { return keys_; }  // "synthetic", "v4l2:<id>", "directshow:<id>", "file:<path>"
    Q_INVOKABLE void setOpenedFile(const QString& path) { openedFile_ = path; }

    // As choosing an entry and pressing Connect. On success writes "Thermal Camera Is Connected And Ready."
    bool connect(int index, LiveSession& session, StatusLog& log, QString* error = nullptr);

    // For QML: connect, and on failure write the error to the log as the legacy app does.
    Q_INVOKABLE bool connectTo(int index, ircam::app::LiveSession* session, ircam::app::StatusLog* log);

    void addForTest(const QString& name, const QString& key);

signals:
    void changed();

private:
    QStringList names_, keys_;
    QString openedFile_;
};

}  // namespace ircam::app

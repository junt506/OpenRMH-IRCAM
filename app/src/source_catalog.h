// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The camera sources the Settings page offers (the synthetic P2, the cameras the platform backend finds, an opened
// RAW file) and connecting one to a LiveSession, with the legacy status messages.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>

#include "live_session.h"
#include "status_log.h"

namespace ircam::app {

class SourceCatalog : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList names READ names NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(int preferredIndex READ preferredIndex NOTIFY changed)  // the last camera connected, else the first real one
public:
    explicit SourceCatalog(QObject* parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE void refresh();
    int preferredIndex() const;
    // ThermalCameraGUI's saved camera (session index 1), by key: that source if listed, else the first real camera, else 0.
    static int preferredIndex(const QStringList& keys, const QString& saved);
    const QStringList& names() const { return names_; }
    const QStringList& keys() const { return keys_; }  // "synthetic", "v4l2:<id>", "directshow:<id>", "file:<path>"
    Q_INVOKABLE void setOpenedFile(const QString& path) { openedFile_ = path; }
    // From a file dialog: the local path, with a drive letter kept as Windows writes it ("file:///C:/x.png" is
    // "C:/x.png", as QUrl::toLocalFile gives on Windows; the same on every platform, so it is testable).
    Q_INVOKABLE void setOpenedFileUrl(const QUrl& url);
    // Open a RAW snapshot or recording directly (the Captures screen): as choosing it with Open RAW, then Connect.
    Q_INVOKABLE bool openFile(const QString& path, ircam::app::LiveSession* session, ircam::app::StatusLog* log);
    // The viewfinder opens recordings paused on frame 0, as the original's Recording Analysis mode with its playback
    // controls; the Widgets viewer, which has none, keeps playing them.
    void setRecordingsStartPaused(bool on) { recordingsStartPaused_ = on; }

    // As choosing an entry and pressing Connect. On success writes "Thermal Camera Is Connected And Ready."
    bool connect(int index, LiveSession& session, StatusLog& log, QString* error = nullptr);

    // For QML: connect, and on failure write the error to the log as the legacy app does.
    Q_INVOKABLE bool connectTo(int index, ircam::app::LiveSession* session, ircam::app::StatusLog* log);
    // DisconnectButton_Click / CameraSourceDropList_SelectedIndexChanged (RMH_ThermalViewer_HandleSellectedDeviceOrModeChange):
    // the stream stopped and the camera closed, with the original's line when one was connected.
    Q_INVOKABLE void disconnectFrom(ircam::app::LiveSession* session, ircam::app::StatusLog* log);

    // After refresh(): why a camera that is on USB is not offered, or empty. (A video-class device no driver claimed:
    // the computer sees it, but its video could not start, typically a cable signal problem.)
    const QString& problem() const { return problem_; }

    void addForTest(const QString& name, const QString& key);
    void setSysRootForTest(const QString& root) { sysRoot_ = root; }

signals:
    void changed();
    void connectFailed(const QString& error);  // a connect that failed, with the backend's reason (camera access)

private:
    QStringList names_, keys_;
    QString openedFile_;
    QString problem_;
    QString sysRoot_ = QStringLiteral("/sys");
    bool recordingsStartPaused_ = false;
};

}  // namespace ircam::app

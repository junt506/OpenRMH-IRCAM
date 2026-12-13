// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Captures screen's list (playback design 2026-12-13): what the app saved in the snapshot and recording folders
// (snapshots, RAW snapshots, recordings, RAW recordings, temperature files), newest first. Refreshed when the folders
// change and after each save. UI-neutral; the screen opens RAW files for analysis and the rest with the desktop's apps.
#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QTimer>
#include <QVariantMap>
#include <QVector>

namespace ircam::app {

class CaptureController;

class CapturesModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { NameRole = Qt::UserRole + 1, PathRole, KindRole, RawRole, SizeRole, ModifiedRole };

    explicit CapturesModel(CaptureController* captures, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(rows_.size()); }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantMap get(int row) const;  // {name, path, kind, raw, size, modified}; empty out of range
    Q_INVOKABLE static bool openExternally(const QString& path);  // the desktop's app for the file
    Q_INVOKABLE static bool showInFolder(const QString& path);    // the folder holding it

    // "snapshot", "rawSnapshot", "recording", "rawRecording", "temperatures", or empty for anything else.
    static QString kindOf(const QString& fileName);

signals:
    void countChanged();

private:
    struct Row {
        QString name, path, kind;
        qint64 size = 0;
        QDateTime modified;
    };
    CaptureController* captures_;
    QVector<Row> rows_;
    QTimer refreshTimer_;
};

}  // namespace ircam::app

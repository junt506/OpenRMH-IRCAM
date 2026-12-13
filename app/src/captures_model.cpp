// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "captures_model.h"

#include <algorithm>

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QUrl>

#include "capture_controller.h"

namespace ircam::app {

CapturesModel::CapturesModel(CaptureController* captures, QObject* parent) : QAbstractListModel(parent), captures_(captures) {
    // Coalesced: one scan after a burst (a snapshot and its RAW snapshot, a spin box being stepped).
    refreshTimer_.setSingleShot(true);
    refreshTimer_.setInterval(0);
    connect(&refreshTimer_, &QTimer::timeout, this, &CapturesModel::refresh);
    connect(captures_, &CaptureController::settingsChanged, &refreshTimer_, qOverload<>(&QTimer::start));
    connect(captures_, &CaptureController::captured, &refreshTimer_, qOverload<>(&QTimer::start));
}

QString CapturesModel::kindOf(const QString& name) {
    // The original's names: SnapShotRAW_ before SnapShot_, RAWRecording_ before Recording_.
    if (name.startsWith(QLatin1String("SnapShotRAW_")) && name.endsWith(QLatin1String(".png"))) return QStringLiteral("rawSnapshot");
    if (name.startsWith(QLatin1String("SnapShot_")) && name.endsWith(QLatin1String(".png"))) return QStringLiteral("snapshot");
    if (name.startsWith(QLatin1String("RAWRecording_")) && name.endsWith(QLatin1String(".avi"))) return QStringLiteral("rawRecording");
    if (name.startsWith(QLatin1String("Recording_")) && name.endsWith(QLatin1String(".avi"))) return QStringLiteral("recording");
    if (name.startsWith(QLatin1String("FrameTempData_")) && name.endsWith(QLatin1String(".txt"))) return QStringLiteral("temperatures");
    return {};
}

void CapturesModel::refresh() {
    QVector<Row> rows;
    QStringList folders;
    for (const QString& f : {captures_->snapshotFolder(), captures_->recordingFolder()}) {
        const QString canonical = QFileInfo(f).canonicalFilePath();  // one folder, however it is spelled
        if (!canonical.isEmpty()) folders << canonical;
    }
    folders.removeDuplicates();
    for (const QString& folder : folders) {
        const QDir dir(folder);
        if (folder.isEmpty() || !dir.exists()) continue;
        for (const QFileInfo& f : dir.entryInfoList(QDir::Files)) {
            const QString kind = kindOf(f.fileName());
            if (kind.isEmpty()) continue;
            rows.push_back({f.fileName(), f.absoluteFilePath(), kind, f.size(), f.lastModified()});
        }
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        return a.modified != b.modified ? a.modified > b.modified : a.name > b.name;
    });
    const bool countChange = rows.size() != rows_.size();
    beginResetModel();
    rows_ = std::move(rows);
    endResetModel();
    if (countChange) emit countChanged();
}

int CapturesModel::rowCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : int(rows_.size()); }

QVariant CapturesModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size()) return {};
    const Row& r = rows_[index.row()];
    switch (role) {
        case Qt::DisplayRole:
        case NameRole: return r.name;
        case PathRole: return r.path;
        case KindRole: return r.kind;
        case RawRole: return r.kind == QLatin1String("rawSnapshot") || r.kind == QLatin1String("rawRecording");
        case SizeRole: return QLocale().formattedDataSize(r.size);
        case ModifiedRole: return QLocale().toString(r.modified, QLocale::ShortFormat);
        default: return {};
    }
}

QVariantMap CapturesModel::get(int row) const {
    QVariantMap out;
    const QModelIndex i = index(row);
    if (!i.isValid()) return out;
    const auto names = roleNames();
    for (auto it = names.begin(); it != names.end(); ++it) out.insert(QString::fromLatin1(it.value()), data(i, it.key()));
    return out;
}

QHash<int, QByteArray> CapturesModel::roleNames() const {
    return {{NameRole, "name"}, {PathRole, "path"}, {KindRole, "kind"}, {RawRole, "raw"}, {SizeRole, "size"}, {ModifiedRole, "modified"}};
}

bool CapturesModel::openExternally(const QString& path) { return QDesktopServices::openUrl(QUrl::fromLocalFile(path)); }

bool CapturesModel::showInFolder(const QString& path) {
    return QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
}

}  // namespace ircam::app

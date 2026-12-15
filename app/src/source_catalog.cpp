// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "source_catalog.h"

#include <QSettings>

#include <memory>

#include <QRegularExpression>

#include "ircam/camera/replay_backend.h"
#include "ircam/camera/synthetic_backend.h"
#include "ircam/camera/usb_path.h"
#include "ircam/cameras.h"
#include "live_session.h"
#include "status_log.h"
#ifdef __linux__
#include "ircam/camera/v4l2_backend.h"
#endif
#ifdef _WIN32
#include "ircam/camera/directshow_backend.h"
#endif

namespace ircam::app {

int SourceCatalog::preferredIndex(const QStringList& keys, const QString& saved) {
    if (!saved.isEmpty()) {
        const int i = int(keys.indexOf(saved));
        if (i >= 0) return i;
    }
    for (int i = 0; i < keys.size(); i++)
        if (keys[i].startsWith(QLatin1String("v4l2:")) || keys[i].startsWith(QLatin1String("directshow:"))) return i;
    return 0;
}

int SourceCatalog::preferredIndex() const {
    return preferredIndex(keys_, QSettings().value(QStringLiteral("session/lastSource")).toString());
}

void SourceCatalog::refresh() {
    names_.clear();
    keys_.clear();
    names_ << QStringLiteral("Synthetic P2 (made-up scene)");
    keys_ << QStringLiteral("synthetic");
#ifdef __linux__
    for (const auto& d : cam::V4l2Backend().enumerate()) {
        names_ << QString::fromStdString(d.name + "  " + d.node);
        keys_ << QStringLiteral("v4l2:") + QString::fromStdString(d.id);
    }
#endif
#ifdef _WIN32
    for (const auto& d : cam::DirectShowBackend().enumerate()) {
        names_ << QString::fromStdString(d.name);
        keys_ << QStringLiteral("directshow:") + QString::fromStdString(d.id);
    }
#endif
    if (!openedFile_.isEmpty()) {
        names_ << openedFile_;
        keys_ << QStringLiteral("file:") + openedFile_;
    }
    problem_.clear();
    for (const auto& d : cam::unboundVideoDevices(sysRoot_.toStdString())) {
        if (!problem_.isEmpty()) problem_ += QLatin1Char('\n');
        problem_ += QStringLiteral("%1 (%2:%3) is on USB port %4, but its video could not start, so it cannot be listed. "
                                   "This is usually a cable problem: try another cable, remove couplers or extensions, "
                                   "or use another USB port.")
                        .arg(QString::fromStdString(d.product.empty() ? "A camera" : d.product))
                        .arg(d.id.vid, 4, 16, QLatin1Char('0'))
                        .arg(d.id.pid, 4, 16, QLatin1Char('0'))
                        .arg(QString::fromStdString(d.port));
    }
    emit changed();
}

bool SourceCatalog::openFile(const QString& path, LiveSession* session, StatusLog* log) {
    if (!session || !log || path.isEmpty()) return false;
    setOpenedFile(path);
    refresh();
    return connectTo(int(keys_.indexOf(QStringLiteral("file:") + path)), session, log);
}

bool SourceCatalog::connectTo(int index, LiveSession* session, StatusLog* log) {
    if (!session || !log) return false;
    QString error;
    if (connect(index, *session, *log, &error)) {
        if (index >= 0 && index < keys_.size() && !keys_[index].startsWith(QLatin1String("file:")))
            QSettings().setValue(QStringLiteral("session/lastSource"), keys_[index]);  // SelectedThermalCameraIndex
        return true;
    }
    log->writeLine(error.toStdString(), StatusType::Error);
    // A camera's failure, for the permission check (a file's "Permission denied" is not the camera's).
    const QString key = index >= 0 && index < keys_.size() ? keys_[index] : QString();
    if (!key.isEmpty() && !key.startsWith(QLatin1String("file:")) && key != QLatin1String("synthetic")) emit connectFailed(error);
    return false;
}

void SourceCatalog::setOpenedFileUrl(const QUrl& url) {
    QString path = url.toLocalFile();
    static const QRegularExpression drive(QStringLiteral("^/[A-Za-z]:/"));
    if (drive.match(path).hasMatch()) path.remove(0, 1);
    openedFile_ = path;
}

void SourceCatalog::addForTest(const QString& name, const QString& key) {
    names_ << name;
    keys_ << key;
    emit changed();
}

bool SourceCatalog::connect(int index, LiveSession& session, StatusLog& log, QString* error) {
    if (index < 0 || index >= keys_.size()) {
        if (error) *error = QStringLiteral("Error: Could Not Connect To The Selected Thermal Camera!");
        return false;
    }
    const QString key = keys_.at(index);
    std::unique_ptr<cam::ICameraBackend> backend;
    int cameraIndex = -1;
    if (key == QStringLiteral("synthetic")) {
        backend = std::make_unique<cam::SyntheticP2Backend>();
    } else if (key.startsWith(QStringLiteral("file:"))) {
        cam::ReplayBackend::Options options;
        options.startPaused = recordingsStartPaused_;
        backend = std::make_unique<cam::ReplayBackend>(std::vector<std::string>{key.mid(5).toStdString()}, options);
        cameraIndex = kThermalMasterP2;  // a replayed file names no camera model (ledger ruling, Task 1)
#ifdef __linux__
    } else if (key.startsWith(QStringLiteral("v4l2:"))) {
        backend = std::make_unique<cam::V4l2Backend>();
#endif
#ifdef _WIN32
    } else if (key.startsWith(QStringLiteral("directshow:"))) {
        backend = std::make_unique<cam::DirectShowBackend>();
#endif
    }
    if (!backend) {
        if (error) *error = QStringLiteral("Error: Could Not Connect To The Selected Thermal Camera!");
        return false;
    }
    const auto devices = backend->enumerate();
    const QString id = key.section(QLatin1Char(':'), 1);
    const cam::DeviceInfo* chosen = nullptr;
    for (const auto& d : devices)
        if (key == QStringLiteral("synthetic") || key.startsWith(QStringLiteral("file:")) || QString::fromStdString(d.id) == id) {
            chosen = &d;
            break;
        }
    if (!chosen) {
        if (error) *error = QStringLiteral("Error: Could Not Connect To The Selected Thermal Camera!");
        return false;
    }
    if (!session.open(std::move(backend), *chosen, error, cameraIndex)) return false;
    log.writeLine("Thermal Camera Is Connected And Ready.", StatusType::Success);  // the legacy connect message
    return true;
}

void SourceCatalog::disconnectFrom(LiveSession* session, StatusLog* log) {
    if (!session || !session->isOpen()) return;
    const bool camera = dynamic_cast<cam::ReplayBackend*>(session->backend()) == nullptr;  // IRCamera.ConnectedFlag
    session->close();
    if (camera && log) log->writeLine("Thermal Camera Has Been Disconnected And The Video Stream Has Stopped!", StatusType::Normal);
}

}  // namespace ircam::app

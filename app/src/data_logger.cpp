// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "data_logger.h"

#include <algorithm>
#include <filesystem>

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

#include "ircam/csv.h"
#include "ircam/text_format.h"
#include "live_session.h"
#include "reading_sources.h"
#include "status_log.h"

namespace ircam::app {
namespace {

// ThermalCameraGUI.h's designer defaults: data sets 1-3 ticked; Max, Min, Center, TP1, TP2, Line 1 Max/Min, ROI 1 Max/Min,
// Mouse Position.
constexpr int kDefaultSources[10] = {0, 1, 3, 4, 5, 14, 15, 29, 30, 59};

std::filesystem::path toPath(const QString& s) {
#ifdef Q_OS_WIN
    return std::filesystem::path(s.toStdWString());  // a std::string path is read in the ANSI code page there
#else
    return std::filesystem::path(s.toStdString());
#endif
}

QString key(int set, const char* field) { return QStringLiteral("logging/set%1/%2").arg(set).arg(QLatin1String(field)); }

}  // namespace

DataLogger::DataLogger(LiveSession* session, ReadingSources* sources, StatusLog* log, QObject* parent)
    : QObject(parent), session_(session), sources_(sources), log_(log) {
    QSettings s;
    folder_ = s.value(QStringLiteral("logging/folder"), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)).toString();
    delimiter_ = std::clamp(s.value(QStringLiteral("logging/delimiter"), 0).toInt(), 0, 4);
    interval_ = std::clamp(s.value(QStringLiteral("logging/interval"), 0.04).toDouble(), 0.04, 7200.0);
    hours_ = std::clamp(s.value(QStringLiteral("logging/hours"), 0).toInt(), 0, 719);
    minutes_ = std::clamp(s.value(QStringLiteral("logging/minutes"), 1).toInt(), 0, 59);
    seconds_ = std::clamp(s.value(QStringLiteral("logging/seconds"), 0).toInt(), 0, 59);
    for (int i = 0; i < kSets; i++) {
        sets_[std::size_t(i)].enabled = s.value(key(i, "enabled"), i < 3).toBool();
        sets_[std::size_t(i)].source =
            std::clamp(s.value(key(i, "source"), kDefaultSources[i]).toInt(), 0, int(ReadingSources::logSourceNames().size()) - 1);
        sets_[std::size_t(i)].color = s.value(key(i, "color"), defaultColor(i)).value<QColor>();
        sets_[std::size_t(i)].width = std::clamp(s.value(key(i, "width"), 1).toInt(), 1, 5);
    }
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, &DataLogger::tick);
}

void DataLogger::setCsvDelimiter(int index) {
    if (!ircam::csvDelimiter(index)) return;
    delimiter_ = index;
    save();
    emit changed();
}

void DataLogger::setInterval(double seconds) {
    interval_ = std::clamp(seconds, 0.04, 7200.0);
    save();
    emit changed();
}

void DataLogger::setDuration(int hours, int minutes, int seconds) {
    hours_ = std::clamp(hours, 0, 719);
    minutes_ = std::clamp(minutes, 0, 59);
    seconds_ = std::clamp(seconds, 0, 59);
    save();
    emit changed();
}

QVariantList DataLogger::sets() const {
    QVariantList out;
    for (const Set& s : sets_)
        out << QVariantMap{{QStringLiteral("enabled"), s.enabled},
                           {QStringLiteral("source"), s.source},
                           {QStringLiteral("color"), s.color},
                           {QStringLiteral("width"), s.width}};
    return out;
}

void DataLogger::setSet(int set, const QString& field, const QVariant& value) {
    if (set < 0 || set >= kSets) return;
    Set& s = sets_[std::size_t(set)];
    if (field == QLatin1String("enabled")) s.enabled = value.toBool();
    else if (field == QLatin1String("source")) s.source = std::clamp(value.toInt(), 0, int(ReadingSources::logSourceNames().size()) - 1);
    else if (field == QLatin1String("color") && value.value<QColor>().isValid()) s.color = value.value<QColor>();
    else if (field == QLatin1String("width")) s.width = std::clamp(value.toInt(), 1, 5);
    else return;
    save();
    emit changed();
}

// ThermalCameraGUI.h: Red, Blue, Lime, Yellow, (255, 128, 0), Fuchsia, Cyan, White, Gray, (128, 255, 128).
QColor DataLogger::defaultColor(int set) {
    static const QColor kColours[kSets] = {QColor(255, 0, 0),   QColor(0, 0, 255),   QColor(0, 255, 0),   QColor(255, 255, 0),
                                           QColor(255, 128, 0), QColor(255, 0, 255), QColor(0, 255, 255), QColor(255, 255, 255),
                                           QColor(128, 128, 128), QColor(128, 255, 128)};
    return set >= 0 && set < kSets ? kColours[set] : QColor();
}

QStringList DataLogger::sourceNames() const { return ReadingSources::logSourceNames(); }

void DataLogger::chooseFolder(const QString& folder) {  // ChangeCSVDefaultPathButton_Click
    if (folder.isEmpty()) {
        if (log_) log_->writeLine("No New Default Data Logging File Path Was Choosen!", StatusType::Warning);
        return;
    }
    folder_ = folder;
    save();
    if (log_) log_->writeLine("New Default Data Logging File Path Was Choosen.", StatusType::Success);
    emit changed();
}

void DataLogger::start() {
    if (logging_) {
        if (log_) log_->writeLine("Data Logging Is Already Running!", StatusType::Warning);
        return;
    }
    active_.clear();
    std::vector<std::string> names;
    const QStringList all = ReadingSources::logSourceNames();
    for (const Set& s : sets_)
        if (s.enabled) {
            active_.push_back(s.source);
            names.push_back(all.value(s.source).toStdString());
        }
    auto session = std::make_unique<DataLogSession>(dataLogIntervalMs(interval_), dataLogDurationMs(unsigned(hours_), unsigned(minutes_), unsigned(seconds_)),
                                                    names, std::string(*ircam::csvDelimiter(delimiter_)));
    const QDateTime now = QDateTime::currentDateTime();
    const LocalTime t{now.date().year(), now.date().month(), now.date().day(), now.time().hour(), now.time().minute(), now.time().second(), now.time().msec()};
    path_ = QDir(folder_).filePath(QStringLiteral("DataLogSession_%1.txt").arg(QString::fromStdString(formatFileTimestamp(t))));
    if (!QFileInfo(folder_).isDir() || !appendTextFile(toPath(path_), session->header())) {
        if (log_) log_->writeLine("Could Not Start The Data Logging In The Data Logging Path Location!", StatusType::Error);
        return;
    }
    logging_ = std::move(session);
    timer_.start(int(dataLogIntervalMs(interval_)));
    if (log_) log_->writeLine("Data Logging Has Started.", StatusType::Success);
    emit runningChanged();
    emit progress();
}

void DataLogger::stop() {  // RMH_ThermalViewer_StopDataLogging
    if (!logging_) {
        if (log_) log_->writeLine("No Data Logging Session Is Running...", StatusType::Normal);
        return;
    }
    timer_.stop();
    logging_.reset();
    if (log_) log_->writeLine("Data Logging Session Has Stopped.", StatusType::Warning);
    emit runningChanged();
    emit progress();
}

// One pass of the logging thread: the active sets' values now, one row; past the duration the session ends (silently,
// as the original's thread).
void DataLogger::tick() {
    if (!logging_) return;
    std::vector<double> values;
    for (int source : active_) values.push_back(sources_->logValue(source));
    const auto row = logging_->step(values);
    if (!row) {
        timer_.stop();
        logging_.reset();
        emit runningChanged();
        emit progress();
        return;
    }
    if (!appendTextFile(toPath(path_), *row)) {
        timer_.stop();
        logging_.reset();
        if (log_) log_->writeLine("Could Not Write The Data Logging File To The Data Logging Path Location!", StatusType::Error);
        emit runningChanged();
    }
    emit progress();
}

void DataLogger::save() const {
    QSettings s;
    s.setValue(QStringLiteral("logging/folder"), folder_);
    s.setValue(QStringLiteral("logging/delimiter"), delimiter_);
    s.setValue(QStringLiteral("logging/interval"), interval_);
    s.setValue(QStringLiteral("logging/hours"), hours_);
    s.setValue(QStringLiteral("logging/minutes"), minutes_);
    s.setValue(QStringLiteral("logging/seconds"), seconds_);
    for (int i = 0; i < kSets; i++) {
        s.setValue(key(i, "enabled"), sets_[std::size_t(i)].enabled);
        s.setValue(key(i, "source"), sets_[std::size_t(i)].source);
        s.setValue(key(i, "color"), sets_[std::size_t(i)].color);
        s.setValue(key(i, "width"), sets_[std::size_t(i)].width);
    }
}

}  // namespace ircam::app

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The original's data logging (alarms-logging design 2026-12-13; RMH_ThermalViewer_StartDataLogging, _StopDataLogging,
// _DataLoggingThreadProcess and the ThermalCameraGUI data-logging controls), over the core DataLogSession: up to ten
// data sets (a source each, ReadingSources), an interval (0.04-7200 s) and a duration (h/m/s); every interval one row
// "sample, time(ms), values" is appended to "DataLogSession_HHmmssfffddMMyyyy.txt" in the data-logging folder, until
// the duration (plus one interval) has passed. Start (M) / Stop (N). The data sets' plot colours and line widths belong
// to the Plots screen (later). Settings are remembered.
#pragma once

#include <array>
#include <memory>
#include <vector>

#include <QColor>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include "ircam/data_logging.h"

namespace ircam::app {

class LiveSession;
class ReadingSources;
class StatusLog;

class DataLogger : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
    Q_PROPERTY(int csvDelimiter READ csvDelimiter WRITE setCsvDelimiter NOTIFY changed)
    Q_PROPERTY(double interval READ interval WRITE setInterval NOTIFY changed)  // seconds
    Q_PROPERTY(int durationHours READ durationHours NOTIFY changed)
    Q_PROPERTY(int durationMinutes READ durationMinutes NOTIFY changed)
    Q_PROPERTY(int durationSeconds READ durationSeconds NOTIFY changed)
    Q_PROPERTY(QVariantList sets READ sets NOTIFY changed)  // {enabled, source, color, width}
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(double elapsedSeconds READ elapsedSeconds NOTIFY progress)
    Q_PROPERTY(QStringList sourceNames READ sourceNames CONSTANT)
public:
    static constexpr int kSets = 10;
    DataLogger(LiveSession* session, ReadingSources* sources, StatusLog* log, QObject* parent = nullptr);

    QString folder() const { return folder_; }
    int csvDelimiter() const { return delimiter_; }
    void setCsvDelimiter(int index);
    double interval() const { return interval_; }
    void setInterval(double seconds);
    int durationHours() const { return hours_; }
    int durationMinutes() const { return minutes_; }
    int durationSeconds() const { return seconds_; }
    Q_INVOKABLE void setDuration(int hours, int minutes, int seconds);
    QVariantList sets() const;
    Q_INVOKABLE void setSet(int set, const QString& field, const QVariant& value);  // enabled, source, color, width
    static QColor defaultColor(int set);  // the designer's DataSetNColorPanel colours
    bool running() const { return logging_ != nullptr; }
    double elapsedSeconds() const { return logging_ ? logging_->elapsedMs() / 1000.0 : 0.0; }
    QStringList sourceNames() const;

    Q_INVOKABLE void start();  // M
    Q_INVOKABLE void stop();   // N
    Q_INVOKABLE void chooseFolder(const QString& folder);  // empty: the dialog was closed

signals:
    void changed();
    void runningChanged();
    void progress();

private:
    void tick();
    void save() const;

    LiveSession* session_;
    ReadingSources* sources_;
    StatusLog* log_;
    QString folder_, path_;
    int delimiter_ = 0, hours_ = 0, minutes_ = 1, seconds_ = 0;
    double interval_ = 0.04;
    struct Set {
        bool enabled = false;
        int source = 0;
        QColor color;   // the plot line (DataSetNColorPanel)
        int width = 1;  // the plot line width, 1-5 (DataSetNUpDown)
    };
    std::array<Set, kSets> sets_{};
    std::vector<int> active_;  // the sources being logged, in check-box order
    std::unique_ptr<DataLogSession> logging_;
    QTimer timer_;
};

}  // namespace ircam::app

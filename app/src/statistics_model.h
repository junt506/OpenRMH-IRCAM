// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The original's Live View Statistics window (StatisticsWindow.h; RMH_ThermalViewer_CalLiveViewStatisticsData,
// RMH_ThermalViewer_UpdateAndFormatLiveViewStatisticsLabels), statistics design 2026-12-13: the camera's constants and
// the live figures with the original's labels and formats, computed per processed frame while the window is shown.
// The frame rate is the session's measured rate (D36: the original divided 25 readings by 20). UI-neutral.
#pragma once

#include <QObject>
#include <QVariantList>

namespace ircam::app {

class LiveSession;
class StatusLog;

class StatisticsModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool shown READ shown WRITE setShown NOTIFY shownChanged)
    Q_PROPERTY(bool alwaysInFront READ alwaysInFront WRITE setAlwaysInFront NOTIFY shownChanged)  // TopMostCheckBox
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)  // {label, value} in the original's order
public:
    StatisticsModel(LiveSession* session, StatusLog* log, QObject* parent = nullptr);

    bool shown() const { return shown_; }
    void setShown(bool on);
    bool alwaysInFront() const { return front_; }
    void setAlwaysInFront(bool on);
    QVariantList rows() const;
    double maxPeak() const { return maxPeak_; }
    double minPeak() const { return minPeak_; }

    Q_INVOKABLE void open();          // ShowLiveViewStatisticsButton: ShowLiveViewStatisticsWindowForm
    Q_INVOKABLE void resetMaxPeak();  // MaxPeakLabel_Click: 0
    Q_INVOKABLE void resetMinPeak();  // MinPeakLabel_Click: 2000

signals:
    void shownChanged();
    void changed();

private:
    void frame();    // a processed frame: compute, and the frame-rate counter
    void compute();  // RMH_ThermalViewer_CalLiveViewStatisticsData from the last frame (also while stopped)

    LiveSession* session_;
    StatusLog* log_;
    bool shown_ = false, front_ = false;
    double maxPeak_ = 0.0, minPeak_ = 2000.0;  // MaxPeakTemperature, MinPeakTemperature
    double span_ = 0.0, average_ = 0.0, rangeUsage_ = 0.0, drift_ = 0.0, driftError_ = 0.0;
    double frameRate_ = 0.0;
    bool haveFrameRate_ = false;
    bool computed_ = false;  // the live rows stay blank until the first computation (the original's placeholders)
    unsigned rateCounter_ = 0;  // CameraFrameRateSumCounter: the rate label refreshes every FrameRate frames
    float scale_ = 1.0f, offset_ = 0.0f;
};

}  // namespace ircam::app

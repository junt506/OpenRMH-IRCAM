// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// What LiveViewTools' buttons and the live-view hotkeys do, without any widget: the legacy tooltips and control
// names, which functions are ported, the border colour each button shows (grey 40; lime while on; Run/Stop red when
// stopped and yellow after a single trigger), the unit change with its legacy messages, and
// HandleLiveViewButtonsHotKeyFunctions. The Widgets panel and the Quick tool grid both drive it.
#pragma once

#include <QColor>
#include <QObject>
#include <QString>

namespace ircam::app {

class LiveSession;
class MeasurementModel;
class CaptureController;
class PeriodicTriggers;
class DataLogger;
class StatisticsModel;
class HistogramModel;
class CalibrationController;
class StatusLog;

class ToolController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int unit READ unitValue NOTIFY changed)
public:
    enum Tool {
        RunStop, Calibrate, TempRange, MaxTrack, MinTrack, CentreTrack, AddSpot, AddLine, Histogram, AddRoi,
        CursorTrack, DualPalette, UltraRes, Sharpen, EnhancedRes, FixedAspect, Snapshot, ScreenCapture, Recording,
        UnitC, PeriodicTrigger, UnitK, SaveCsv, UnitF, Statistics, ToolCount
    };
    Q_ENUM(Tool)
    enum class Unit { Celsius = 1, Fahrenheit = 2, Kelvin = 3 };  // TempUnitState / the unit buttons' Tag

    static inline const QColor kIdle{40, 40, 40}, kOn{0, 255, 0}, kStopped{255, 0, 0}, kSingle{255, 255, 0};

    ToolController(LiveSession* session, StatusLog* log, QObject* parent = nullptr);

    Q_INVOKABLE void press(int tool);           // as clicking the button
    Q_INVOKABLE void triggerSingleFrame();      // hotkey O
    Q_INVOKABLE bool hotKey(const QString& key);  // true if it is a live-view hotkey (handled, or not ported yet)
    Q_INVOKABLE QColor border(int tool) const;
    Q_INVOKABLE bool ported(int tool) const;
    Q_INVOKABLE bool enabled(int tool) const;  // ported, and not disabled by the state (Ultra Resolution while recording)
    Q_INVOKABLE QString toolTip(int tool) const;      // the legacy text (+ "\n(not ported yet)")
    Q_INVOKABLE QString controlName(int tool) const;  // the legacy designer name, e.g. "MaxTempTrackButton"
    Unit unit() const { return unit_; }
    // The spots/lines/ROIs/cursor the add tools act on (4, 5, 7, 8). Without one those tools count as not ported.
    void setMeasurements(MeasurementModel* measurements);
    void setCaptures(CaptureController* captures);  // the snapshot, recording, CSV and capture-tool buttons
    void setAutomation(PeriodicTriggers* periodic, DataLogger* logger);  // P (the periodic trigger timer), M / N (logging)
    void setStatistics(StatisticsModel* statistics);  // ShowLiveViewStatisticsButton
    void setHistogram(HistogramModel* histogram);     // ShowLineHistButton (hotkey 6)
    void setCalibration(CalibrationController* calibration);  // CalibrateCameraButton (Q), TempRangeButton (T)

signals:
    void changed();

private:
    int unitValue() const { return static_cast<int>(unit_); }
    void changeUnit(Unit u);

    LiveSession* session_;
    MeasurementModel* measurements_ = nullptr;
    CaptureController* captures_ = nullptr;
    PeriodicTriggers* periodic_ = nullptr;
    DataLogger* logger_ = nullptr;
    StatisticsModel* statistics_ = nullptr;
    HistogramModel* histogram_ = nullptr;
    CalibrationController* calibration_ = nullptr;
    StatusLog* log_;
    Unit unit_ = Unit::Celsius;
    bool single_ = false;
};

}  // namespace ircam::app

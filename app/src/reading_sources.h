// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The readings alarms and data logging watch (alarms-logging design 2026-12-13): the original's data source lists
// (RMH_TemperatureAlarms_Resources.h TempAlarmsDataSourcesStrings, 45; RMH_2DPlotDataSetSources_Resources.h
// PlorDataSetSources, 61) and their values now: the frame's maximum / minimum / average / centre, the spots, lines and
// ROIs, the cursor, in the selected unit. As the original's arrays (never cleared), an element reads 0 before it first
// exists and its last value after it is removed; the cursor likewise (D34 covers "Average Temp"). UI-neutral.
#pragma once

#include <QHash>
#include <QStringList>

namespace ircam::app {

class LiveSession;
class MeasurementModel;

class ReadingSources {
public:
    ReadingSources(LiveSession* session, MeasurementModel* measurements) : session_(session), measurements_(measurements) {}

    static QStringList alarmSourceNames();  // _TempAlarmDataSource_*
    static QStringList logSourceNames();    // the 2D plot / data-logging data set sources

    double alarmValue(int source) const;  // RMH_ThermalViewer_SetTempAlarmDataSourcePointer
    double logValue(int source) const;    // RMH_ThermalViewer_ChangeDataLoggingDataSetSource

private:
    double frameValue(int which) const;  // 0 max, 1 min, 2 average, 3 centre
    double element(int kind, int index, const char* key) const;
    double cursor() const;
    double held(int slot, double now) const;  // now when it is a number, else the slot's last number (0 at first)

    mutable QHash<int, double> last_;

    LiveSession* session_;
    MeasurementModel* measurements_;
};

}  // namespace ircam::app

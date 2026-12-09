// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Temperature alarms and periodic trigger events, as decided in src/RMH_Application_ThermalViewer.cpp
// (RMH_ThermalViewer_ReadTemperatureAlarmStatus, _HandleTempAlarmTriggerActionEvent,
// _ExecuteSelectedPeriodicTriggerEvent, _PeriodicTriggerEventTimerTickEventHandler, _TogglePeriodicTriggerTimer).
// Pure state machines: the app supplies the measured value and performs the returned action.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace ircam {

inline constexpr int kAlarmCount = 5;            // _MaxNumberOfConfigurableTempAlarms
inline constexpr int kPeriodicTriggerCount = 5;  // _MaxNumberOfConfigurablePeriodicTriggerEvents

enum AlarmType : std::uint8_t { AlarmAbove = 0, AlarmBelow = 1, AlarmWindow = 2 };  // _TempAlarmType_*

// _TempAlarmTriggerAction_* and _TriggerEventFunction_* share these values.
enum TriggerAction : std::uint8_t {
    ActionNone = 0,
    ActionStartDataLogging = 1,
    ActionStopDataLogging = 2,
    ActionStartVideoRecording = 3,
    ActionStopVideoRecording = 4,
    ActionSaveSnapshot = 5,
    ActionSaveFullFrameTempData = 6,
};

// Alarm data sources (_TempAlarmDataSource_*): 0 max, 1 min, 2 average, 3 centre, 4-13 spots 1-10,
// 14-23 line 1-5 max/min, 24-43 ROI 1-10 max/min, 44 mouse position.
inline constexpr int kAlarmSourceCount = 45;

struct TemperatureAlarm {
    bool enabled = false;          // EnabledTempAlarmsArray
    std::uint8_t source = 0;       // data source index
    std::uint8_t type = AlarmAbove;
    float low = 10.0f;             // TempAlarmsLowTempValues (float in the legacy app)
    float high = 60.0f;            // TempAlarmsHighTempValues
    std::uint8_t action = ActionNone;
    bool triggered = false;        // AlarmsTriggerStatusArray
    bool actionExecuted = false;   // TriggerEventExecutedFlag
};

// Updates `triggered` from the current value. A disabled alarm keeps its last state. Above: value >= high.
// Below: value <= low. Window: triggered unless low < value < high (so NaN triggers a window alarm).
void updateAlarm(TemperatureAlarm& alarm, double value);

// The alarm trigger timer: the action to perform now (possibly ActionNone), at most once until reset.
std::optional<std::uint8_t> takeAlarmAction(TemperatureAlarm& alarm);
inline void resetAlarmAction(TemperatureAlarm& alarm) { alarm.actionExecuted = false; }

struct PeriodicTrigger {
    bool enabled = false;               // PeriodicTriggerEventEnableFlags
    std::uint8_t function = ActionNone; // combo box index
    unsigned int intervalSeconds = 5;   // up/down, 1..100000
    bool disableAfterTrigger = false;   // "disable" check box
    unsigned int counter = 0;           // PeriodicEventTriggerCounter
};

struct PeriodicTick {
    std::vector<std::pair<int, std::uint8_t>> fired;  // (event index, action) to perform, in order; never ActionNone
    bool stopTimer = false;                           // every event is now disabled: the timer turns itself off
};

// One 1-second tick of the periodic trigger timer. An event whose function is "None" disables itself when due.
PeriodicTick periodicTriggerTick(std::array<PeriodicTrigger, kPeriodicTriggerCount>& events);

// The timer button: toggles, but cannot be switched on while live view is stopped.
inline bool togglePeriodicTimer(bool enabled, bool liveViewRunning) { return liveViewRunning ? !enabled : false; }

}  // namespace ircam

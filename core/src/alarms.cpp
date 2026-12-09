// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/alarms.h"

namespace ircam {

void updateAlarm(TemperatureAlarm& a, double value) {
    if (!a.enabled) return;
    switch (a.type) {
        case AlarmAbove: a.triggered = value >= a.high; break;
        case AlarmBelow: a.triggered = value <= a.low; break;
        case AlarmWindow: a.triggered = !(value > a.low && value < a.high); break;
        default: break;  // unknown type: state unchanged, as the legacy switch has no default
    }
}

std::optional<std::uint8_t> takeAlarmAction(TemperatureAlarm& a) {
    if (!a.enabled || !a.triggered || a.actionExecuted) return std::nullopt;
    a.actionExecuted = true;
    return a.action;
}

PeriodicTick periodicTriggerTick(std::array<PeriodicTrigger, kPeriodicTriggerCount>& events) {
    PeriodicTick tick;
    for (int k = 0; k < kPeriodicTriggerCount; ++k) {
        PeriodicTrigger& e = events[static_cast<std::size_t>(k)];
        if (!e.enabled) {
            e.counter = 0;
            continue;
        }
        e.counter += 1;
        if (e.counter >= e.intervalSeconds) {
            e.counter = 0;
            if (e.function == ActionNone) {
                e.enabled = false;  // RMH_ThermalViewer_DisablePeriodicTriggerEventIndex
            } else if (e.function <= ActionSaveFullFrameTempData) {
                tick.fired.emplace_back(k, e.function);
            }
            if (e.disableAfterTrigger) e.enabled = false;
        }
    }
    bool anyEnabled = false;
    for (const PeriodicTrigger& e : events) anyEnabled = anyEnabled || e.enabled;
    tick.stopTimer = !anyEnabled;
    return tick;
}

}  // namespace ircam

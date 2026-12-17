// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The original's five temperature alarms (alarms-logging design 2026-12-13; RMH_ThermalViewer_ReadTemperatureAlarmStatus,
// _HandleTempAlarmTriggerActionEvent, _AlarmSoundTimerTickEventHandler and the ThermalCameraGUI alarm controls), over
// the core state machines (ircam/alarms.h). Each alarm watches a data source (ReadingSources) on every frame; the
// trigger-event timer performs a triggered alarm's action once until its Reset; the alert (alert_sound.h) sounds as an
// alarm triggers and every 2 s while any is (the original: only at its free-running 2 s tick). Settings are remembered (the original kept them in session presets).
#pragma once

#include <array>
#include <functional>

#include <QElapsedTimer>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include "ircam/alarms.h"

namespace ircam::app {

class LiveSession;
class ReadingSources;
class StatusLog;

class AlarmsModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList alarms READ alarms NOTIFY changed)  // {enabled, source, type, low, high, action, triggered, executed, status}
    Q_PROPERTY(bool sound READ sound WRITE setSound NOTIFY changed)
    Q_PROPERTY(bool triggerEvents READ triggerEvents WRITE setTriggerEvents NOTIFY changed)
    Q_PROPERTY(double triggerInterval READ triggerInterval WRITE setTriggerInterval NOTIFY changed)  // seconds, 0.1-7200
    Q_PROPERTY(QString triggeredText READ triggeredText NOTIFY changed)  // "ALARM 1 3" while any is triggered, else ""
    Q_PROPERTY(QStringList typeNames READ typeNames CONSTANT)
    Q_PROPERTY(QStringList actionNames READ actionNames CONSTANT)
    Q_PROPERTY(QStringList sourceNames READ sourceNames CONSTANT)
public:
    AlarmsModel(LiveSession* session, ReadingSources* sources, StatusLog* log, QObject* parent = nullptr);

    QVariantList alarms() const;
    Q_INVOKABLE void set(int alarm, const QString& field, const QVariant& value);  // enabled, source, type, low, high, action
    Q_INVOKABLE void reset(int alarm);  // Alarm1TriggerEventResetButton_Click: its action may run again
    bool sound() const { return sound_; }
    void setSound(bool on);
    Q_INVOKABLE void testSound() { if (beep_) beep_(); }  // the settings' TEST: is the volume up?
    bool triggerEvents() const { return triggerEvents_; }
    void setTriggerEvents(bool on);
    double triggerInterval() const { return triggerInterval_; }
    void setTriggerInterval(double seconds);
    QString triggeredText() const;
    static QStringList typeNames();
    static QStringList actionNames();  // TempAlarmsTriggerActionStrings (shared with the periodic triggers)
    QStringList sourceNames() const;

    void setActionHandler(std::function<void(int action)> handler) { act_ = std::move(handler); }
    void setBeeperForTesting(std::function<void()> beeper, int intervalMs);

signals:
    void changed();

private:
    void update();
    void fire();
    void alert();
    void save() const;

    LiveSession* session_;
    ReadingSources* sources_;
    StatusLog* log_;
    std::array<TemperatureAlarm, kAlarmCount> alarms_{};
    bool sound_ = true, triggerEvents_ = false;
    double triggerInterval_ = 1.0;
    QTimer triggerTimer_, soundTimer_;
    std::function<void(int)> act_;
    std::function<void()> beep_;
    QElapsedTimer sinceBeep_;  // an alarm flickering about its threshold does not beep more often than every 2 s
};

}  // namespace ircam::app

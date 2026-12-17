// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "alarms_model.h"

#include <algorithm>

#include <QSettings>

#include "alert_sound.h"
#include "live_session.h"
#include "reading_sources.h"
#include "status_log.h"

namespace ircam::app {
namespace {

// ThermalCameraGUI.h's designer defaults: Maximum Temp, Minimum Temp, Center Temp, Temp Point 1, Temp Point 2.
constexpr int kDefaultSources[5] = {0, 1, 3, 4, 5};

QString key(int alarm, const char* field) { return QStringLiteral("alarms/%1/%2").arg(alarm).arg(QLatin1String(field)); }

}  // namespace

AlarmsModel::AlarmsModel(LiveSession* session, ReadingSources* sources, StatusLog* log, QObject* parent)
    : QObject(parent), session_(session), sources_(sources), log_(log) {
    QSettings s;
    for (int i = 0; i < kAlarmCount; i++) {
        TemperatureAlarm& a = alarms_[std::size_t(i)];
        a.enabled = s.value(key(i, "enabled"), false).toBool();
        a.source = std::uint8_t(std::clamp(s.value(key(i, "source"), kDefaultSources[i]).toInt(), 0, kAlarmSourceCount - 1));
        a.type = std::uint8_t(std::clamp(s.value(key(i, "type"), int(AlarmAbove)).toInt(), 0, 2));
        a.low = s.value(key(i, "low"), 10.0).toFloat();
        a.high = s.value(key(i, "high"), 60.0).toFloat();
        a.action = std::uint8_t(std::clamp(s.value(key(i, "action"), int(ActionNone)).toInt(), 0, int(ActionSaveFullFrameTempData)));
    }
    // On unless switched off (the original: off). Not the earlier key "alarms/sound": that held the old default, saved
    // with every other setting, while the sound was silent on Wayland.
    sound_ = s.value(QStringLiteral("alarms/audible"), true).toBool();
    triggerEvents_ = s.value(QStringLiteral("alarms/triggerEvents"), false).toBool();
    triggerInterval_ = std::clamp(s.value(QStringLiteral("alarms/triggerInterval"), 1.0).toDouble(), 0.1, 7200.0);
    beep_ = platformAlert();
    connect(session_, &LiveSession::frameProcessed, this, &AlarmsModel::update);  // RMH_ThermalViewer_MonitorEnabledTempAlarmsStatus
    connect(&triggerTimer_, &QTimer::timeout, this, &AlarmsModel::fire);
    soundTimer_.setInterval(2000);  // AlarmSoundTimer
    connect(&soundTimer_, &QTimer::timeout, this, [this] {
        if (!triggeredText().isEmpty()) alert();
    });
    setSound(sound_);
    setTriggerEvents(triggerEvents_);
}

QVariantList AlarmsModel::alarms() const {
    QVariantList out;
    for (const TemperatureAlarm& a : alarms_)
        out << QVariantMap{{QStringLiteral("enabled"), a.enabled},
                           {QStringLiteral("source"), int(a.source)},
                           {QStringLiteral("type"), int(a.type)},
                           {QStringLiteral("low"), double(a.low)},
                           {QStringLiteral("high"), double(a.high)},
                           {QStringLiteral("action"), int(a.action)},
                           {QStringLiteral("triggered"), a.enabled && a.triggered},
                           {QStringLiteral("executed"), a.actionExecuted},
                           // RMH_ThermalViewer_UpdateTempAlarmsStatusLabels ("Triggered!" red, "Normal" white).
                           {QStringLiteral("status"), a.enabled && a.triggered ? QStringLiteral("Triggered!") : QStringLiteral("Normal")}};
    return out;
}

void AlarmsModel::set(int alarm, const QString& field, const QVariant& value) {
    if (alarm < 0 || alarm >= kAlarmCount) return;
    TemperatureAlarm& a = alarms_[std::size_t(alarm)];
    if (field == QLatin1String("enabled")) {
        a.enabled = value.toBool();
        if (!a.enabled) a.triggered = false;
    } else if (field == QLatin1String("source")) {
        a.source = std::uint8_t(std::clamp(value.toInt(), 0, kAlarmSourceCount - 1));
    } else if (field == QLatin1String("type")) {
        a.type = std::uint8_t(std::clamp(value.toInt(), 0, 2));
    } else if (field == QLatin1String("low")) {
        a.low = float(std::clamp(value.toDouble(), -200.0, 1000.0));
    } else if (field == QLatin1String("high")) {
        a.high = float(std::clamp(value.toDouble(), -200.0, 1000.0));
    } else if (field == QLatin1String("action")) {
        a.action = std::uint8_t(std::clamp(value.toInt(), 0, int(ActionSaveFullFrameTempData)));
    } else {
        return;
    }
    a.triggered = false;  // the original's change handlers: "Normal" until the next frame is evaluated
    save();
    emit changed();
}

void AlarmsModel::reset(int alarm) {
    if (alarm < 0 || alarm >= kAlarmCount) return;
    resetAlarmAction(alarms_[std::size_t(alarm)]);
    emit changed();
}

void AlarmsModel::setSound(bool on) {
    sound_ = on;
    if (sound_) soundTimer_.start();
    else soundTimer_.stop();
    save();
    emit changed();
}

void AlarmsModel::setTriggerEvents(bool on) {  // RMH_ThermalViewer_EnableAlarmTriggerEvents
    triggerEvents_ = on;
    triggerTimer_.setInterval(int(triggerInterval_ * 1000.0));
    if (triggerEvents_) triggerTimer_.start();
    else triggerTimer_.stop();
    save();
    emit changed();
}

void AlarmsModel::setTriggerInterval(double seconds) {
    triggerInterval_ = std::clamp(seconds, 0.1, 7200.0);
    triggerTimer_.setInterval(int(triggerInterval_ * 1000.0));
    save();
    emit changed();
}

void AlarmsModel::alert() {
    if (!sound_ || !beep_) return;
    beep_();
    sinceBeep_.start();
    soundTimer_.start();  // the next one a full interval from now
}

void AlarmsModel::setBeeperForTesting(std::function<void()> beeper, int intervalMs) {
    beep_ = std::move(beeper);
    soundTimer_.setInterval(intervalMs);
}

QString AlarmsModel::triggeredText() const {
    QStringList which;
    for (int i = 0; i < kAlarmCount; i++)
        if (alarms_[std::size_t(i)].enabled && alarms_[std::size_t(i)].triggered) which << QString::number(i + 1);
    return which.isEmpty() ? QString() : QStringLiteral("ALARM ") + which.join(QLatin1Char(' '));
}

QStringList AlarmsModel::typeNames() { return {QStringLiteral("Above"), QStringLiteral("Below"), QStringLiteral("Window")}; }

QStringList AlarmsModel::actionNames() {
    return {QStringLiteral("None"),
            QStringLiteral("Start Data Logging"),
            QStringLiteral("Stop Data Logging"),
            QStringLiteral("Start Video Recording"),
            QStringLiteral("Stop Video Recording"),
            QStringLiteral("Save Snapshot"),
            QStringLiteral("Save Frame Temp Data")};
}

QStringList AlarmsModel::sourceNames() const { return ReadingSources::alarmSourceNames(); }

void AlarmsModel::update() {
    const QString before = triggeredText();
    bool any = false;
    for (TemperatureAlarm& a : alarms_) {
        if (!a.enabled) continue;
        const bool was = a.triggered;
        updateAlarm(a, sources_->alarmValue(a.source));
        any = any || was != a.triggered;
    }
    const QString now = triggeredText();
    if (before.isEmpty() && !now.isEmpty() && (!sinceBeep_.isValid() || sinceBeep_.elapsed() >= soundTimer_.interval())) alert();
    if (any || before != now) emit changed();
}

// RMH_ThermalViewer_AlarmTriggerEventTimerTickEventHandler: each triggered alarm's action, once until its Reset.
void AlarmsModel::fire() {
    bool any = false;
    for (TemperatureAlarm& a : alarms_) {
        const auto action = takeAlarmAction(a);
        if (!action) continue;
        any = true;
        if (*action != ActionNone && act_) act_(*action);
    }
    if (any) emit changed();
}

void AlarmsModel::save() const {
    QSettings s;
    for (int i = 0; i < kAlarmCount; i++) {
        const TemperatureAlarm& a = alarms_[std::size_t(i)];
        s.setValue(key(i, "enabled"), a.enabled);
        s.setValue(key(i, "source"), int(a.source));
        s.setValue(key(i, "type"), int(a.type));
        s.setValue(key(i, "low"), double(a.low));
        s.setValue(key(i, "high"), double(a.high));
        s.setValue(key(i, "action"), int(a.action));
    }
    s.setValue(QStringLiteral("alarms/audible"), sound_);
    s.setValue(QStringLiteral("alarms/triggerEvents"), triggerEvents_);
    s.setValue(QStringLiteral("alarms/triggerInterval"), triggerInterval_);
}

}  // namespace ircam::app

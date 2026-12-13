// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "periodic_triggers.h"

#include <algorithm>

#include <QSettings>

#include "alarms_model.h"
#include "live_session.h"
#include "status_log.h"

namespace ircam::app {
namespace {

QString key(int event, const char* field) { return QStringLiteral("periodic/%1/%2").arg(event).arg(QLatin1String(field)); }

}  // namespace

PeriodicTriggers::PeriodicTriggers(LiveSession* session, StatusLog* log, QObject* parent) : QObject(parent), session_(session), log_(log) {
    QSettings s;
    for (int i = 0; i < kPeriodicTriggerCount; i++) {
        PeriodicTrigger& e = events_[std::size_t(i)];
        e.enabled = s.value(key(i, "enabled"), false).toBool();
        e.function = std::uint8_t(std::clamp(s.value(key(i, "function"), int(ActionNone)).toInt(), 0, int(ActionSaveFullFrameTempData)));
        e.intervalSeconds = unsigned(std::clamp(s.value(key(i, "interval"), 5).toInt(), 1, 100000));
        e.disableAfterTrigger = s.value(key(i, "disableAfter"), false).toBool();
    }
    timer_.setInterval(1000);  // PeriodicTriggerTimer
    connect(&timer_, &QTimer::timeout, this, &PeriodicTriggers::tick);
}

QVariantList PeriodicTriggers::events() const {
    QVariantList out;
    for (const PeriodicTrigger& e : events_)
        out << QVariantMap{{QStringLiteral("enabled"), e.enabled},
                           {QStringLiteral("function"), int(e.function)},
                           {QStringLiteral("interval"), int(e.intervalSeconds)},
                           {QStringLiteral("disableAfter"), e.disableAfterTrigger}};
    return out;
}

void PeriodicTriggers::set(int event, const QString& field, const QVariant& value) {
    if (event < 0 || event >= kPeriodicTriggerCount) return;
    PeriodicTrigger& e = events_[std::size_t(event)];
    if (field == QLatin1String("enabled")) {
        e.enabled = value.toBool();
        e.counter = 0;
    } else if (e.enabled) {
        return;  // locked while enabled (the original disables these controls)
    } else if (field == QLatin1String("function")) {
        e.function = std::uint8_t(std::clamp(value.toInt(), 0, int(ActionSaveFullFrameTempData)));
    } else if (field == QLatin1String("interval")) {
        e.intervalSeconds = unsigned(std::clamp(value.toInt(), 1, 100000));
    } else if (field == QLatin1String("disableAfter")) {
        e.disableAfterTrigger = value.toBool();
    } else {
        return;
    }
    save();
    emit changed();
}

void PeriodicTriggers::toggle() {
    if (!session_->running()) {
        if (log_)
            log_->writeLine("The Periodic Trigger Timer Is Disabled. (Can Only Be Enabled In Live View Start/RUN Mode)", StatusType::Warning);
        timer_.stop();
        emit changed();
        return;
    }
    if (togglePeriodicTimer(timer_.isActive(), true)) timer_.start();
    else timer_.stop();
    emit changed();
}

QStringList PeriodicTriggers::functionNames() { return AlarmsModel::actionNames(); }  // PeriodicTriggerEventFuncStrings: the same list

void PeriodicTriggers::tick() {
    std::array<bool, kPeriodicTriggerCount> wasEnabled{};
    for (int i = 0; i < kPeriodicTriggerCount; i++) wasEnabled[std::size_t(i)] = events_[std::size_t(i)].enabled;
    const PeriodicTick t = periodicTriggerTick(events_);
    for (const auto& [index, action] : t.fired)
        if (act_) act_(action);
    if (t.stopTimer) {
        timer_.stop();
        if (log_) log_->writeLine("No Periodic Trigger Events Are Enabled...", StatusType::Warning);
    }
    // Only an event that disabled itself changes what is remembered; the countdowns are not saved.
    for (int i = 0; i < kPeriodicTriggerCount; i++)
        if (wasEnabled[std::size_t(i)] != events_[std::size_t(i)].enabled) {
            save();
            break;
        }
    emit changed();
}

void PeriodicTriggers::save() const {
    QSettings s;
    for (int i = 0; i < kPeriodicTriggerCount; i++) {
        const PeriodicTrigger& e = events_[std::size_t(i)];
        s.setValue(key(i, "enabled"), e.enabled);
        s.setValue(key(i, "function"), int(e.function));
        s.setValue(key(i, "interval"), int(e.intervalSeconds));
        s.setValue(key(i, "disableAfter"), e.disableAfterTrigger);
    }
}

}  // namespace ircam::app

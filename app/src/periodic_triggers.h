// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The original's five periodic trigger events (alarms-logging design 2026-12-13; RMH_ThermalViewer_TogglePeriodicTriggerTimer,
// _PeriodicTriggerEventTimerTickEventHandler, _EnableDisableSelectedPeriodicTriggerEvent) over the core's
// periodicTriggerTick: a 1-second timer, switched by the Periodic Trigger Timer tool (P), performs each enabled event's
// function every `interval` seconds. While an event is enabled its function, interval and "disable after" are locked,
// as the original disables those controls. Settings are remembered.
#pragma once

#include <array>
#include <functional>

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include "ircam/alarms.h"

namespace ircam::app {

class LiveSession;
class StatusLog;

class PeriodicTriggers : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList events READ events NOTIFY changed)  // {enabled, function, interval, disableAfter}
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(QStringList functionNames READ functionNames CONSTANT)
public:
    PeriodicTriggers(LiveSession* session, StatusLog* log, QObject* parent = nullptr);

    QVariantList events() const;
    Q_INVOKABLE void set(int event, const QString& field, const QVariant& value);  // enabled, function, interval, disableAfter
    bool running() const { return timer_.isActive(); }
    Q_INVOKABLE void toggle();  // PeriodicTimerTriggerButton_Click (P)
    static QStringList functionNames();

    void setActionHandler(std::function<void(int action)> handler) { act_ = std::move(handler); }

signals:
    void changed();

private:
    void tick();
    void save() const;

    LiveSession* session_;
    StatusLog* log_;
    std::array<PeriodicTrigger, kPeriodicTriggerCount> events_{};
    QTimer timer_;
    std::function<void(int)> act_;
};

}  // namespace ircam::app

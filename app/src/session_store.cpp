// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "session_store.h"

#include <QSettings>

#include "live_session.h"
#include "measurement_model.h"
#include "status_log.h"

namespace ircam::app {
namespace {

// The measurement colours and the label background (session indexes 39-72) and the port's classic-colours switch.
const char* const kMeasurementProperties[] = {"labelBackground", "labelColour", "labelBackgroundColour", "maxColour",
                                              "minColour",       "centreColour", "roiSelected",           "roiPassive",
                                              "spotSelected",    "spotPassive",  "lineSelected",          "linePassive",
                                              "classicColours"};

}  // namespace

SessionStore::SessionStore(LiveSession* session, MeasurementModel* measurements, StatusLog* log, QObject* parent)
    : QObject(parent), session_(session), measurements_(measurements), log_(log) {
    connect(session_, &LiveSession::stateChanged, this, &SessionStore::saveIfChanged);
    if (measurements_) connect(measurements_, &MeasurementModel::changed, this, &SessionStore::saveIfChanged);
}

QVariantMap SessionStore::current() const {
    QVariantMap m;
    m[QStringLiteral("livePalette")] = session_->livePalette();
    m[QStringLiteral("dualPalette")] = session_->dualPalette();
    m[QStringLiteral("fixedAspect")] = session_->fixedAspect();
    m[QStringLiteral("enhancedRes")] = session_->upscale() != render::Upscale::Nearest;  // EnhancedResEnableFlag
    m[QStringLiteral("adaptFullPaletteRange")] = session_->settings().adaptFullPaletteRange;
    if (measurements_)
        for (const char* name : kMeasurementProperties) m[QString::fromLatin1(name)] = measurements_->property(name);
    return m;
}

void SessionStore::save() const {
    const QVariantMap m = current();
    QSettings s;
    for (auto it = m.begin(); it != m.end(); ++it) s.setValue(QStringLiteral("session/") + it.key(), it.value());
    s.setValue(QStringLiteral("session/saved"), true);
    saved_ = m;
}

// The measurements signal every frame (their readings): only a changed setting is written.
void SessionStore::saveIfChanged() {
    if (!loaded_) return;
    if (current() != saved_) save();
}

void SessionStore::load() {
    QSettings s;
    if (!s.value(QStringLiteral("session/saved"), false).toBool()) {
        if (log_) log_->writeLine("No Session Configuration File Found!", StatusType::Normal);
        loaded_ = true;
        saved_ = current();
        return;
    }
    if (log_) {
        log_->writeLine("Session Configuration File Found.", StatusType::Normal);
        log_->writeLine("Loading Last Session Configuration...", StatusType::Normal);
    }
    const auto value = [&](const char* key) { return s.value(QStringLiteral("session/") + QLatin1String(key)); };
    if (value("livePalette").isValid()) session_->setLivePalette(value("livePalette").toInt());  // out of range: ignored
    if (value("dualPalette").isValid()) session_->setDualPalette(value("dualPalette").toInt());
    if (value("fixedAspect").isValid()) session_->setFixedAspect(value("fixedAspect").toBool());
    if (value("enhancedRes").isValid())
        session_->setUpscale(value("enhancedRes").toBool() ? session_->smoothUpscale() : render::Upscale::Nearest);
    if (value("adaptFullPaletteRange").isValid()) session_->settings().adaptFullPaletteRange = value("adaptFullPaletteRange").toBool();
    if (measurements_)
        for (const char* name : kMeasurementProperties) {
            const QVariant v = value(name);
            if (!v.isValid()) continue;
            if (QLatin1String(name) == QLatin1String("labelBackground")) measurements_->setLabelBackground(v.toBool());
            else measurements_->setProperty(name, v);
        }
    if (log_) log_->writeLine("Session Configuration Set.", StatusType::Normal);
    loaded_ = true;
    saved_ = current();
}

}  // namespace ircam::app

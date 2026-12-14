// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "reading_sources.h"

#include <cmath>
#include <limits>

#include "ircam/live_pipeline.h"
#include "live_session.h"
#include "measurement_model.h"

namespace ircam::app {
namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

}  // namespace

QStringList ReadingSources::alarmSourceNames() {
    return {
        QStringLiteral("Maximum Temp"),
        QStringLiteral("Minimum Temp"),
        QStringLiteral("Average Temp"),
        QStringLiteral("Center Temp"),
        QStringLiteral("Temp Point 1"),
        QStringLiteral("Temp Point 2"),
        QStringLiteral("Temp Point 3"),
        QStringLiteral("Temp Point 4"),
        QStringLiteral("Temp Point 5"),
        QStringLiteral("Temp Point 6"),
        QStringLiteral("Temp Point 7"),
        QStringLiteral("Temp Point 8"),
        QStringLiteral("Temp Point 9"),
        QStringLiteral("Temp Point 10"),
        QStringLiteral("Line 1 Max Temp"),
        QStringLiteral("Line 1 Min Temp"),
        QStringLiteral("Line 2 Max Temp"),
        QStringLiteral("Line 2 Min Temp"),
        QStringLiteral("Line 3 Max Temp"),
        QStringLiteral("Line 3 Min Temp"),
        QStringLiteral("Line 4 Max Temp"),
        QStringLiteral("Line 4 Min Temp"),
        QStringLiteral("Line 5 Max Temp"),
        QStringLiteral("Line 5 Min Temp"),
        QStringLiteral("ROI 1 Max Temp"),
        QStringLiteral("ROI 1 Min Temp"),
        QStringLiteral("ROI 2 Max Temp"),
        QStringLiteral("ROI 2 Min Temp"),
        QStringLiteral("ROI 3 Max Temp"),
        QStringLiteral("ROI 3 Min Temp"),
        QStringLiteral("ROI 4 Max Temp"),
        QStringLiteral("ROI 4 Min Temp"),
        QStringLiteral("ROI 5 Max Temp"),
        QStringLiteral("ROI 5 Min Temp"),
        QStringLiteral("ROI 6 Max Temp"),
        QStringLiteral("ROI 6 Min Temp"),
        QStringLiteral("ROI 7 Max Temp"),
        QStringLiteral("ROI 7 Min Temp"),
        QStringLiteral("ROI 8 Max Temp"),
        QStringLiteral("ROI 8 Min Temp"),
        QStringLiteral("ROI 9 Max Temp"),
        QStringLiteral("ROI 9 Min Temp"),
        QStringLiteral("ROI 10 Max Temp"),
        QStringLiteral("ROI 10 Min Temp"),
        QStringLiteral("Mouse Position Temp")};
}

QStringList ReadingSources::logSourceNames() {
    return {
        QStringLiteral("Maximum Temp"),
        QStringLiteral("Minimum Temp"),
        QStringLiteral("Average Temp"),
        QStringLiteral("Center Temp"),
        QStringLiteral("Temp Point 1"),
        QStringLiteral("Temp Point 2"),
        QStringLiteral("Temp Point 3"),
        QStringLiteral("Temp Point 4"),
        QStringLiteral("Temp Point 5"),
        QStringLiteral("Temp Point 6"),
        QStringLiteral("Temp Point 7"),
        QStringLiteral("Temp Point 8"),
        QStringLiteral("Temp Point 9"),
        QStringLiteral("Temp Point 10"),
        QStringLiteral("Line 1 Max Temp"),
        QStringLiteral("Line 1 Min Temp"),
        QStringLiteral("Line 1 Avg Temp"),
        QStringLiteral("Line 2 Max Temp"),
        QStringLiteral("Line 2 Min Temp"),
        QStringLiteral("Line 2 Avg Temp"),
        QStringLiteral("Line 3 Max Temp"),
        QStringLiteral("Line 3 Min Temp"),
        QStringLiteral("Line 3 Avg Temp"),
        QStringLiteral("Line 4 Max Temp"),
        QStringLiteral("Line 4 Min Temp"),
        QStringLiteral("Line 4 Avg Temp"),
        QStringLiteral("Line 5 Max Temp"),
        QStringLiteral("Line 5 Min Temp"),
        QStringLiteral("Line 5 Avg Temp"),
        QStringLiteral("ROI 1 Max Temp"),
        QStringLiteral("ROI 1 Min Temp"),
        QStringLiteral("ROI 1 Avg Temp"),
        QStringLiteral("ROI 2 Max Temp"),
        QStringLiteral("ROI 2 Min Temp"),
        QStringLiteral("ROI 2 Avg Temp"),
        QStringLiteral("ROI 3 Max Temp"),
        QStringLiteral("ROI 3 Min Temp"),
        QStringLiteral("ROI 3 Avg Temp"),
        QStringLiteral("ROI 4 Max Temp"),
        QStringLiteral("ROI 4 Min Temp"),
        QStringLiteral("ROI 4 Avg Temp"),
        QStringLiteral("ROI 5 Max Temp"),
        QStringLiteral("ROI 5 Min Temp"),
        QStringLiteral("ROI 5 Avg Temp"),
        QStringLiteral("ROI 6 Max Temp"),
        QStringLiteral("ROI 6 Min Temp"),
        QStringLiteral("ROI 6 Avg Temp"),
        QStringLiteral("ROI 7 Max Temp"),
        QStringLiteral("ROI 7 Min Temp"),
        QStringLiteral("ROI 7 Avg Temp"),
        QStringLiteral("ROI 8 Max Temp"),
        QStringLiteral("ROI 8 Min Temp"),
        QStringLiteral("ROI 8 Avg Temp"),
        QStringLiteral("ROI 9 Max Temp"),
        QStringLiteral("ROI 9 Min Temp"),
        QStringLiteral("ROI 9 Avg Temp"),
        QStringLiteral("ROI 10 Max Temp"),
        QStringLiteral("ROI 10 Min Temp"),
        QStringLiteral("ROI 10 Avg Temp"),
        QStringLiteral("Mouse Position Temp"),
        QStringLiteral("Thermal Sensor Drift")};
}

double ReadingSources::frameValue(int which) const {
    const LiveFrame* f = session_ ? session_->lastFrame() : nullptr;
    if (!f) return kNaN;
    switch (which) {
        case 0: return f->maximum;
        case 1: return f->minimum;
        case 2: return f->average;
        default: return f->centre;
    }
}

double ReadingSources::held(int slot, double now) const {
    if (!std::isnan(now)) {
        last_[slot] = now;
        return now;
    }
    return last_.value(slot, 0.0);
}

// The original read its TempPointsTemperatures / line / ROI arrays, which removing an element never cleared.
double ReadingSources::element(int kind, int index, const char* key) const {
    const int stat = key[0] == 'v' ? 0 : key[1] == 'a' ? 1 : key[1] == 'i' ? 2 : 3;  // value, max, min, average
    const int slot = (kind * 16 + index) * 4 + stat;
    double now = kNaN;
    if (measurements_) {
        const QVariantMap e = kind == 0 ? measurements_->spot(index) : kind == 1 ? measurements_->line(index) : measurements_->roi(index);
        if (e.value(QStringLiteral("active")).toBool()) now = e.value(QLatin1String(key)).toDouble();
    }
    return held(slot, now);
}

double ReadingSources::cursor() const { return held(-1, measurements_ ? measurements_->cursorValue() : kNaN); }

// 0-3 frame, 4-13 spots 1-10, 14-23 line 1-5 max/min, 24-43 ROI 1-10 max/min, 44 mouse position.
double ReadingSources::alarmValue(int s) const {
    if (s >= 0 && s <= 3) return frameValue(s);
    if (s >= 4 && s <= 13) return element(0, s - 4, "value");
    if (s >= 14 && s <= 23) return element(1, (s - 14) / 2, (s - 14) % 2 == 0 ? "max" : "min");
    if (s >= 24 && s <= 43) return element(2, (s - 24) / 2, (s - 24) % 2 == 0 ? "max" : "min");
    if (s == 44) return cursor();
    return kNaN;
}

// 0-3 frame, 4-13 spots, 14-28 line 1-5 max/min/avg, 29-58 ROI 1-10 max/min/avg, 59 mouse, 60 sensor drift.
double ReadingSources::logValue(int s) const {
    static const char* const kStats[3] = {"max", "min", "average"};
    if (s >= 0 && s <= 3) return frameValue(s);
    if (s >= 4 && s <= 13) return element(0, s - 4, "value");
    if (s >= 14 && s <= 28) return element(1, (s - 14) / 3, kStats[(s - 14) % 3]);
    if (s >= 29 && s <= 58) return element(2, (s - 29) / 3, kStats[(s - 29) % 3]);
    if (s == 59) return cursor();
    if (s == 60 && session_ && session_->lastFrame()) return session_->sensorDrift();  // SensorTemperatureCalDrift
    return kNaN;
}

}  // namespace ircam::app

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Undo and redo for what the user places on the live view (design 2026-12-12 Part A): spots, lines, ROIs, the
// dual-palette box, the zoom box and the element colours. Before each change the caller saves a checkpoint (one per
// drag, one per menu action); undo restores the last checkpoint that differs from the current state, so a click that
// changed nothing costs no step. Camera, palette, unit and view settings are not part of it.
#pragma once

#include <optional>
#include <utility>
#include <vector>

#include <QObject>
#include <QRectF>
#include <QString>

#include "measurement_model.h"

namespace ircam::app {

class LiveSession;
class StatusLog;

class UndoHistory : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
public:
    static constexpr int kDepth = 100;

    UndoHistory(MeasurementModel* measurements, LiveSession* session, StatusLog* log, QObject* parent = nullptr);

    Q_INVOKABLE void checkpoint(const QString& what);  // the state before a change named `what` ("move TM2")
    Q_INVOKABLE bool undo();
    Q_INVOKABLE bool redo();
    bool canUndo() const { return !undo_.empty() || (pending_ && !(pending_->second == capture())); }
    bool canRedo() const { return !redo_.empty() && !(pending_ && !(pending_->second == capture())); }  // a change since ends redo

signals:
    void changed();

private:
    struct Snapshot {
        MeasurementModel::State elements;
        QRectF dualBox, zoomBox;
        bool operator==(const Snapshot& o) const { return elements == o.elements && dualBox == o.dualBox && zoomBox == o.zoomBox; }
    };
    Snapshot capture() const;
    void apply(const Snapshot& s);
    // The last checkpoint becomes a step only once something changed after it (a click that changed nothing neither
    // takes a place in the history nor clears the redo steps).
    void commitPending();

    MeasurementModel* measurements_;
    LiveSession* session_;
    StatusLog* log_;
    std::vector<std::pair<QString, Snapshot>> undo_, redo_;
    std::optional<std::pair<QString, Snapshot>> pending_;
    bool applying_ = false;
};

}  // namespace ircam::app

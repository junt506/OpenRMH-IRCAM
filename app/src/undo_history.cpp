// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "undo_history.h"

#include "live_session.h"
#include "status_log.h"

namespace ircam::app {

UndoHistory::UndoHistory(MeasurementModel* measurements, LiveSession* session, StatusLog* log, QObject* parent)
    : QObject(parent), measurements_(measurements), session_(session), log_(log) {}

UndoHistory::Snapshot UndoHistory::capture() const {
    return {measurements_->state(), session_->dualBox(), session_->zoomBox()};
}

void UndoHistory::apply(const Snapshot& s) {
    applying_ = true;
    measurements_->restore(s.elements);
    session_->restoreBoxes(s.dualBox, s.zoomBox);
    applying_ = false;
}

void UndoHistory::commitPending() {
    if (!pending_) return;
    if (!(pending_->second == capture())) {
        undo_.push_back(std::move(*pending_));
        if (int(undo_.size()) > kDepth) undo_.erase(undo_.begin());
        redo_.clear();
    }
    pending_.reset();
}

void UndoHistory::checkpoint(const QString& what) {
    if (applying_) return;
    commitPending();
    pending_.emplace(what, capture());
    emit changed();
}

bool UndoHistory::undo() {
    commitPending();
    const Snapshot now = capture();
    while (!undo_.empty()) {
        auto [what, before] = undo_.back();
        undo_.pop_back();
        if (before == now) continue;  // a checkpoint nothing followed
        redo_.emplace_back(what, now);
        apply(before);
        log_->writeLine(("Undo: " + what).toStdString(), StatusType::Normal);
        emit changed();
        return true;
    }
    emit changed();
    return false;
}

bool UndoHistory::redo() {
    commitPending();  // a change since the undo clears the redo steps
    if (redo_.empty()) return false;
    auto [what, after] = redo_.back();
    redo_.pop_back();
    undo_.emplace_back(what, capture());
    apply(after);
    log_->writeLine(("Redo: " + what).toStdString(), StatusType::Normal);
    emit changed();
    return true;
}

}  // namespace ircam::app

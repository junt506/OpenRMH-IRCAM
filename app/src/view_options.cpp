// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "view_options.h"

#include <algorithm>
#include <cmath>

#include "ircam/live_pipeline.h"
#include "live_session.h"
#include "status_log.h"

namespace ircam::app {

ViewOptions::ViewOptions(LiveSession* session, StatusLog* log, QObject* parent) : QObject(parent), session_(session), log_(log) {
    connect(session_, &LiveSession::pipelineChanged, this, [this] { applyToPipeline(); });
    connect(session_, &LiveSession::stateChanged, this, &ViewOptions::changed);  // the manual range after a unit change
    connect(session_, &LiveSession::frameProcessed, this, [this] {
        if (!seedPending_ || !session_->lastFrame()) return;
        seedPending_ = false;
        if (LivePipeline* pipe = session_->pipeline()) pipe->colorBar().resetOffsets();
        session_->settings().manualMax = session_->lastFrame()->maximum;
        session_->settings().manualMin = session_->lastFrame()->minimum;
        emit changed();
    });
}

void ViewOptions::applyToPipeline() {
    LivePipeline* pipe = session_->pipeline();
    if (!pipe) return;
    pipe->colorBar().setWheelStep(float(step_));
    if (std::abs(pipe->sharpeningSigma() - float(sigma_)) > 1e-6f) pipe->setSharpeningSigma(float(sigma_));
}

int ViewOptions::rangeMode() const {
    const auto& r = session_->settings().range;
    if (r.manual && !r.manualHigh && !r.manualLow) return 1;
    if (!r.manual && r.manualHigh && !r.manualLow) return 2;
    if (!r.manual && !r.manualHigh && r.manualLow) return 3;
    return 0;
}

// autoToolStripMenuItem_Click and the three manual handlers: the flags; a manual mode resets the wheel offsets and
// starts its range from the frame's current maximum and minimum.
void ViewOptions::setRangeMode(int mode) {
    if (mode < 0 || mode > 3) return;
    LiveViewSettings& s = session_->settings();
    s.range = ColorBarModel::RangeFlags{mode == 1, mode == 2, mode == 3};
    if (mode != 0) {
        if (LivePipeline* pipe = session_->pipeline()) pipe->colorBar().resetOffsets();
        if (const LiveFrame* f = session_->lastFrame()) {
            s.manualMax = f->maximum;  // ColorBarInitialManualRangeMaxTemp = MaximumTemperature
            s.manualMin = f->minimum;
        } else {
            seedPending_ = true;  // no camera yet: the first frame gives the range (not a flat 0 .. 0)
        }
    } else {
        seedPending_ = false;
    }
    emit changed();
}

void ViewOptions::setManualRange(double maxTemperature, double minTemperature) {
    if (LivePipeline* pipe = session_->pipeline()) pipe->colorBar().resetOffsets();
    session_->settings().manualMax = maxTemperature;
    session_->settings().manualMin = minTemperature;
    emit changed();
}

void ViewOptions::rangeDialogAlreadyOpen() {
    if (log_) log_->writeLine("Colorbar Range Dialog Is Already Open!", StatusType::Normal);
}

void ViewOptions::toggleToolsPanel() {
    if (toolsUndocked_) {
        if (log_) log_->writeLine("Live View Tools Panel Is Undocked.", StatusType::Warning);
        return;
    }
    setToolsVisible(!toolsVisible_);
}

void ViewOptions::undockTools() {
    toolsUndocked_ = true;
    toolsVisible_ = false;  // LiveViewToolsPanelVisibilityFlag = false: the docked panel hides
    emit changed();
}

void ViewOptions::toolsWindowClosed() {
    toolsUndocked_ = false;
    toolsVisible_ = true;
    emit changed();
}

void ViewOptions::rangeValuesOutOfRange() {
    if (log_) log_->writeLine("Values Entered Were to Large Or To Low!", StatusType::Error);
}

double ViewOptions::frameMaximum() const { return session_->lastFrame() ? session_->lastFrame()->maximum : 0.0; }
double ViewOptions::frameMinimum() const { return session_->lastFrame() ? session_->lastFrame()->minimum : 0.0; }

double ViewOptions::manualMax() const { return session_->settings().manualMax; }
double ViewOptions::manualMin() const { return session_->settings().manualMin; }

void ViewOptions::setColorBarTicks(int ticks) {
    if (!tickChoices().contains(ticks)) return;
    ticks_ = ticks;
    emit changed();
}

void ViewOptions::setWheelStep(double step) {
    const QVariantList choices = stepChoices();
    const auto it = std::find_if(choices.begin(), choices.end(), [&](const QVariant& v) { return std::abs(v.toDouble() - step) < 1e-9; });
    if (it == choices.end()) return;
    step_ = it->toDouble();
    applyToPipeline();
    emit changed();
}

void ViewOptions::setCentreTrack(bool on) {
    centre_ = on;
    emit changed();
}

bool ViewOptions::fullPaletteAdjust() const { return session_->settings().adaptFullPaletteRange; }
void ViewOptions::setFullPaletteAdjust(bool on) {
    session_->settings().adaptFullPaletteRange = on;
    emit changed();
}
bool ViewOptions::livePaletteRange() const { return session_->settings().livePaletteRangeScaling; }
void ViewOptions::setLivePaletteRange(bool on) {
    session_->settings().livePaletteRangeScaling = on;
    emit changed();
}
bool ViewOptions::dualPaletteRange() const { return session_->settings().dualPaletteRangeScaling; }
void ViewOptions::setDualPaletteRange(bool on) {
    session_->settings().dualPaletteRangeScaling = on;
    emit changed();
}
bool ViewOptions::edgeFocusAssist() const { return session_->settings().showUnsharpMask; }
void ViewOptions::setEdgeFocusAssist(bool on) {
    session_->settings().showUnsharpMask = on;
    emit changed();
}

void ViewOptions::setColorBarVisible(bool on) {
    barVisible_ = on;
    emit changed();
}
void ViewOptions::setToolsVisible(bool on) {
    toolsVisible_ = on;
    emit changed();
}
void ViewOptions::setToolsUndocked(bool on) {
    toolsUndocked_ = on;
    emit changed();
}

double ViewOptions::sharpeningStrength() const { return session_->settings().sharpeningStrength; }
void ViewOptions::setSharpeningStrength(double v) {
    session_->settings().sharpeningStrength = float(std::clamp(v, 0.0, 10.0));  // _GaussianUnSharpStrength_*
    emit changed();
}

void ViewOptions::setSharpeningDeviation(double v) {
    sigma_ = std::clamp(v, 0.2, 2.0);  // _GaussianStandardDeviation_*
    applyToPipeline();                 // NewGaussianKernelMaskGenerateFlag
    emit changed();
}

void ViewOptions::setLiveUndocked(bool on) {
    if (on == liveUndocked_) return;
    liveUndocked_ = on;
    emit changed();
}

void ViewOptions::setSettingsUndocked(bool on) {
    if (on == settingsUndocked_) return;
    settingsUndocked_ = on;
    emit changed();
}

}  // namespace ircam::app

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// LiveViewTools (src/LiveViewTools.h): the live view's tool panel. The author's 25 icon buttons at their designer
// positions (64 x 48, flat, grey 40, a lime border while a feature is on), the three palette boxes, the legacy
// tooltips, and the live-view hotkeys of HandleLiveViewButtonsHotKeyFunctions. Buttons whose feature is not ported
// yet are disabled and say so in their tooltip.
#pragma once

#include <array>

#include <QColor>
#include <QString>
#include <QWidget>

#include "tool_controller.h"

class QComboBox;
class QPushButton;

namespace ircam::app {

class LiveView;
class StatusPanel;

class LiveViewTools : public QWidget {
    Q_OBJECT
public:
    using Button = ToolController::Tool;
    static constexpr int ButtonCount = ToolController::ToolCount;
    static constexpr Button RunStop = ToolController::RunStop, Calibrate = ToolController::Calibrate,
        TempRange = ToolController::TempRange, MaxTrack = ToolController::MaxTrack, MinTrack = ToolController::MinTrack,
        CentreTrack = ToolController::CentreTrack, Sharpen = ToolController::Sharpen,
        EnhancedRes = ToolController::EnhancedRes, FixedAspect = ToolController::FixedAspect,
        UnitC = ToolController::UnitC, UnitF = ToolController::UnitF, UnitK = ToolController::UnitK,
        Statistics = ToolController::Statistics;
    using Unit = ToolController::Unit;
    static inline const QColor kIdle = ToolController::kIdle, kOn = ToolController::kOn,
                               kStopped = ToolController::kStopped, kSingle = ToolController::kSingle;

    LiveViewTools(LiveView* view, StatusPanel* status, QWidget* parent = nullptr);

    ToolController* controller() { return &controller_; }
    QPushButton* button(Button b) const { return buttons_[b]; }
    QColor borderColour(Button b) const { return controller_.border(b); }
    QComboBox* livePaletteBox() const { return live_; }
    QComboBox* dualPaletteBox() const { return dual_; }
    QComboBox* backgroundPaletteBox() const { return background_; }

    void press(Button b) { controller_.press(b); }                                     // as clicking it
    bool handleHotKey(QChar key) { return controller_.hotKey(QString(key)); }           // HandleLiveViewButtons...
    void triggerSingleFrame() { controller_.triggerSingleFrame(); }                    // hotkey O
    Unit unit() const { return controller_.unit(); }
    void syncFromView();  // repaint the borders from the controller's state

    QSize sizeHint() const override { return {172, 888}; }

private:
    LiveView* view_;
    ToolController controller_;
    std::array<QPushButton*, ButtonCount> buttons_{};
    std::array<QColor, ButtonCount> shown_{};
    QComboBox *live_ = nullptr, *dual_ = nullptr, *background_ = nullptr;
};

}  // namespace ircam::app

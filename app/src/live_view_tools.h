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

class QComboBox;
class QPushButton;

namespace ircam::app {

class LiveView;
class StatusPanel;

class LiveViewTools : public QWidget {
    Q_OBJECT
public:
    enum Button {
        RunStop, Calibrate, TempRange, MaxTrack, MinTrack, CentreTrack, AddSpot, AddLine, Histogram, AddRoi,
        CursorTrack, DualPalette, UltraRes, Sharpen, EnhancedRes, FixedAspect, Snapshot, ScreenCapture, Recording,
        UnitC, PeriodicTrigger, UnitK, SaveCsv, UnitF, Statistics, ButtonCount
    };
    enum class Unit { Celsius = 1, Fahrenheit = 2, Kelvin = 3 };  // TempUnitState / the unit buttons' Tag

    static inline const QColor kIdle{40, 40, 40}, kOn{0, 255, 0}, kStopped{255, 0, 0}, kSingle{255, 255, 0};

    LiveViewTools(LiveView* view, StatusPanel* status, QWidget* parent = nullptr);

    QPushButton* button(Button b) const { return buttons_[b]; }
    QColor borderColour(Button b) const { return borders_[b]; }
    QComboBox* livePaletteBox() const { return live_; }
    QComboBox* dualPaletteBox() const { return dual_; }
    QComboBox* backgroundPaletteBox() const { return background_; }

    void press(Button b);  // as clicking it
    // HandleLiveViewButtonsHotKeyFunctions: true if the key is a live-view hotkey (handled, or not ported yet).
    bool handleHotKey(QChar key);
    void triggerSingleFrame();  // hotkey O

    Unit unit() const { return unit_; }
    void syncFromView();  // the buttons' borders from the live view's state (after Run/Stop changes elsewhere)

    QSize sizeHint() const override { return {172, 888}; }

private:
    void setBorder(Button b, const QColor& c);
    void changeUnit(Unit u);

    LiveView* view_;
    StatusPanel* status_;
    std::array<QPushButton*, ButtonCount> buttons_{};
    std::array<QColor, ButtonCount> borders_{};
    QComboBox *live_ = nullptr, *dual_ = nullptr, *background_ = nullptr;
    Unit unit_ = Unit::Celsius;
    bool single_ = false;
};

}  // namespace ircam::app

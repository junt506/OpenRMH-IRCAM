// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The colour bar menu (ColorBarContextStrip), the sharpening options, Edge Focus Assist and the tools-panel / colour
// bar visibility of the original's live view (LiveViewStream.h), colorbar-menu design 2026-12-14, with the
// original's choices, defaults and side effects. Options that live in the camera's pipeline (the wheel step, the
// unsharp deviation) are applied again to each camera opened. In memory, as the original without its session presets.
#pragma once

#include <QObject>
#include <QVariantList>

namespace ircam::app {

class LiveSession;
class StatusLog;

class ViewOptions : public QObject {
    Q_OBJECT
    Q_PROPERTY(int rangeMode READ rangeMode WRITE setRangeMode NOTIFY changed)  // 0 Auto, 1 Manual, 2 High, 3 Low
    Q_PROPERTY(int colorBarTicks READ colorBarTicks WRITE setColorBarTicks NOTIFY changed)
    Q_PROPERTY(double wheelStep READ wheelStep WRITE setWheelStep NOTIFY changed)
    Q_PROPERTY(bool centreTrack READ centreTrack WRITE setCentreTrack NOTIFY changed)
    Q_PROPERTY(bool fullPaletteAdjust READ fullPaletteAdjust WRITE setFullPaletteAdjust NOTIFY changed)
    Q_PROPERTY(bool livePaletteRange READ livePaletteRange WRITE setLivePaletteRange NOTIFY changed)
    Q_PROPERTY(bool dualPaletteRange READ dualPaletteRange WRITE setDualPaletteRange NOTIFY changed)
    Q_PROPERTY(bool edgeFocusAssist READ edgeFocusAssist WRITE setEdgeFocusAssist NOTIFY changed)
    Q_PROPERTY(bool colorBarVisible READ colorBarVisible WRITE setColorBarVisible NOTIFY changed)
    Q_PROPERTY(bool toolsVisible READ toolsVisible WRITE setToolsVisible NOTIFY changed)
    Q_PROPERTY(bool toolsUndocked READ toolsUndocked WRITE setToolsUndocked NOTIFY changed)
    // LiveViewUndockButton / ThermalCAMUndockButton: the live view / the camera (settings) screen in its own window.
    // Not saved, as the original's docking states.
    Q_PROPERTY(bool liveUndocked READ liveUndocked WRITE setLiveUndocked NOTIFY changed)
    Q_PROPERTY(bool settingsUndocked READ settingsUndocked WRITE setSettingsUndocked NOTIFY changed)
    Q_PROPERTY(double sharpeningStrength READ sharpeningStrength WRITE setSharpeningStrength NOTIFY changed)
    Q_PROPERTY(double sharpeningDeviation READ sharpeningDeviation WRITE setSharpeningDeviation NOTIFY changed)
    Q_PROPERTY(double manualMax READ manualMax NOTIFY changed)
    Q_PROPERTY(double manualMin READ manualMin NOTIFY changed)
    Q_PROPERTY(QVariantList tickChoices READ tickChoices CONSTANT)
    Q_PROPERTY(QVariantList stepChoices READ stepChoices CONSTANT)
public:
    ViewOptions(LiveSession* session, StatusLog* log, QObject* parent = nullptr);

    int rangeMode() const;
    void setRangeMode(int mode);
    int colorBarTicks() const { return ticks_; }
    void setColorBarTicks(int ticks);  // RMH_ColorBar_ChangeColorBarAmountOfTemperatureTick
    double wheelStep() const { return step_; }
    void setWheelStep(double step);  // RMH_ColorBar_ChangeManualRangeMouseWheelStepSize
    bool centreTrack() const { return centre_; }
    void setCentreTrack(bool on);  // ColorBarCenterTrackEnableFlag
    bool fullPaletteAdjust() const;
    void setFullPaletteAdjust(bool on);  // AdaptFullColorBarPaletteRangeFlag
    bool livePaletteRange() const;
    void setLivePaletteRange(bool on);  // LiveViewPaletteRangeScalingEnableFlag
    bool dualPaletteRange() const;
    void setDualPaletteRange(bool on);  // DualPaletteRangeScalingEnableFlag
    bool edgeFocusAssist() const;
    void setEdgeFocusAssist(bool on);  // ShowUnsharpenMaskImageFlag
    bool colorBarVisible() const { return barVisible_; }
    void setColorBarVisible(bool on);
    bool toolsVisible() const { return toolsVisible_; }
    void setToolsVisible(bool on);
    bool toolsUndocked() const { return toolsUndocked_; }
    bool liveUndocked() const { return liveUndocked_; }
    void setLiveUndocked(bool on);
    bool settingsUndocked() const { return settingsUndocked_; }
    void setSettingsUndocked(bool on);
    void setToolsUndocked(bool on);
    double sharpeningStrength() const;
    void setSharpeningStrength(double v);  // ImageSharpeningStrength, 0..10
    double sharpeningDeviation() const { return sigma_; }
    void setSharpeningDeviation(double v);  // ImageUnSharpeningSigma, 0.2..2 (a new kernel)
    double manualMax() const;
    double manualMin() const;
    // ColorBarRangeDialog (Apply / OK): the offsets reset, the manual range set.
    Q_INVOKABLE void setManualRange(double maxTemperature, double minTemperature);
    // ShowColorbarTemperatureRangeDialogForm when the dialog is already shown.
    Q_INVOKABLE void rangeDialogAlreadyOpen();
    Q_INVOKABLE void rangeValuesOutOfRange();  // "Values Entered Were to Large Or To Low!" (the dialog falls back to 50 / 20)
    Q_INVOKABLE double frameMaximum() const;  // MaximumTemperature (0 without a frame): the range dialog's start
    Q_INVOKABLE double frameMinimum() const;
    Q_INVOKABLE void toggleToolsPanel();   // toggleToolsPanelVisibilityToolStripMenuItem_Click
    Q_INVOKABLE void undockTools();        // undockToolsPanelToolStripMenuItem_Click: its own window
    Q_INVOKABLE void toolsWindowClosed();  // the tools return to the rail

    static QVariantList tickChoices() { return {5, 10, 15, 20}; }
    static QVariantList stepChoices() { return {10.0, 5.0, 1.0, 0.5, 0.2, 0.1}; }

signals:
    void changed();

private:
    void applyToPipeline();  // the wheel step and the deviation, to a newly opened camera's pipeline

    LiveSession* session_;
    StatusLog* log_;
    int ticks_ = 15;              // NmbOfColorBarTempTicks
    double step_ = 1.0;           // the colour bar's wheel step
    double sigma_ = 2.0;          // ImageUnSharpeningSigma
    bool centre_ = false;
    bool seedPending_ = false;  // a manual mode chosen without a frame: its range starts from the next frame
    bool barVisible_ = true, toolsVisible_ = true, toolsUndocked_ = false, liveUndocked_ = false, settingsUndocked_ = false;
};

}  // namespace ircam::app

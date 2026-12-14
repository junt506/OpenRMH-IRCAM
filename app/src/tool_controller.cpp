// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "tool_controller.h"

#include "calibration_controller.h"

#include "histogram_model.h"
#include "statistics_model.h"

#include "capture_controller.h"
#include "data_logger.h"
#include "periodic_triggers.h"

#include "live_session.h"
#include "measurement_model.h"
#include "status_log.h"

namespace ircam::app {
namespace {

struct Spec {
    const char* name;  // the designer's control name, also its icon
    const char* tip;   // LiveViewTooTips text (LiveViewTools.h)
    bool ported;
};

constexpr Spec kSpecs[ToolController::ToolCount] = {
    {"LiveViewRunStopButton", "Live Vew Run/Stop\nRun/Stop HotKey: H\nSingle Trigger HotKey: O", true},
    {"CalibrateCameraButton", "Calibrate Camera\nHotKey: Q", true},
    {"TempRangeButton", "Change Temperature Range\nHotKey: T", true},
    {"MaxTempTrackButton", "Track Maximum Temperature\nHotKey: 1", true},
    {"MinTempTrackButton", "Track Minimum Temperature\nHotKey: 2", true},
    {"CenterTempTrackButton", "Track Center Temperature\nHotKey: 3", true},
    {"AddTempMeasButton", "Add Temperature Measurement\nHotKey: 4", true},
    {"AddTempSpecLineButton", "Add Temperature Spectrum Line\nHotKey: 5", true},
    {"ShowLineHistButton", "Show Live View Histogram\nHotKey: 6", true},
    {"AddROIMeasButton", "Add Region Of Interest\nAdjustable Box\nHotKey: 7", true},
    {"CursorTempTrackButton", "Track Mouse Cursor \nTemperature\nHotKey: 8", true},
    {"DualColorPaletteButton", "Toggle Live View\nDual Color Palette Box\nHotKey: 9", true},
    {"UltraResolutionButton", "Toggle Ultra \nResolution Mode\nHotKey: U", true},
    {"ImageSharpButton", "Toggle Live View \nImage Sharpening\nHotKey: Y", true},
    {"EnhancedResButton", "Toggle Enhanced \nResolution Mode\nHotKey: X", true},
    {"FixedAspectRatioButton", "Toggle Live View \nFixed Aspect Ratio\nHotKey: A", true},
    {"SnapshotButton", "Take Live View\nSnapshot\nHotKey: S", true},
    {"RecordButton", "Open Screen Capture Tool\nHotKey: V", true},
    {"RecordingButton", "Record Live View Data\nFor Post-Analysis.\nClick To Toggle Start/Stop", true},
    {"TempUnitCButton", "Change Temperature Unit: Celsius\nHotKey: C", true},
    {"PeriodicTimerTriggerButton", "Start Periodic Trigger Timer\nHotKey: P", true},
    {"TempUnitKButton", "Change Temperature Unit: Kelvin\nHotKey: K", true},
    {"SaveTempFrameDataButton", "Save Full Frame \nTemperature Data\nTo CSV FIle.", true},
    {"TempUnitFButton", "Change Temperature Unit: Fahrenheit\nHotKey: F", true},
    {"ShowLiveViewStatisticsButton", "Show Live View Statistics", true},
};

bool valid(int tool) { return tool >= 0 && tool < ToolController::ToolCount; }

}  // namespace

ToolController::ToolController(LiveSession* session, StatusLog* log, QObject* parent)
    : QObject(parent), session_(session), log_(log) {
    connect(session_, &LiveSession::stateChanged, this, [this] {
        if (session_->running()) single_ = false;  // Run clears the single-trigger colour
        emit changed();
    });
}

bool ToolController::ported(int tool) const {
    if (!valid(tool) || !kSpecs[tool].ported) return false;
    const bool needsModel = tool == AddSpot || tool == AddLine || tool == AddRoi || tool == CursorTrack;
    const bool needsCaptures = tool == Snapshot || tool == ScreenCapture || tool == Recording || tool == SaveCsv;
    return (!needsModel || measurements_ != nullptr) && (!needsCaptures || captures_ != nullptr) && (tool != PeriodicTrigger || periodic_ != nullptr) &&
           (tool != Statistics || statistics_ != nullptr) && (tool != Histogram || histogram_ != nullptr) &&
           ((tool != Calibrate && tool != TempRange) || calibration_ != nullptr);
}

void ToolController::setCaptures(CaptureController* captures) {
    if (captures_) disconnect(captures_, nullptr, this, nullptr);
    captures_ = captures;
    if (captures_) connect(captures_, &CaptureController::recordingChanged, this, &ToolController::changed);
    emit changed();
}

void ToolController::setHistogram(HistogramModel* histogram) {
    if (histogram_) disconnect(histogram_, nullptr, this, nullptr);
    histogram_ = histogram;
    if (histogram_) connect(histogram_, &HistogramModel::changed, this, &ToolController::changed);
    emit changed();
}

void ToolController::setCalibration(CalibrationController* calibration) {
    if (calibration_) disconnect(calibration_, nullptr, this, nullptr);
    calibration_ = calibration;
    if (calibration_) connect(calibration_, &CalibrationController::changed, this, &ToolController::changed);
    emit changed();
}

void ToolController::setStatistics(StatisticsModel* statistics) {
    statistics_ = statistics;
    emit changed();
}

void ToolController::setAutomation(PeriodicTriggers* periodic, DataLogger* logger) {
    if (periodic_) disconnect(periodic_, nullptr, this, nullptr);
    periodic_ = periodic;
    logger_ = logger;
    if (periodic_) connect(periodic_, &PeriodicTriggers::changed, this, &ToolController::changed);
    emit changed();
}

void ToolController::setMeasurements(MeasurementModel* measurements) {
    if (measurements_) disconnect(measurements_, nullptr, this, nullptr);
    measurements_ = measurements;
    if (measurements_) connect(measurements_, &MeasurementModel::changed, this, &ToolController::changed);
    emit changed();
}

QString ToolController::toolTip(int tool) const {
    if (!valid(tool)) return {};
    QString tip = QString::fromLatin1(kSpecs[tool].tip);
    if (!ported(tool)) tip += QStringLiteral("\n(not ported yet)");  // also when this app has no model for it
    return tip;
}

QString ToolController::controlName(int tool) const { return valid(tool) ? QString::fromLatin1(kSpecs[tool].name) : QString(); }

QColor ToolController::border(int tool) const {
    const LiveSession& s = *session_;
    auto on = [](bool b) { return b ? kOn : kIdle; };
    switch (tool) {
        // Run lime, Stop red; a single trigger turns it yellow until Run/Stop is pressed again (the legacy colours).
        case RunStop: return single_ ? kSingle : s.running() ? kOn : kStopped;
        case Sharpen: return on(session_->settings().sharpening);
        case EnhancedRes: return on(s.upscale() != render::Upscale::Nearest);
        case FixedAspect: return on(s.fixedAspect());
        case MaxTrack: return on(session_->tracking().maximum);
        case MinTrack: return on(session_->tracking().minimum);
        case CentreTrack: return on(session_->tracking().centre);
        case UnitC: return on(unit_ == Unit::Celsius);
        case UnitF: return on(unit_ == Unit::Fahrenheit);
        case UnitK: return on(unit_ == Unit::Kelvin);
        case DualPalette: return on(s.dualPaletteEnabled());
        case Recording: return captures_ && captures_->recording() ? QColor(Qt::red) : kIdle;  // red while recording
        case PeriodicTrigger: return on(periodic_ && periodic_->running());
        case Histogram: return on(histogram_ && histogram_->enabled());  // RMH_ThermalViewer_EnableLiveViewHistogram
        case UltraRes: return on(s.ultraResolution());  // RMH_ThermalViewer_ToggleLiveViewUltraResolution
        case Calibrate: return on(calibration_ && calibration_->calibrating());  // lime while the shutter is closed
        case TempRange:  // yellow while switching, lime in the high range
            if (calibration_ && calibration_->rangeSwitching()) return kSingle;
            return on(calibration_ && calibration_->highRange());
        case CursorTrack: return on(measurements_ && measurements_->cursorEnabled());
        case AddSpot: case AddLine: case AddRoi: {
            if (!measurements_) return kIdle;
            const ElementKind k = tool == AddSpot ? ElementKind::Spot : tool == AddLine ? ElementKind::Line : ElementKind::Roi;
            if (measurements_->refused(k)) return QColor(255, 0, 255);  // Magenta: the limit was reached
            return on(measurements_->count(k) > 0);
        }
        default: return kIdle;
    }
}

bool ToolController::enabled(int tool) const {
    if (!ported(tool)) return false;
    // While a recording runs the size is fixed: the original disabled the button only when Ultra was on at the start,
    // and its U hotkey bypassed even that (frames of the other size went into the open file). Here both, always.
    if (tool == UltraRes && captures_ && captures_->recording()) return false;
    return true;
}

void ToolController::press(int tool) {
    if (!enabled(tool)) return;
    LiveSession& s = *session_;
    switch (tool) {
        case RunStop:  // RMH_ThermalViewer_ToggleLiveViewStreamRunStop
            single_ = false;
            s.setRunning(!s.running());
            break;
        case MaxTrack: s.tracking().maximum = !s.tracking().maximum; break;  // RMH_ThermalViewer_Toggle...Tracking
        case MinTrack: s.tracking().minimum = !s.tracking().minimum; break;
        case CentreTrack: s.tracking().centre = !s.tracking().centre; break;
        case Sharpen: s.settings().sharpening = !s.settings().sharpening; break;
        case EnhancedRes:  // RMH_OpenGL_EnableTextureLinearInterpolation
            s.setUpscale(s.upscale() == render::Upscale::Nearest ? s.smoothUpscale() : render::Upscale::Nearest);
            break;
        case FixedAspect: s.setFixedAspect(!s.fixedAspect()); break;
        case DualPalette: s.setDualPaletteEnabled(!s.dualPaletteEnabled()); break;  // DualColorPaletteButton_Click
        case AddSpot: measurements_->add(int(ElementKind::Spot)); break;            // ...AddTemperatureMeasurement...
        case AddLine: measurements_->add(int(ElementKind::Line)); break;            // ...AddTemperatureLine...
        case AddRoi: measurements_->add(int(ElementKind::Roi)); break;              // ...AddRegionOfInterestBox...
        case CursorTrack: measurements_->setCursorEnabled(!measurements_->cursorEnabled()); break;
        case UnitC: changeUnit(Unit::Celsius); break;
        case UnitF: changeUnit(Unit::Fahrenheit); break;
        case UnitK: changeUnit(Unit::Kelvin); break;
        case Snapshot: captures_->snapshot(); break;               // RMH_ThermalViewer_SaveLiveViewSnapshot
        case ScreenCapture: captures_->openScreenRecorder(); break;  // RMH_ThermalViewer_OpenDefaultVideoCapturingApp
        case Recording: captures_->toggleRecording(); break;       // RMH_ThermalViewer_StartStopVideoRecording
        case SaveCsv: captures_->saveTemperatures(); break;        // ..._SaveFullFrameTemperatureDataToCSVFile
        case PeriodicTrigger: periodic_->toggle(); break;          // PeriodicTimerTriggerButton_Click
        case Statistics: statistics_->open(); break;               // ShowLiveViewStatisticsButton_Click
        case Histogram: histogram_->toggle(); break;               // ShowLineHistButton_Click
        case UltraRes: s.setUltraResolution(!s.ultraResolution()); break;  // UltraResolutionButton_Click
        case Calibrate: calibration_->calibrate(); break;          // CalibrateCameraButton_Click
        case TempRange: calibration_->toggleRange(); break;        // TempRangeButton_Click
        default: break;
    }
    emit changed();
}

void ToolController::triggerSingleFrame() {
    session_->triggerSingleFrame();
    single_ = true;
    emit changed();
}

void ToolController::changeUnit(Unit u) {
    // RMH_ThermalViewer_ChangeTemperatureUnit: nothing happens when the unit is already selected.
    if (u == unit_) return;
    unit_ = u;
    QString unit;
    float scale = 1.0f, offset = 0.0f;
    const char* message = "";
    switch (u) {
        case Unit::Celsius:
            unit = QStringLiteral("°C");
            message = "Temperature Measurement Unit Changed To: Celsius.";
            break;
        case Unit::Fahrenheit:
            unit = QStringLiteral("°F");
            scale = 1.8f;
            offset = 32.0f;
            message = "Temperature Measurement Unit Changed To: Fahrenheit.";
            break;
        case Unit::Kelvin:
            unit = QStringLiteral("K");
            offset = 273.15f;
            message = "Temperature Measurement Unit Changed To: Kelvin.";
            break;
    }
    // TempUnitCButton_Click: re-read the frame's temperatures in the new unit and restart the manual colour-bar range
    // from them (ColorBarInitialManualRangeMax/MinTemp). Done before the unit is announced, so nothing shows a value
    // in one unit with the other's symbol.
    if (const LiveFrame* f = session_->lastFrame()) {
        LiveViewSettings& st = session_->settings();
        session_->pipeline()->readTemperatures(scale, offset);
        st.manualMax = f->maximum;
        st.manualMin = f->minimum;
    }
    session_->setUnit(unit, scale, offset);
    log_->writeLine(message, StatusType::Normal);
}

bool ToolController::hotKey(const QString& key) {
    if (key.size() != 1) return false;
    switch (key.front().toUpper().unicode()) {
        case '1': press(MaxTrack); return true;
        case '2': press(MinTrack); return true;
        case '3': press(CentreTrack); return true;
        case '4': press(AddSpot); return true;
        case '5': press(AddLine); return true;
        case '6': press(Histogram); return true;
        case '7': press(AddRoi); return true;
        case '8': press(CursorTrack); return true;
        case '9': press(DualPalette); return true;
        case 'H': press(RunStop); return true;
        case 'O': triggerSingleFrame(); return true;
        case 'Y': press(Sharpen); return true;
        case 'X': press(EnhancedRes); return true;
        case 'A': press(FixedAspect); return true;
        case 'C': press(UnitC); return true;
        case 'F': press(UnitF); return true;
        case 'K': press(UnitK); return true;
        case 'R': session_->rotateCw(); return true;  // LiveViewStream_KeyPress: RMH_OpenGL_RotateLiveViewCW
        case 'S': press(Snapshot); return true;
        case 'V': press(ScreenCapture); return true;
        case 'P': press(PeriodicTrigger); return true;
        case 'M':  // LiveViewStream_KeyPress: RMH_ThermalViewer_StartDataLogging
            if (logger_) logger_->start();
            return true;
        case 'N':  // RMH_ThermalViewer_StopDataLogging
            if (logger_) logger_->stop();
            return true;
        case 'Q': press(Calibrate); return true;
        case 'T': press(TempRange); return true;
        case 'U': press(UltraRes); return true;  // LiveViewStream_KeyPress
        default: return false;
    }
}

}  // namespace ircam::app

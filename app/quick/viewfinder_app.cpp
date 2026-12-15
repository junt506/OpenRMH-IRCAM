// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "viewfinder_app.h"

#include <QTimer>

#include <QCoreApplication>

#include <QQuickItem>

#include <QPointer>

#include "hotkey_filter.h"

#include <QFontDatabase>
#include <QQuickWindow>
#include <QSurfaceFormat>

// The fonts are compiled into the static ircam_quick library; its resources register only when referenced.
static void initViewfinderResources() { Q_INIT_RESOURCE(viewfinder); }

namespace ircam::app {

void ViewfinderApp::configureGraphics() {
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QSurfaceFormat f = QSurfaceFormat::defaultFormat();
    f.setVersion(3, 3);
    f.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(f);
}

void ViewfinderApp::loadFonts() {
    static bool loaded = false;
    if (loaded) return;
    loaded = true;
    initViewfinderResources();
    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/BigShouldersDisplay.ttf"));
    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/MartianMono.ttf"));
}

ViewfinderApp::ViewfinderApp(QObject* parent) : QObject(parent) {
    sources_.refresh();
    sources_.setRecordingsStartPaused(true);  // with the playback bar, as the original's Recording Analysis mode
    tools_.setMeasurements(&measurements_);
    tools_.setCaptures(&captures_);
    tools_.setAutomation(&periodic_, &logger_);
    tools_.setStatistics(&statistics_);
    tools_.setCalibration(&calibration_);
    connect(&sources_, &SourceCatalog::connectFailed, &cameraAccess_, &CameraAccess::report);  // a permission problem: a notice
    tools_.setHistogram(&histogram_);
    // RMH_Application_SetSavedSessionConfigToApplication at start; RMH_Application_SaveLastSessionConfigToFile when the
    // program ends (and on every change, in SessionStore).
    lastSession_.load();
    connect(&viewOptions_, &ViewOptions::changed, this, [this] { lastSession_.saveIfChanged(); });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { lastSession_.save(); });
    alarms_.setActionHandler([this](int action) { performAction(action); });
    periodic_.setActionHandler([this](int action) { performAction(action); });
    captures_.setGrabber([this](CaptureController::GrabArea area, bool withColourBar, std::function<void(const QImage&)> done) {
        done(grab(area, withColourBar));
    });
    measurements_.setUndo(&undo_);
    // "Connection To The Thermal Camera Was Lost!" as the legacy status box shows it (an error).
    connect(&session_, &LiveSession::cameraError, this,
            [this](const QString& message) { log_.writeLine(message.toStdString(), StatusType::Error); });
}

ViewfinderApp::~ViewfinderApp() {
    session_.close();
    engine_.reset();  // the window and its items go before the session objects they point at
}

bool ViewfinderApp::load() {
    loadFonts();
    engine_ = std::make_unique<QQmlApplicationEngine>();
    engine_->setInitialProperties({
        {QStringLiteral("session"), QVariant::fromValue(&session_)},
        {QStringLiteral("statusLog"), QVariant::fromValue(&log_)},
        {QStringLiteral("sources"), QVariant::fromValue(&sources_)},
        {QStringLiteral("tools"), QVariant::fromValue(&tools_)},
        {QStringLiteral("trackers"), QVariant::fromValue(&trackers_)},
        {QStringLiteral("measurements"), QVariant::fromValue(&measurements_)},
        {QStringLiteral("tracking"), QVariant::fromValue(&tracking_)},
        {QStringLiteral("captures"), QVariant::fromValue(&captures_)},
        {QStringLiteral("playback"), QVariant::fromValue(&playback_)},
        {QStringLiteral("captureFiles"), QVariant::fromValue(&captureFiles_)},
        {QStringLiteral("alarms"), QVariant::fromValue(&alarms_)},
        {QStringLiteral("periodic"), QVariant::fromValue(&periodic_)},
        {QStringLiteral("logger"), QVariant::fromValue(&logger_)},
        {QStringLiteral("plots"), QVariant::fromValue(&plots_)},
        {QStringLiteral("cameraConfig"), QVariant::fromValue(&cameraConfig_)},
        {QStringLiteral("statistics"), QVariant::fromValue(&statistics_)},
        {QStringLiteral("viewOptions"), QVariant::fromValue(&viewOptions_)},
        {QStringLiteral("histogram"), QVariant::fromValue(&histogram_)},
        {QStringLiteral("surface"), QVariant::fromValue(&surface_)},
        {QStringLiteral("help"), QVariant::fromValue(&help_)},
        {QStringLiteral("calibration"), QVariant::fromValue(&calibration_)},
        {QStringLiteral("cameraAccess"), QVariant::fromValue(&cameraAccess_)},
        {QStringLiteral("showSplash"), showSplash_},
    });
    engine_->loadFromModule("IrcamUi", "Main");
    if (engine_->rootObjects().isEmpty()) return false;
    window_ = qobject_cast<QQuickWindow*>(engine_->rootObjects().front());
    if (!window_) return false;
    if (showSplash_) {  // SplashTimer: 3000 ms from when the window shows (wall clock, not the animation clock)
        connect(window_, &QWindow::visibleChanged, this, [this](bool visible) {
            if (visible && window_->property("showSplash").toBool())
                QTimer::singleShot(3000, Qt::PreciseTimer, window_, [this] { window_->setProperty("showSplash", false); });
        });
    }
    // The hotkeys: in the main window (MainGUI_KeyPress) and in the live view's own window when it is popped out
    // (LiveViewStream_KeyPress; that window's currentScreen is always "live").
    auto install = [this](QQuickWindow* w, bool rail) {
        auto* hotkeys = new HotkeyFilter(w, &tools_, w, rail);
        if (rail)
            connect(hotkeys, &HotkeyFilter::railToggleRequested, window_, [this] {
                if (QObject* r = window_->findChild<QObject*>(QStringLiteral("rail"))) QMetaObject::invokeMethod(r, "toggle");
            });
        connect(hotkeys, &HotkeyFilter::undoRequested, &undo_, &UndoHistory::undo);
        connect(hotkeys, &HotkeyFilter::redoRequested, &undo_, &UndoHistory::redo);
        connect(hotkeys, &HotkeyFilter::compareRequested, &session_, &LiveSession::setCompareOriginal);
        connect(hotkeys, &HotkeyFilter::trackingToggleRequested, &tracking_, [this] { tracking_.setEnabled(!tracking_.enabled()); });
        return hotkeys;
    };
    hotkeys_ = install(window_, true);
    if (auto* live = window_->findChild<QQuickWindow*>(QStringLiteral("liveWindow"))) install(live, false);
    // MainGUI_FormClosing: the session's settings saved (RMH_Application_SaveLastSessionConfigToFile).
    connect(window_, &QQuickWindow::closing, this, [this] { lastSession_.save(); });
    // MainGUI_Shown.
    log_.writeLine("Sellect A Thermal Camera Or Mode, In The Settings Menu, & Press The 'Connect' or 'Open File' Button.",
                   StatusType::Normal);
    return true;
}

// RMH_ThermalViewer_ExecuteTriggerEventIndex / _HandleTempAlarmTriggerActionEvent: start / stop recording set the
// recording flag and run StartStopVideoRecording, so they do nothing when it is already in that state.
void ViewfinderApp::performAction(int action) {
    switch (action) {
        case ActionStartDataLogging: logger_.start(); break;
        case ActionStopDataLogging: logger_.stop(); break;
        case ActionStartVideoRecording:
            if (!captures_.recording()) captures_.toggleRecording();
            break;
        case ActionStopVideoRecording:
            if (captures_.recording()) captures_.toggleRecording();
            break;
        case ActionSaveSnapshot: captures_.snapshot(); break;
        case ActionSaveFullFrameTempData: captures_.saveTemperatures(); break;
        default: break;
    }
}

// The panel (the live view, as the original's panel snapshot) or the whole live screen, as shown. Transient pop-ups (the
// toasts, the rail; for the panel also the status pill and the B badge) and, unless included, the colour bar are made
// transparent for the grab only: grabWindow renders off screen, so nothing flickers. Null when the live screen is not showing.
QImage ViewfinderApp::grab(CaptureController::GrabArea area, bool withColourBar) {
    if (!window_) return {};
    auto* target = window_->findChild<QQuickItem*>(area == CaptureController::Panel ? QStringLiteral("liveArea") : QStringLiteral("liveScreen"));
    // The live view where it is: the main window's live screen, or its own window when popped out.
    QQuickWindow* shown = target ? target->window() : nullptr;
    if (!shown || !shown->isVisible() || shown->property("currentScreen").toString() != QStringLiteral("live")) return {};
    if (!target->isVisible() || target->width() < 2 || target->height() < 2) return {};
    // Transparent, not invisible: hiding an item would take the mouse from it, so a click in progress on the rail (the
    // Recording tool that stops an As seen recording) would be lost. A C++ opacity write neither breaks the QML
    // bindings nor runs the Behaviors, and it is restored before the next frame is drawn on screen.
    QList<QPair<QPointer<QQuickItem>, qreal>> hidden;
    auto hide = [&](const QString& name) {
        auto* item = window_->findChild<QQuickItem*>(name);  // the rail and toasts are the main window's
        if (item && item->isVisible() && item->opacity() > 0.0) {
            hidden << qMakePair(QPointer<QQuickItem>(item), item->opacity());
            item->setOpacity(0.0);
        }
    };
    hide(QStringLiteral("toasts"));
    hide(QStringLiteral("rail"));
    hide(QStringLiteral("playbackBar"));
    if (area == CaptureController::Panel) {
        hide(QStringLiteral("statusPill"));
        hide(QStringLiteral("compareBadge"));
    }
    if (!withColourBar) hide(QStringLiteral("temperatureTape"));
    const QImage full = shown->grabWindow();
    for (const auto& [item, opacity] : hidden)
        if (item) item->setOpacity(opacity);
    if (full.isNull()) return {};
    const qreal dpr = full.devicePixelRatio() > 0 ? full.devicePixelRatio() : shown->effectiveDevicePixelRatio();
    const QRectF r = target->mapRectToScene(QRectF(0, 0, target->width(), target->height()));
    const QRect pixels(qRound(r.x() * dpr), qRound(r.y() * dpr), qRound(r.width() * dpr), qRound(r.height() * dpr));
    QImage out = full.copy(pixels);
    out.setDevicePixelRatio(1.0);
    return out;
}

}  // namespace ircam::app

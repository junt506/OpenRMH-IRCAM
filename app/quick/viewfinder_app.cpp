// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "viewfinder_app.h"

#include <memory>
#include <utility>

#include <QCoreApplication>
#include <QPainter>
#include <QQuickStyle>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QTimer>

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

// One control style on every desktop: KDE's own (Breeze) ignores the colours the pages ask for (Theme.controls). Set once
// the application exists (KDE's platform plugin sets its own as it starts) and before the first page is loaded.
void ViewfinderApp::applyStyle() {
    static bool done = false;
    if (done) return;
    done = true;
    QQuickStyle::setStyle(QStringLiteral("Fusion"));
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
    tapeReturn_.setSingleShot(true);
    tapeReturn_.setInterval(500);
    connect(&tapeReturn_, &QTimer::timeout, this, [this] {
        if (auto* overlay = window_ ? window_->findChild<QQuickItem*>(QStringLiteral("liveOverlay")) : nullptr) overlay->setProperty("holdsTape", false);
    });
    captures_.setGrabber([this](CaptureController::GrabArea area, bool withColourBar, std::function<void(const QImage&)> done) {
        grab(area, withColourBar, std::move(done));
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
    applyStyle();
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
        {QStringLiteral("referenceCheck"), QVariant::fromValue(&referenceCheck_)},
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

// The panel (the live view, as the original's panel snapshot) or the whole live screen, rendered off screen by the scene
// graph (QQuickItem::grabToImage). Nothing on the screen is touched: hiding the rail and the messages for a
// QQuickWindow::grabWindow made the rail flash during As seen recordings, because on Wayland those frames reach the screen.
// The rail, the messages and the playback bar are outside the items grabbed; the colour bar is moved out while not included.
// `done` runs once: with a null image when the live screen is not showing, or does not draw within a second (minimised).
void ViewfinderApp::grab(CaptureController::GrabArea area, bool withColourBar, std::function<void(const QImage&)> done) {
    auto* target = window_ ? window_->findChild<QQuickItem*>(area == CaptureController::Panel ? QStringLiteral("livePicture") : QStringLiteral("liveScreen"))
                           : nullptr;
    // The live view where it is: the main window's live screen, or its own window when popped out.
    QQuickWindow* shown = target ? target->window() : nullptr;
    if (!shown || !shown->isVisible() || shown->property("currentScreen").toString() != QStringLiteral("live") || !target->isVisible() ||
        target->width() < 2 || target->height() < 2) {
        done(QImage());
        return;
    }
    if (auto* overlay = window_->findChild<QQuickItem*>(QStringLiteral("liveOverlay"))) {
        overlay->setProperty("holdsTape", !withColourBar);
        if (!withColourBar) tapeReturn_.start();  // back some time after the last such grab, not after each of a recording
    }
    auto finish = std::make_shared<std::function<void(const QImage&)>>(std::move(done));
    auto once = [finish](const QImage& image) {
        if (!*finish) return;
        const auto f = std::exchange(*finish, nullptr);
        f(image);
    };
    const QSharedPointer<QQuickItemGrabResult> result = target->grabToImage();  // in the screen's own pixels (Qt applies the display scaling)
    if (!result) {
        once(QImage());
        return;
    }
    const QColor background = shown->color();
    connect(result.data(), &QQuickItemGrabResult::ready, this, [once, result = QSharedPointer<QQuickItemGrabResult>(result), background]() mutable {
        const QImage grabbed = std::exchange(result, {})->image();
        if (grabbed.isNull()) {
            once(QImage());
            return;
        }
        QImage out(grabbed.size(), QImage::Format_RGB32);  // over the window's colour, as on the screen
        out.fill(background);
        QPainter painter(&out);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        painter.drawImage(QRect(QPoint(0, 0), out.size()), grabbed);
        painter.end();
        once(out);
    });
    QTimer::singleShot(1000, this, [once] { once(QImage()); });
}

}  // namespace ircam::app

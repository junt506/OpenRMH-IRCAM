// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "viewfinder_app.h"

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
    tools_.setMeasurements(&measurements_);
    measurements_.setUndo(&undo_);
    session_.setClearView(true);  // Clear view is the viewfinder's default (the Widgets viewer keeps the original)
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
    });
    engine_->loadFromModule("IrcamUi", "Main");
    if (engine_->rootObjects().isEmpty()) return false;
    window_ = qobject_cast<QQuickWindow*>(engine_->rootObjects().front());
    if (!window_) return false;
    auto* hotkeys = new HotkeyFilter(window_, &tools_, window_);
    connect(hotkeys, &HotkeyFilter::railToggleRequested, window_, [this] {
        if (QObject* rail = window_->findChild<QObject*>(QStringLiteral("rail"))) QMetaObject::invokeMethod(rail, "toggle");
    });
    connect(hotkeys, &HotkeyFilter::undoRequested, &undo_, &UndoHistory::undo);
    connect(hotkeys, &HotkeyFilter::redoRequested, &undo_, &UndoHistory::redo);
    connect(hotkeys, &HotkeyFilter::compareRequested, &session_, &LiveSession::setCompareOriginal);
    connect(hotkeys, &HotkeyFilter::trackingToggleRequested, &tracking_, [this] { tracking_.setEnabled(!tracking_.enabled()); });
    hotkeys_ = hotkeys;
    return true;
}

}  // namespace ircam::app

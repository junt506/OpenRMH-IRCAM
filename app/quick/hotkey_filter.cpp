// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "hotkey_filter.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QQuickItem>
#include <QQuickWindow>

#include "tool_controller.h"

namespace ircam::app {

HotkeyFilter::HotkeyFilter(QQuickWindow* window, ToolController* tools, QObject* parent, bool railTab)
    : QObject(parent), window_(window), railTab_(railTab), tools_(tools) {
    window_->installEventFilter(this);
}

bool HotkeyFilter::eventFilter(QObject* watched, QEvent* event) {
    if (watched != window_) return QObject::eventFilter(watched, event);
    // Losing the window while B is held would lose its release: end the comparison.
    if (event->type() == QEvent::WindowDeactivate || event->type() == QEvent::FocusOut) {
        emit compareRequested(false);
        return false;
    }
    if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease) return false;
    // A B release always ends the comparison, wherever focus or the screen now is.
    if (event->type() == QEvent::KeyRelease) {
        auto* released = static_cast<QKeyEvent*>(event);
        if (released->key() == Qt::Key_B && !released->isAutoRepeat()) emit compareRequested(false);
    }
    const QQuickItem* focus = window_->activeFocusItem();
    if (focus && (focus->inherits("QQuickTextInput") || focus->inherits("QQuickTextEdit"))) return false;
    auto* key = static_cast<QKeyEvent*>(event);
    if (railTab_ && key->key() == Qt::Key_Tab && key->modifiers() == Qt::NoModifier && event->type() == QEvent::KeyPress) {
        emit railToggleRequested();
        return true;
    }
    // isLiveViewStreamFormOpen || isTempMeasurementsFormOpen || isSurfacePlotFormOpen. A window may say which screen
    // its keys are for (hotkeyScreen: the main window while the live view is popped out, as MainGUI_KeyPress).
    const QVariant forScreen = window_->property("hotkeyScreen");
    const QString screen = forScreen.isValid() ? forScreen.toString() : window_->property("currentScreen").toString();
    if (screen != QStringLiteral("live") && screen != QStringLiteral("3d") && screen != QStringLiteral("plots")) return false;
    // Hold B to compare with the original processing (design 2026-12-12 Part C).
    if (key->key() == Qt::Key_B && (event->type() == QEvent::KeyRelease || key->modifiers() == Qt::NoModifier)) {
        if (!key->isAutoRepeat() && event->type() == QEvent::KeyPress && screen == QStringLiteral("live")) emit compareRequested(true);
        return true;
    }
    if (event->type() != QEvent::KeyPress) return false;
    // Undo / redo of what is on the live view (design 2026-12-12 Part A).
    const Qt::KeyboardModifiers mods = key->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier);
    // Not while a mouse button is held: a drag in progress keeps its start and is one step once released.
    const bool dragging = QGuiApplication::mouseButtons() != Qt::NoButton;
    if (screen == QStringLiteral("live") && key->key() == Qt::Key_Z && mods == Qt::ControlModifier) {
        if (!dragging) emit undoRequested();
        return true;
    }
    if (screen == QStringLiteral("live") && ((key->key() == Qt::Key_Z && mods == (Qt::ControlModifier | Qt::ShiftModifier)) ||
                                             (key->key() == Qt::Key_Y && mods == Qt::ControlModifier))) {
        if (!dragging) emit redoRequested();
        return true;
    }
    if (mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;  // shortcuts are not hotkeys
    const QString text = key->text();
    if (text.size() != 1) return false;
    if (text.front().toUpper() == QLatin1Char('G') && screen == QStringLiteral("live")) {  // smart tracking (2026-12-12)
        if (!key->isAutoRepeat()) emit trackingToggleRequested();
        return true;
    }
    return tools_->hotKey(text);
}

}  // namespace ircam::app

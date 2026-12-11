// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "hotkey_filter.h"

#include <QKeyEvent>
#include <QQuickItem>
#include <QQuickWindow>

#include "tool_controller.h"

namespace ircam::app {

HotkeyFilter::HotkeyFilter(QQuickWindow* window, ToolController* tools, QObject* parent)
    : QObject(parent), window_(window), tools_(tools) {
    window_->installEventFilter(this);
}

bool HotkeyFilter::eventFilter(QObject* watched, QEvent* event) {
    if (watched != window_ || event->type() != QEvent::KeyPress) return QObject::eventFilter(watched, event);
    const QQuickItem* focus = window_->activeFocusItem();
    if (focus && (focus->inherits("QQuickTextInput") || focus->inherits("QQuickTextEdit"))) return false;
    auto* key = static_cast<QKeyEvent*>(event);
    if (key->key() == Qt::Key_Tab && key->modifiers() == Qt::NoModifier) {
        emit railToggleRequested();
        return true;
    }
    // isLiveViewStreamFormOpen || isTempMeasurementsFormOpen || isSurfacePlotFormOpen.
    const QString screen = window_->property("currentScreen").toString();
    if (screen != QStringLiteral("live") && screen != QStringLiteral("3d") && screen != QStringLiteral("plots")) return false;
    const QString text = key->text();
    if (text.size() != 1) return false;
    return tools_->hotKey(text);
}

}  // namespace ircam::app

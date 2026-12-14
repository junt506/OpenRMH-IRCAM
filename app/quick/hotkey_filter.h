// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// MainGUI_KeyPress for the viewfinder (KeyPreview): live-view hotkeys go to ToolController while the live, 3D or plots
// screen is shown; Tab toggles the rail. Keys typed into a text field stay there (ADR-015).
#pragma once

#include <QObject>

class QQuickWindow;

namespace ircam::app {

class ToolController;

class HotkeyFilter : public QObject {
    Q_OBJECT
public:
    // railTab: Tab toggles the rail (the main window); elsewhere Tab moves the focus as usual.
    HotkeyFilter(QQuickWindow* window, ToolController* tools, QObject* parent = nullptr, bool railTab = true);

signals:
    void railToggleRequested();
    void undoRequested();  // Ctrl+Z on the live screen
    void redoRequested();  // Ctrl+Shift+Z or Ctrl+Y
    void compareRequested(bool on);  // B held / released
    void trackingToggleRequested();  // G: smart tracking on / off

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QQuickWindow* window_;
    bool railTab_ = true;
    ToolController* tools_;
};

}  // namespace ircam::app

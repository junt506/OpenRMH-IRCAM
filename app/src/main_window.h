// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// MainGUI: the left menu (logo; Settings, Stream, 3D Surface, Plots, Emissivity, each with an undock button; User Guide
// and About? at the bottom), the page area and the status message box under it, with the author's icons and the
// legacy captions, colours and sizes (src/MainGUI.h / MainGUI.resx). Pages not ported yet say so.
#pragma once

#include <QMainWindow>
#include <QString>

class QComboBox;
class QAction;
class QStackedWidget;
class QToolButton;

namespace ircam::app {

class ColorBarWidget;
class LiveView;
class SourceCatalog;
class LiveViewTools;
class StatusPanel;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    enum Page { SettingsPage, StreamPage, SurfacePage, PlotsPage, EmissivityPage, PageCount };

    explicit MainWindow(QWidget* parent = nullptr);
    LiveView* liveView() const { return view_; }
    StatusPanel* statusPanel() const { return status_; }
    ColorBarWidget* colorBar() const { return colorBar_; }
    LiveViewTools* liveViewTools() const { return tools_; }

    void refreshSources();
    bool connectSource(int comboIndex, QString* error = nullptr);  // as choosing an entry and pressing Connect
    void showPage(Page page);                                      // a menu button
    void undockPage(Page page);                                    // its undock button; closing the window docks it
    bool isUndocked(Page page) const;
    Page currentPage() const;

protected:
    // MainGUI_KeyPress (KeyPreview): the live-view hotkeys, while the stream, 3D surface or plots page is open.
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QWidget* makeLeftPanel();
    QWidget* makeSettingsPage();
    QWidget* makeStreamPage();
    QWidget* makePlaceholderPage(const QString& what);
    void openFile();

    LiveView* view_ = nullptr;
    ColorBarWidget* colorBar_ = nullptr;
    StatusPanel* status_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    QWidget* pageWidgets_[PageCount] = {};
    QWidget* undocked_[PageCount] = {};  // the window a page lives in while undocked
    QComboBox* sources_ = nullptr;
    SourceCatalog* catalog_ = nullptr;
    LiveViewTools* tools_ = nullptr;
};

}  // namespace ircam::app

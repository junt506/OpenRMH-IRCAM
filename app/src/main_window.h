// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The first window of the Qt app (Phase 4.3): a source picker (synthetic P2, V4L2 cameras, RAW snapshot/recording
// files), Run/Stop, palette and inversion, the live view and a status bar. The full MainGUI layout follows in Phase 4.
#pragma once

#include <QMainWindow>

class QComboBox;
class QAction;
class QLabel;

namespace ircam::app {

class LiveView;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    LiveView* liveView() const { return view_; }

    void refreshSources();
    bool connectSource(int comboIndex, QString* error = nullptr);  // as choosing an entry in the source box

private:
    void openFile();
    LiveView* view_ = nullptr;
    QComboBox* sources_ = nullptr;
    QComboBox* palettes_ = nullptr;
    QAction* run_ = nullptr;
    QAction* invert_ = nullptr;
    QLabel* status_ = nullptr;
    QString openedFile_;
};

}  // namespace ircam::app

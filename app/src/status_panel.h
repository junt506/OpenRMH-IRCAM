// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The status/info message area under the main view (MainGUI's GUIInfoTextArea), written as
// RMH_Winforms_RichTextBox_WriteLine does: white / lime / yellow / red per message type, and the box is cleared when
// its line counter reaches 35. Also the ILogSink the core's status messages go to.
#pragma once

#include <QTextEdit>

#include "ircam/status.h"
#include "status_log.h"

namespace ircam::app {

class StatusPanel : public QTextEdit, public ILogSink {
    Q_OBJECT
public:
    explicit StatusPanel(QWidget* parent = nullptr);
    void writeLine(std::string_view text, StatusType type) override { log_.writeLine(text, type); }
    int lineCount() const { return log_.lineCount(); }  // RichTextBoxNumberOfLines
    StatusLog* log() { return &log_; }                  // the content this box shows

private:
    StatusLog log_;
};

}  // namespace ircam::app

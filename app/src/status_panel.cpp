// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "status_panel.h"

#include <QScrollBar>

namespace ircam::app {

StatusPanel::StatusPanel(QWidget* parent) : QTextEdit(parent) {
    setReadOnly(true);
    setObjectName(QStringLiteral("GUIInfoTextArea"));
    QFont f(QStringLiteral("Arial"));
    f.setPointSizeF(9.5);
    f.setBold(true);
    setFont(f);
    setStyleSheet(QStringLiteral("QTextEdit { background-color: rgb(35, 35, 35); color: white; border: none; }"));
    connect(&log_, &StatusLog::cleared, this, &QTextEdit::clear);
    connect(&log_, &StatusLog::lineWritten, this, [this](const QString& text, int type) {
        moveCursor(QTextCursor::End);
        setTextColor(StatusLog::colour(static_cast<StatusType>(type)));
        insertPlainText(text + QStringLiteral("\n"));
        verticalScrollBar()->setValue(verticalScrollBar()->maximum());
    });
}



}  // namespace ircam::app

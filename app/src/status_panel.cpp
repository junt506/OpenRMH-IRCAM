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
}

void StatusPanel::writeLine(std::string_view text, StatusType type) {
    QColor colour = Qt::white;
    switch (type) {
        case StatusType::Normal: colour = Qt::white; break;
        case StatusType::Success: colour = QColor(0, 255, 0); break;  // Color::Lime
        case StatusType::Warning: colour = Qt::yellow; break;
        case StatusType::Error: colour = Qt::red; break;
    }
    if (toPlainText().isEmpty()) lines_ = 0;
    lines_ = lines_ + 1;
    if (lines_ >= 35) {
        lines_ = 0;
        clear();
    }
    moveCursor(QTextCursor::End);
    setTextColor(colour);
    insertPlainText(QString::fromUtf8(text.data(), int(text.size())) + QStringLiteral("\n"));
    verticalScrollBar()->setValue(verticalScrollBar()->maximum());
}

}  // namespace ircam::app

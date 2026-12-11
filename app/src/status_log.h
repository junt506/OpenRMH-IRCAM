// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The status message box's content without its widget (MainGUI's GUIInfoTextArea, RMH_Winforms_RichTextBox_WriteLine):
// the core's ILogSink, the legacy colours (white, lime, yellow, red) and the legacy rule that clears the box when its
// line counter reaches 35. The Widgets StatusPanel and the Quick toasts/history are views of it.
#pragma once

#include <QColor>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>

#include "ircam/status.h"

namespace ircam::app {

class StatusLog : public QObject, public ILogSink {
    Q_OBJECT
public:
    struct Line {
        QString text;
        StatusType type = StatusType::Normal;
    };

    explicit StatusLog(QObject* parent = nullptr) : QObject(parent) {}
    void writeLine(std::string_view text, StatusType type) override;
    int lineCount() const { return lines_; }  // RichTextBoxNumberOfLines
    const QList<Line>& lines() const { return content_; }
    static QColor colour(StatusType type);
    Q_INVOKABLE QColor colourOf(int type) const { return colour(static_cast<StatusType>(type)); }
    // For QML: the current lines as [{text, colour}].
    Q_INVOKABLE QVariantList snapshot() const;

signals:
    void lineWritten(const QString& text, int type);
    void cleared();

private:
    int lines_ = 0;
    QList<Line> content_;
};

}  // namespace ircam::app

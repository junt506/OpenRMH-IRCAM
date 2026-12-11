// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "status_log.h"

#include <QVariantMap>

namespace ircam::app {

QColor StatusLog::colour(StatusType type) {
    switch (type) {
        case StatusType::Success: return QColor(0, 255, 0);  // Color::Lime
        case StatusType::Warning: return QColor(Qt::yellow);
        case StatusType::Error: return QColor(Qt::red);
        case StatusType::Normal: break;
    }
    return QColor(Qt::white);
}

QVariantList StatusLog::snapshot() const {
    QVariantList out;
    for (const Line& l : content_) out << QVariantMap{{QStringLiteral("text"), l.text}, {QStringLiteral("colour"), colour(l.type).name()}};
    return out;
}

void StatusLog::writeLine(std::string_view text, StatusType type) {
    if (content_.isEmpty()) lines_ = 0;
    lines_ = lines_ + 1;
    if (lines_ >= 35) {
        lines_ = 0;
        content_.clear();
        emit cleared();
    }
    const QString line = QString::fromUtf8(text.data(), int(text.size()));
    content_.append({line, type});
    emit lineWritten(line, static_cast<int>(type));
}

}  // namespace ircam::app

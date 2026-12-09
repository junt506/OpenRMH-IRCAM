// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Status messages (handover §13 Phase 1.3: "a small ILogSink / IStatus interface"). The legacy app writes them to
// its info text area with RMH_Winforms_RichTextBox_WriteLine(GlobalGUIInfoTextArea, text, _StatusMessageType_*);
// the core writes the same text to an ILogSink and the app decides how to show it.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace ircam {

// _StatusMessageType_* (RMH_Winforms_Library.h); the values are the legacy macro values.
enum class StatusType { Normal = 1, Success = 2, Warning = 3, Error = 4 };

class ILogSink {
public:
    virtual ~ILogSink() = default;
    virtual void writeLine(std::string_view text, StatusType type) = 0;
};

// Keeps every line; for tests, and for an app that shows them later.
class StatusLog final : public ILogSink {
public:
    struct Line {
        std::string text;
        StatusType type;
        friend bool operator==(const Line&, const Line&) = default;
    };
    void writeLine(std::string_view text, StatusType type) override { lines.push_back({std::string(text), type}); }
    std::vector<Line> lines;
};

}  // namespace ircam

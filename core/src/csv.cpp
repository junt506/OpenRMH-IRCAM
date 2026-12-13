// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/csv.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>

namespace ircam {

std::optional<std::string_view> csvDelimiter(int index) noexcept {
    switch (index) {
        case 0: return std::string_view(",");   // _DataLoggingDelimiterIndex_Comma
        case 1: return std::string_view(";");   // _Semicolon
        case 2: return std::string_view(":");   // _Colon
        case 3: return std::string_view(" ");   // _Space
        case 4: return std::string_view("\t");  // _Tab
        default: return std::nullopt;
    }
}

std::vector<std::string_view> csvDelimiterNames() { return {"Comma", "Semicolon", "Colon", "Space", "Tab"}; }

std::string csvHeaderLine(std::span<const std::string> headers, std::size_t count, std::string_view delimiter) {
    std::string line;
    for (std::size_t i = 0; i < count && i < headers.size(); ++i) {
        if (i > 0) line.append(delimiter);
        line.append(headers[i]);
    }
    line.push_back('\n');
    return line;
}

std::string csvDataRow(std::string_view rowId, std::string_view rowHeader, std::span<const double> values,
                       std::string_view delimiter) {
    std::string line(rowId);
    line.append(delimiter);
    line.append(rowHeader);
    line.append(delimiter);
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i > 0) line.append(delimiter);
        line.append(formatDotNetFixed(values[i], 5));
    }
    line.push_back('\n');
    return line;
}

std::string csvMatrix(const double* values, unsigned width, unsigned height, std::string_view delimiter,
                      const LocalTime& capturedAt) {
    std::string out = "Time And Data For Captured Data: " + formatHeaderTimestamp(capturedAt) + "\n\n";
    for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < width; ++x) {
            if (x > 0) out.append(delimiter);
            out.append(formatDotNetFixed(values[static_cast<std::size_t>(y) * width + x], 5));
        }
        out.push_back('\n');
    }
    return out;
}

std::string joinLines(std::span<const std::string> lines) {
    std::string out;
    for (const std::string& l : lines) {
        out.append(l);
        out.push_back('\n');
    }
    return out;
}

std::string dataLogFileName(const LocalTime& t) { return "DataLogSession_" + formatFileTimestamp(t) + ".txt"; }
std::string frameTempDataFileName(const LocalTime& t) { return "FrameTempData_" + formatFileTimestamp(t) + ".txt"; }

std::vector<std::string> readLegacyLines(std::string_view text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (true) {
        const std::size_t nl = text.find('\n', start);
        if (nl == std::string_view::npos) break;  // unterminated last line: dropped, as by the legacy reader
        std::string_view line = text.substr(start, nl - start);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        lines.emplace_back(line);
        start = nl + 1;
    }
    return lines;
}

bool appendTextFile(const std::string& path, std::string_view text) {
    std::ofstream f(path, std::ios_base::app);
    if (!f) return false;
    f << text;
    return static_cast<bool>(f);
}

bool appendTextFile(const std::filesystem::path& path, std::string_view text) {
    std::ofstream f(path, std::ios_base::app);
    if (!f) return false;
    f << text;
    return static_cast<bool>(f);
}

bool replaceTextFile(const std::string& path, std::string_view text) {
    std::remove(path.c_str());
    return appendTextFile(path, text);
}

std::optional<std::string> readTextFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

}  // namespace ircam

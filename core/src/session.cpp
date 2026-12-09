// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/session.h"

#include <optional>
#include <stdexcept>

#include "ircam/csv.h"
#include "ircam/text_format.h"

namespace ircam {

namespace {

constexpr std::string_view kHeader = "- IRCAM Thermal Viewer: Application Configuration Data -";
constexpr std::string_view kFooter = "- End Of Session Configuration - ";

std::string num(unsigned int v) { return std::to_string(v); }  // RMH_Conversion_IntToStdString / Int.ToString()

void pushRgb(std::vector<std::string>& out, const Rgb8& c) {
    out.push_back(num(c.r));
    out.push_back(num(c.g));
    out.push_back(num(c.b));
}

struct BadLine {
    std::size_t index;
};

// Readers in the legacy order. Each throws BadLine where std::stoi / std::stof would have thrown.
class Reader {
public:
    explicit Reader(const std::vector<std::string>& lines) : lines_(lines) {}
    unsigned int u(std::size_t i) const {
        const auto v = parseLegacyInt(lines_[i]);
        if (!v) throw BadLine{i};
        return *v;
    }
    std::uint8_t u8(std::size_t i) const { return static_cast<std::uint8_t>(u(i)); }  // unsigned char globals
    float f(std::size_t i) const {
        const auto v = parseLegacyFloat(lines_[i]);
        if (!v) throw BadLine{i};
        return *v;
    }
    bool b(std::size_t i) const { return parseLegacyBool(lines_[i]); }
    const std::string& s(std::size_t i) const { return lines_[i]; }
    void rgb(std::size_t i, Rgb8& c) const {
        c.r = u8(i);
        c.g = u8(i + 1);
        c.b = u8(i + 2);
    }

private:
    const std::vector<std::string>& lines_;
};

}  // namespace

std::vector<std::string> sessionLines(const Session& s) {
    std::vector<std::string> out;
    out.reserve(kSessionLineCount);
    out.emplace_back(kHeader);
    out.push_back(num(s.cameraIndex));
    out.push_back(num(s.paletteIndex));
    out.push_back(formatCppFixed(s.tempCorrection, 5));
    out.emplace_back(formatDotNetBool(s.fixedAspectRatio));
    out.push_back(num(s.dualPaletteIndex));
    out.emplace_back(formatDotNetBool(s.enhancedResolution));
    out.push_back(s.snapshotPath);
    out.push_back(s.loggingPath);
    for (const Rgb8& c : s.plotLineColors) pushRgb(out, c);
    out.emplace_back(formatDotNetBool(s.labelBackground));
    for (const Rgb8* c : {&s.labelColor, &s.labelBackgroundColor, &s.maxCrosshairColor, &s.minCrosshairColor,
                          &s.centerCrosshairColor, &s.roiSelectedColor, &s.roiPassiveColor, &s.spotSelectedColor,
                          &s.spotPassiveColor, &s.lineSelectedColor, &s.linePassiveColor})
        pushRgb(out, *c);
    out.emplace_back(formatDotNetBool(s.adaptFullColorBarPaletteRange));
    out.push_back(s.recordingPath);
    out.push_back(num(s.fullFrameCsvDelimiter));
    out.emplace_back(formatDotNetBool(s.popUpDontShow));
    out.push_back(num(s.dataLoggingCsvDelimiter));
    out.emplace_back(formatDotNetBool(s.ultraResolution));
    out.push_back(num(s.recordingFrameRate));
    out.emplace_back(kFooter);
    return out;
}

std::string serializeSession(const Session& s) { return joinLines(sessionLines(s)); }

SessionLoadResult loadSession(std::string_view fileText, const Session& base) {
    SessionLoadResult result;
    result.session = base;
    const std::vector<std::string> lines = readLegacyLines(fileText);
    if (lines.size() != kSessionLineCount) {
        result.status = SessionLoadStatus::LengthError;
        return result;
    }
    // The header and footer are not checked, as in the legacy app.
    Session& s = result.session;
    const Reader r(lines);
    try {
        s.cameraIndex = r.u8(1);
        s.paletteIndex = r.u(2);
        s.tempCorrection = r.f(3);
        s.fixedAspectRatio = r.b(4);
        s.dualPaletteIndex = r.u(5);
        s.enhancedResolution = r.b(6);
        s.snapshotPath = r.s(7);
        s.loggingPath = r.s(8);
        for (std::size_t i = 0; i < kPlotDataSets; ++i) r.rgb(9 + 3 * i, s.plotLineColors[i]);
        s.labelBackground = r.b(39);
        std::size_t line = 40;
        for (Rgb8* c : {&s.labelColor, &s.labelBackgroundColor, &s.maxCrosshairColor, &s.minCrosshairColor,
                        &s.centerCrosshairColor, &s.roiSelectedColor, &s.roiPassiveColor, &s.spotSelectedColor,
                        &s.spotPassiveColor, &s.lineSelectedColor, &s.linePassiveColor}) {
            r.rgb(line, *c);
            line += 3;
        }
        s.adaptFullColorBarPaletteRange = r.b(73);
        s.recordingPath = r.s(74);
        s.fullFrameCsvDelimiter = r.u8(75);
        s.popUpDontShow = r.b(76);
        s.dataLoggingCsvDelimiter = r.u8(77);
        s.ultraResolution = r.b(78);
        s.recordingFrameRate = r.u(79);
    } catch (const BadLine& bad) {
        result.status = SessionLoadStatus::FormatError;
        result.badLine = bad.index;
        return result;
    }
    result.status = SessionLoadStatus::Ok;
    return result;
}

}  // namespace ircam

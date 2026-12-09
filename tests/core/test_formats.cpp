// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Text formats the legacy app reads and writes: .NET "F5" numbers, CSV logs, the session file, the emissivity table.
// Expected strings are written out by hand from the legacy source (src/RMH_Winforms_Library.cpp,
// src/RMH_Application_SaveSession.cpp, src/RMH_Application_ThermalViewer.cpp), not produced by the code under test.

#include <clocale>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <set>
#include <string>
#include <vector>

#include "doctest.h"
#include <ircam/csv.h>
#include <ircam/emissivity.h>
#include <ircam/session.h>
#include <ircam/text_format.h>

using namespace ircam;

TEST_CASE(".NET Framework F-format: 15 significant digits, then half away from zero") {
    CHECK(formatDotNetFixed(23.456789, 5) == "23.45679");
    CHECK(formatDotNetFixed(123.456, 5) == "123.45600");
    CHECK(formatDotNetFixed(0.0, 5) == "0.00000");
    CHECK(formatDotNetFixed(-0.0, 5) == "0.00000");
    CHECK(formatDotNetFixed(-0.000001, 5) == "0.00000");  // no "-0.00000" in .NET Framework
    CHECK(formatDotNetFixed(0.000005, 5) == "0.00001");
    CHECK(formatDotNetFixed(0.0000049, 5) == "0.00000");
    CHECK(formatDotNetFixed(9.999995, 5) == "10.00000");
    CHECK(formatDotNetFixed(-1.5, 0) == "-2");
    CHECK(formatDotNetFixed(-273.15, 5) == "-273.15000");
    CHECK(formatDotNetFixed(1e20, 5) == "100000000000000000000.00000");
    CHECK(formatDotNetFixed(123456789012345678.0, 2) == "123456789012346000.00");  // digits past the 15th are zeros
    // Where .NET Framework and printf disagree: the binary value is just below the half, the 15-digit string is not.
    CHECK(formatDotNetFixed(2.675, 2) == "2.68");
    CHECK(formatDotNetFixed(1.005, 2) == "1.01");
    char printfStyle[32];
    std::snprintf(printfStyle, sizeof printfStyle, "%.2f", 2.675);
    CHECK(std::string(printfStyle) == "2.67");
    CHECK(formatDotNetFixed(std::nan(""), 5) == "NaN");
    CHECK(formatDotNetFixed(std::numeric_limits<double>::infinity(), 5) == "Infinity");
    CHECK(formatDotNetFixed(-std::numeric_limits<double>::infinity(), 5) == "-Infinity");
}

TEST_CASE("C++ fixed format and the legacy string parsers") {
    CHECK(formatCppFixed(0.98f, 5) == "0.98000");
    CHECK(formatCppFixed(-1.25f, 5) == "-1.25000");
    CHECK(formatCppFixed(0.1f, 5) == "0.10000");
    CHECK(formatCppFixed(0.1f, 9) == "0.100000001");  // the float's own value, not 0.1

    CHECK(parseLegacyInt("42") == 42u);
    CHECK(parseLegacyInt("  42") == 42u);
    CHECK(parseLegacyInt("42abc") == 42u);
    CHECK(parseLegacyInt("+7") == 7u);
    CHECK(parseLegacyInt("-1") == 4294967295u);  // std::stoi then unsigned int
    CHECK_FALSE(parseLegacyInt("abc").has_value());
    CHECK_FALSE(parseLegacyInt("").has_value());
    CHECK_FALSE(parseLegacyInt("99999999999").has_value());  // std::stoi: out_of_range

    CHECK(parseLegacyFloat("1.50000") == 1.5f);
    CHECK(parseLegacyFloat(" -0.25x") == -0.25f);
    CHECK(parseLegacyFloat("3") == 3.0f);
    CHECK_FALSE(parseLegacyFloat("x").has_value());
    CHECK_FALSE(parseLegacyFloat("1e50").has_value());

    CHECK(parseLegacyBool("True"));
    CHECK_FALSE(parseLegacyBool("true"));
    CHECK_FALSE(parseLegacyBool("True\r"));
    CHECK(formatDotNetBool(true) == "True");
}

TEST_CASE("formats do not depend on the process locale") {
    // Qt applications call setlocale(LC_ALL, ""); with a comma-decimal locale printf/strtod would change.
    const char* tried[] = {"de_DE.UTF-8", "de_DE.utf8", "da_DK.UTF-8", "da_DK", "German_Germany.1252", "deu"};
    const char* active = nullptr;
    for (const char* l : tried)
        if (std::setlocale(LC_ALL, l)) {
            active = l;
            break;
        }
    if (active != nullptr) {
        char probe[16];
        std::snprintf(probe, sizeof probe, "%.1f", 1.5);
        CHECK(std::string(probe) == "1,5");  // the locale really is in effect for printf
    }
    CHECK(formatDotNetFixed(23.5, 5) == "23.50000");
    CHECK(formatCppFixed(-1.25f, 5) == "-1.25000");
    CHECK(parseLegacyFloat("1.50000") == 1.5f);
    if (active == nullptr) MESSAGE("no comma-decimal locale installed; checked under the C locale only");
    std::setlocale(LC_ALL, "C");
}

TEST_CASE("timestamps used in file names and headers") {
    const LocalTime t{2026, 3, 7, 9, 5, 4, 32};
    CHECK(formatFileTimestamp(t) == "090504032" "07032026");
    CHECK(formatHeaderTimestamp(t) == "09:05:04.032 07-03-2026");
    CHECK(dataLogFileName(t) == "DataLogSession_09050403207032026.txt");
    CHECK(frameTempDataFileName(t) == "FrameTempData_09050403207032026.txt");
}

TEST_CASE("CSV writers reproduce the legacy text") {
    CHECK(csvDelimiter(0) == ",");
    CHECK(csvDelimiter(1) == ";");
    CHECK(csvDelimiter(2) == ":");
    CHECK(csvDelimiter(3) == " ");
    CHECK(csvDelimiter(4) == "\t");
    CHECK_FALSE(csvDelimiter(5).has_value());
    CHECK(csvDelimiterNames().size() == 5);

    // Data-logging header: "Sample", "Time(ms)", then one name per active data set (RMH_ThermalViewer_StartDataLogging).
    const std::vector<std::string> headers = {"Sample", "Time(ms)", "Max Temp", "Spot 1", "N/A", "N/A"};
    CHECK(csvHeaderLine(headers, 4, ",") == "Sample,Time(ms),Max Temp,Spot 1\n");
    CHECK(csvHeaderLine(headers, 2, "\t") == "Sample\tTime(ms)\n");
    CHECK(csvHeaderLine(headers, 0, ",") == "\n");

    const double v[] = {23.4, -1.0, 36.6000049};
    CHECK(csvDataRow("3", "3000", v, ";") == "3;3000;23.40000;-1.00000;36.60000\n");
    CHECK(csvDataRow("1", "1000", {}, ",") == "1,1000,\n");  // no data sets: trailing delimiter, as written

    const double m[] = {1.0, 2.5, -3.25, 4.125};
    CHECK(csvMatrix(m, 2, 2, ",", LocalTime{2026, 12, 8, 14, 3, 9, 7}) ==
          "Time And Data For Captured Data: 14:03:09.007 08-12-2026\n\n1.00000,2.50000\n-3.25000,4.12500\n");

    const std::vector<std::string> lines = {"a", "", "c"};
    CHECK(joinLines(lines) == "a\n\nc\n");
}

TEST_CASE("legacy line reader: unterminated last line dropped, CR removed") {
    CHECK(readLegacyLines("a\nb\n") == std::vector<std::string>{"a", "b"});
    CHECK(readLegacyLines("a\nb") == std::vector<std::string>{"a"});
    CHECK(readLegacyLines("a\r\nb\r\n") == std::vector<std::string>{"a", "b"});
    CHECK(readLegacyLines("a\n\n") == std::vector<std::string>{"a", ""});
    CHECK(readLegacyLines("").empty());
}

TEST_CASE("session: defaults serialise to the legacy 81 lines") {
    std::vector<std::string> expect = {"- IRCAM Thermal Viewer: Application Configuration Data -",
                                       "5", "44", "0.00000", "True", "10", "True", "", ""};
    for (const char* c : {"255", "0", "0", "0", "0", "255", "50", "205", "50", "255", "255", "0", "255", "128", "0",
                          "255", "0", "255", "0", "255", "255", "255", "255", "255", "128", "128", "128", "128", "255", "128"})
        expect.emplace_back(c);
    expect.emplace_back("True");
    for (const char* c : {"255", "255", "255", "35", "35", "35", "255", "0", "0", "0", "127", "255", "255", "255", "255",
                          "0", "255", "0", "255", "255", "255", "0", "255", "0", "255", "255", "255", "0", "255", "0",
                          "255", "255", "255"})
        expect.emplace_back(c);
    for (const char* c : {"True", "", "0", "False", "0", "True", "25", "- End Of Session Configuration - "}) expect.emplace_back(c);
    REQUIRE(expect.size() == kSessionLineCount);
    CHECK(sessionLines(Session{}) == expect);
    CHECK(serializeSession(Session{}).size() == [&] {
        std::size_t n = 0;
        for (const auto& l : expect) n += l.size() + 1;
        return n;
    }());
}

TEST_CASE("session: a file written by the Windows app (CRLF, Windows paths) loads field by field") {
    std::ifstream in(IRCAM_TEST_DATA_DIR "/session_windows_crlf.txt", std::ios::binary);
    REQUIRE(in.good());
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE(text.find("\r\n") != std::string::npos);
    const SessionLoadResult r = loadSession(text);
    REQUIRE(r.status == SessionLoadStatus::Ok);
    const Session& s = r.session;
    CHECK(s.cameraIndex == 18);
    CHECK(s.paletteIndex == 3);
    CHECK(s.tempCorrection == -1.25f);
    CHECK_FALSE(s.fixedAspectRatio);
    CHECK(s.dualPaletteIndex == 7);
    CHECK_FALSE(s.enhancedResolution);
    CHECK(s.snapshotPath == "C:\\Users\\Rune\\Desktop\\Snapshots");
    CHECK(s.loggingPath == "C:\\Users\\Rune\\Documents\\Logs");
    for (std::size_t i = 0; i < kPlotDataSets; ++i) {
        CAPTURE(i);
        CHECK(s.plotLineColors[i] == Rgb8{std::uint8_t(1 + 3 * i), std::uint8_t(2 + 3 * i), std::uint8_t(3 + 3 * i)});
    }
    CHECK_FALSE(s.labelBackground);
    CHECK(s.labelColor == Rgb8{100, 101, 102});
    CHECK(s.labelBackgroundColor == Rgb8{103, 104, 105});
    CHECK(s.maxCrosshairColor == Rgb8{106, 107, 108});
    CHECK(s.minCrosshairColor == Rgb8{109, 110, 111});
    CHECK(s.centerCrosshairColor == Rgb8{112, 113, 114});
    CHECK(s.roiSelectedColor == Rgb8{115, 116, 117});
    CHECK(s.roiPassiveColor == Rgb8{118, 119, 120});
    CHECK(s.spotSelectedColor == Rgb8{121, 122, 123});
    CHECK(s.spotPassiveColor == Rgb8{124, 125, 126});
    CHECK(s.lineSelectedColor == Rgb8{127, 128, 129});
    CHECK(s.linePassiveColor == Rgb8{130, 131, 132});
    CHECK_FALSE(s.adaptFullColorBarPaletteRange);
    CHECK(s.recordingPath == "D:\\Recordings");
    CHECK(s.fullFrameCsvDelimiter == 4);
    CHECK(s.popUpDontShow);
    CHECK(s.dataLoggingCsvDelimiter == 1);
    CHECK_FALSE(s.ultraResolution);
    CHECK(s.recordingFrameRate == 30);

    // Saving it again gives the same lines (with '\n'; a text-mode stream on Windows restores "\r\n").
    std::string crlf;
    for (const std::string& l : sessionLines(s)) crlf += l + "\r\n";
    CHECK(crlf == text);
}

TEST_CASE("session: round trip and the legacy error paths") {
    Session s;
    s.cameraIndex = 18;
    s.tempCorrection = 0.5f;
    s.snapshotPath = "/home/user/Pictures";
    s.plotLineColors[9] = {1, 2, 3};
    const SessionLoadResult ok = loadSession(serializeSession(s));
    REQUIRE(ok.status == SessionLoadStatus::Ok);
    CHECK(ok.session == s);

    std::vector<std::string> lines = sessionLines(s);
    // Wrong length: nothing applied.
    std::vector<std::string> shorter(lines.begin(), lines.end() - 1);
    const SessionLoadResult len = loadSession(joinLines(shorter));
    CHECK(len.status == SessionLoadStatus::LengthError);
    CHECK(len.session == Session{});
    std::string unterminated = joinLines(lines);
    unterminated.pop_back();  // the footer line loses its '\n' and is dropped by the reader
    CHECK(loadSession(unterminated).status == SessionLoadStatus::LengthError);
    lines.push_back("extra");
    CHECK(loadSession(joinLines(lines)).status == SessionLoadStatus::LengthError);
    lines.pop_back();

    // Unreadable number on line 5: lines 1-4 already applied, the rest keep the base values.
    lines[5] = "abc";
    const SessionLoadResult bad = loadSession(joinLines(lines));
    CHECK(bad.status == SessionLoadStatus::FormatError);
    CHECK(bad.badLine == 5);
    CHECK(bad.session.cameraIndex == 18);
    CHECK(bad.session.tempCorrection == 0.5f);
    CHECK(bad.session.dualPaletteIndex == Session{}.dualPaletteIndex);
    CHECK(bad.session.snapshotPath.empty());

    // Byte globals wrap, booleans need exactly "True".
    lines = sessionLines(Session{});
    lines[1] = "300";
    lines[4] = "true";
    const SessionLoadResult wrap = loadSession(joinLines(lines));
    REQUIRE(wrap.status == SessionLoadStatus::Ok);
    CHECK(wrap.session.cameraIndex == 44);
    CHECK_FALSE(wrap.session.fixedAspectRatio);
}

TEST_CASE("emissivity table") {
    REQUIRE(emissivityCount() == 77);
    CHECK(emissivity(0).material == "Camera Default");
    CHECK(emissivity(0).value == 0.98f);
    CHECK(emissivity(1).material == "Perfect BlackBody");
    CHECK(emissivity(1).dialogValue() == 1.0);
    CHECK(emissivity(76).material == "Zinc, Sheet");
    CHECK(emissivity(76).dialogValue() == 0.2);
    CHECK(emissivity(77).material.empty());
    CHECK(emissivity(-1).material.empty());
    CHECK(emissivityHeader(0) == "Type Of Material:");
    CHECK(emissivityHeader(1) == "Emissivity Value:");
    std::set<std::string_view> names;
    for (int i = 0; i < emissivityCount(); ++i) {
        const EmissivityEntry e = emissivity(i);
        CAPTURE(e.material);
        names.insert(e.material);
        CHECK(e.dialogValue() > 0.0);
        CHECK(e.dialogValue() <= 1.0);
        const double hundredths = e.dialogValue() * 100.0;
        CHECK(hundredths == doctest::Approx(std::round(hundredths)).epsilon(1e-12));  // two decimals exactly
    }
    CHECK(names.size() == 77);
}

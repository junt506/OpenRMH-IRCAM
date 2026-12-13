// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The CSV text the legacy app writes (src/RMH_Winforms_Library.cpp: RMH_Winforms_WriteHeaderStringsToCSVFile,
// _WriteDataArrayToCSVFile, _WriteDataArrayMatrixToCSVFile, _GenerateAndWriteCSVFile). Each function returns the text
// with '\n' line ends; the legacy app wrote through a text-mode std::ofstream, so files on Windows get "\r\n". Use
// appendTextFile / replaceTextFile, which open in text mode too.
#pragma once

#include <filesystem>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ircam/text_format.h"

namespace ircam {

// Delimiter combo-box index -> delimiter (RMH_ThermalViewer_UpdateDataLoggingCSVDataDelimiter and the full-frame
// equivalent): 0 ",", 1 ";", 2 ":", 3 " ", 4 "\t". nullopt for any other index (the legacy app kept the old one).
std::optional<std::string_view> csvDelimiter(int index) noexcept;
inline constexpr std::string_view kDefaultCsvDelimiter = ",";
std::vector<std::string_view> csvDelimiterNames();  // "Comma", "Semicolon", "Colon", "Space", "Tab"

// Header line: the first `count` strings joined by the delimiter, then a line end.
std::string csvHeaderLine(std::span<const std::string> headers, std::size_t count, std::string_view delimiter);

// Data row: rowId, rowHeader, then each value as .NET "F5", joined by the delimiter. With no values the row still
// ends in a delimiter ("1,1000,"), as in the legacy app.
std::string csvDataRow(std::string_view rowId, std::string_view rowHeader, std::span<const double> values,
                       std::string_view delimiter);

// Full-frame temperature matrix: "Time And Data For Captured Data: <HH:mm:ss.fff dd-MM-yyyy>", a blank line, then
// `height` rows of `width` "F5" values.
std::string csvMatrix(const double* values, unsigned width, unsigned height, std::string_view delimiter,
                      const LocalTime& capturedAt);

// Lines each followed by a line end (RMH_Winforms_GenerateAndWriteCSVFile).
std::string joinLines(std::span<const std::string> lines);

// Legacy file names.
std::string dataLogFileName(const LocalTime& t);        // "DataLogSession_HHmmssfffddMMyyyy.txt"
std::string frameTempDataFileName(const LocalTime& t);  // "FrameTempData_HHmmssfffddMMyyyy.txt"

// RMH_Winforms_ReadLinesFromCSVFile: the lines of a text, split at '\n'. As in the legacy reader a final line that is
// not terminated by '\n' is dropped. A trailing '\r' is removed from every line (new: a file written on Windows and
// read on Linux), so both line-end styles load.
std::vector<std::string> readLegacyLines(std::string_view text);

// Text-mode file helpers (native line ends). Return false if the file cannot be opened.
bool appendTextFile(const std::string& path, std::string_view text);
// The same, for a path that may hold non-ASCII characters (on Windows a std::string path is read in the ANSI code page).
bool appendTextFile(const std::filesystem::path& path, std::string_view text);
bool replaceTextFile(const std::string& path, std::string_view text);
std::optional<std::string> readTextFile(const std::string& path);

}  // namespace ircam

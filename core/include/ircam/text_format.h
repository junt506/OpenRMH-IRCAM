// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Text conversions that reproduce what the legacy app writes and reads, independent of the process locale (a Qt
// app calls setlocale(LC_ALL, ""), which would otherwise turn "1.5" into "1,5" for printf/strtod).
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace ircam {

// System::Double::ToString("F<decimals>") as .NET Framework 4.x formats it with an invariant ("." separator) culture:
// the value is first rounded to 15 significant digits, then to `decimals` places, half away from zero, on that
// decimal string; a result of zero never carries a minus sign; NaN -> "NaN", +-inf -> "Infinity" / "-Infinity".
// The legacy app used the *current* culture, so a Danish or German Windows wrote "23,45000" (defect D18); the port
// always writes ".".
std::string formatDotNetFixed(double value, int decimals);

// System::Single::ToString("F<decimals>") as .NET Framework 4.x formats a float (GLfloat labels in the OpenGL widgets):
// as formatDotNetFixed, but rounded to 7 significant digits (FLOAT_PRECISION) first, so 1.05f -> "1.1" with F1 where
// the double path gives "1.0".
std::string formatDotNetSingleFixed(float value, int decimals);

// RMH_Conversion_FloatToStdString: std::ostringstream << std::fixed << setprecision(p) << value (classic locale).
std::string formatCppFixed(float value, int precision);

// RMH_Conversion_StdStringToInt (std::stoi, then converted to unsigned int) and RMH_Conversion_StdStringToFloat
// (std::stof), with the same acceptance rules: leading white space skipped, optional sign, the longest valid prefix
// parsed, trailing characters ignored; nullopt where std::sto* would throw. Locale-independent.
std::optional<unsigned int> parseLegacyInt(std::string_view text);
std::optional<float> parseLegacyFloat(std::string_view text);

// RMH_Conversion_StdStringToBoolean: exactly "True" is true, anything else false.
inline bool parseLegacyBool(std::string_view text) { return text == "True"; }
// System::Boolean::ToString()
inline std::string_view formatDotNetBool(bool value) { return value ? "True" : "False"; }

// Local wall-clock time, as System::DateTime::Now supplies it to the legacy file-name and header formats.
struct LocalTime {
    int year = 2000, month = 1, day = 1, hour = 0, minute = 0, second = 0, millisecond = 0;
};
std::string formatFileTimestamp(const LocalTime& t);    // "HHmmssfffddMMyyyy"
std::string formatHeaderTimestamp(const LocalTime& t);  // "HH:mm:ss.fff dd-MM-yyyy"

}  // namespace ircam

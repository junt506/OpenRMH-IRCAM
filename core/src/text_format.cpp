// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/text_format.h"

#include <charconv>
#include <cmath>
#include <limits>
#include <system_error>

namespace ircam {

namespace {

// .NET's NUMBER: decimal digits (no leading zeros), the position of the decimal point relative to them, a sign.
struct DecimalNumber {
    std::string digits;
    int scale = 0;
    bool negative = false;
};

// DoubleToNumber(value, precision, ...): `precision` significant digits, correctly rounded from the binary value.
DecimalNumber toDecimal(double value, int precision) {
    DecimalNumber n;
    n.negative = std::signbit(value);
    if (value == 0.0) return n;
    char buf[64];
    const auto res = std::to_chars(buf, buf + sizeof buf, std::fabs(value), std::chars_format::scientific, precision - 1);
    const std::string_view s(buf, static_cast<std::size_t>(res.ptr - buf));  // d.ddddddddddddddde[+-]XX
    const std::size_t e = s.find('e');
    n.digits.push_back(s[0]);
    n.digits.append(s.substr(2, e - 2));
    int exponent = 0;
    std::from_chars(s.data() + e + 1 + (s[e + 1] == '+' ? 1 : 0), s.data() + s.size(), exponent);
    n.scale = exponent + 1;
    while (!n.digits.empty() && n.digits.back() == '0') n.digits.pop_back();
    return n;
}

// RoundNumber(number, pos) from the .NET Framework number formatter, transcribed.
void roundNumber(DecimalNumber& n, int pos) {
    std::string& dig = n.digits;
    int i = 0;
    while (i < pos && i < static_cast<int>(dig.size())) ++i;
    if (i == pos && i < static_cast<int>(dig.size()) && dig[static_cast<std::size_t>(i)] >= '5') {
        while (i > 0 && dig[static_cast<std::size_t>(i - 1)] == '9') --i;
        if (i > 0) {
            ++dig[static_cast<std::size_t>(i - 1)];
        } else {
            ++n.scale;
            dig.assign(1, '1');
            i = 1;
        }
    } else {
        while (i > 0 && dig[static_cast<std::size_t>(i - 1)] == '0') --i;
    }
    if (i == 0) {
        n.scale = 0;
        n.negative = false;
    }
    dig.resize(static_cast<std::size_t>(i));
}

std::string twoDigits(int v) {
    std::string s(2, '0');
    s[0] = static_cast<char>('0' + (v / 10) % 10);
    s[1] = static_cast<char>('0' + v % 10);
    return s;
}

std::string digitsN(int v, int width) {
    std::string s(static_cast<std::size_t>(width), '0');
    for (int k = width - 1; k >= 0; --k) {
        s[static_cast<std::size_t>(k)] = static_cast<char>('0' + v % 10);
        v /= 10;
    }
    return s;
}

std::size_t skipSpace(std::string_view t) {
    std::size_t i = 0;
    while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\v' || t[i] == '\f' || t[i] == '\r')) ++i;
    return i;
}

}  // namespace

namespace {
std::string formatDotNet(double value, int decimals, int precision) {
    if (std::isnan(value)) return "NaN";
    if (std::isinf(value)) return value > 0 ? "Infinity" : "-Infinity";
    DecimalNumber n = toDecimal(value, precision);
    roundNumber(n, n.scale + decimals);

    std::string out;
    if (n.negative) out.push_back('-');
    auto digitAt = [&](int k) -> char {
        return (k >= 0 && k < static_cast<int>(n.digits.size())) ? n.digits[static_cast<std::size_t>(k)] : '0';
    };
    if (n.scale <= 0) {
        out.push_back('0');
    } else {
        for (int k = 0; k < n.scale; ++k) out.push_back(digitAt(k));
    }
    if (decimals > 0) {
        out.push_back('.');
        for (int k = 0; k < decimals; ++k) out.push_back(digitAt(n.scale + k));
    }
    return out;
}

}  // namespace

std::string formatDotNetFixed(double value, int decimals) { return formatDotNet(value, decimals, 15); }

std::string formatDotNetSingleFixed(float value, int decimals) { return formatDotNet(static_cast<double>(value), decimals, 7); }

std::string formatCppFixed(float value, int precision) {
    char buf[512];
    const auto res = std::to_chars(buf, buf + sizeof buf, static_cast<double>(value), std::chars_format::fixed, precision);
    if (res.ec != std::errc()) return {};
    return std::string(buf, res.ptr);
}

std::optional<unsigned int> parseLegacyInt(std::string_view text) {
    std::size_t i = skipSpace(text);
    bool negative = false;
    if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
        negative = text[i] == '-';
        ++i;
    }
    long long v = 0;
    const auto res = std::from_chars(text.data() + i, text.data() + text.size(), v, 10);
    if (res.ec != std::errc() || res.ptr == text.data() + i) return std::nullopt;
    if (negative) v = -v;
    if (v < std::numeric_limits<int>::min() || v > std::numeric_limits<int>::max()) return std::nullopt;  // stoi: out_of_range
    return static_cast<unsigned int>(static_cast<int>(v));
}

std::optional<float> parseLegacyFloat(std::string_view text) {
    std::size_t i = skipSpace(text);
    bool negative = false;
    if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
        negative = text[i] == '-';
        ++i;
    }
    if (i < text.size() && (text[i] == '+' || text[i] == '-')) return std::nullopt;
    float v = 0.0f;
    const auto res = std::from_chars(text.data() + i, text.data() + text.size(), v, std::chars_format::general);
    if (res.ec != std::errc() || res.ptr == text.data() + i) return std::nullopt;
    return negative ? -v : v;
}

std::string formatFileTimestamp(const LocalTime& t) {
    return twoDigits(t.hour) + twoDigits(t.minute) + twoDigits(t.second) + digitsN(t.millisecond, 3) + twoDigits(t.day) +
           twoDigits(t.month) + digitsN(t.year, 4);
}

std::string formatHeaderTimestamp(const LocalTime& t) {
    return twoDigits(t.hour) + ":" + twoDigits(t.minute) + ":" + twoDigits(t.second) + "." + digitsN(t.millisecond, 3) + " " +
           twoDigits(t.day) + "-" + twoDigits(t.month) + "-" + digitsN(t.year, 4);
}

}  // namespace ircam

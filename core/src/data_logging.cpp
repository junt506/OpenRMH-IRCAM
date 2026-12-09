// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/data_logging.h"

#include <utility>

#include "ircam/csv.h"

namespace ircam {

std::uint32_t dataLogDurationMs(unsigned hours, unsigned minutes, unsigned seconds) {
    // Legacy: (unsigned short * 3600000) in int, which overflows above 596 h; the two's-complement wrap and the
    // 32-bit unsigned long store give exactly this modular result.
    return static_cast<std::uint32_t>(hours) * 3600000u + static_cast<std::uint32_t>(minutes) * 60000u +
           static_cast<std::uint32_t>(seconds) * 1000u;
}

std::uint32_t dataLogIntervalMs(double seconds) { return static_cast<std::uint32_t>(seconds * 1000.0); }

DataLogSession::DataLogSession(std::uint32_t intervalMs, std::uint32_t durationMs, std::vector<std::string> names,
                               std::string delimiter)
    : intervalMs_(intervalMs), durationMs_(durationMs), names_(std::move(names)), delimiter_(std::move(delimiter)) {
    if (names_.size() > kDataLogMaxSets) names_.resize(kDataLogMaxSets);
}

std::string DataLogSession::header() const {
    std::vector<std::string> headers = {"Sample", "Time(ms)"};
    headers.insert(headers.end(), names_.begin(), names_.end());
    return csvHeaderLine(headers, headers.size(), delimiter_);
}

std::optional<std::string> DataLogSession::step(std::span<const double> values) {
    if (!running_) return std::nullopt;
    elapsedMs_ += intervalMs_;
    samples_ += 1;
    if (elapsedMs_ >= durationMs_ + intervalMs_) {
        running_ = false;
        return std::nullopt;
    }
    const std::size_t n = values.size() < names_.size() ? values.size() : names_.size();
    return csvDataRow(std::to_string(samples_), std::to_string(elapsedMs_), values.first(n), delimiter_);
}

}  // namespace ircam

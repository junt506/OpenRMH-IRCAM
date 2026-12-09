// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Data logging (src/RMH_Application_ThermalViewer.cpp: RMH_ThermalViewer_StartDataLogging, _StopDataLogging,
// _DataLoggingThreadProcess). The legacy timer variables are `unsigned long`, 32 bits on Windows; uint32_t keeps
// that arithmetic on every platform.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ircam {

inline constexpr std::size_t kDataLogMaxSets = 10;  // _2DPlotMaxNumberOfDataSets

// Duration up/downs: hours 0-719, minutes 0-59, seconds 0-59.
std::uint32_t dataLogDurationMs(unsigned hours, unsigned minutes, unsigned seconds);
// Interval up/down (0.04-7200 s, two decimals): (unsigned long)(seconds * 1000.0). Truncates, so some values lose
// a millisecond (2.01 s -> 2009 ms, defect D20); kept.
std::uint32_t dataLogIntervalMs(double seconds);

class DataLogSession {
public:
    // names: the combo-box text of each active data set, in check-box order (at most 10).
    DataLogSession(std::uint32_t intervalMs, std::uint32_t durationMs, std::vector<std::string> names, std::string delimiter);

    // The header line written when logging starts: "Sample", "Time(ms)", then the names.
    std::string header() const;

    // One pass of the logging thread after sleeping intervalMs: advances the clock and the sample counter and returns
    // the row to append, or nullopt once the session has ended (the elapsed time reached duration + interval; no row
    // is written for that pass). `values` holds one value per data set, read at that moment.
    std::optional<std::string> step(std::span<const double> values);

    void stop() { running_ = false; }  // RMH_ThermalViewer_StopDataLogging
    bool running() const { return running_; }
    std::uint32_t elapsedMs() const { return elapsedMs_; }
    std::uint32_t samples() const { return samples_; }
    std::size_t setCount() const { return names_.size(); }

private:
    std::uint32_t intervalMs_;
    std::uint32_t durationMs_;
    std::vector<std::string> names_;
    std::string delimiter_;
    std::uint32_t elapsedMs_ = 0;
    std::uint32_t samples_ = 0;
    bool running_ = true;
};

}  // namespace ircam

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Fuzz targets for the file loaders: RAW snapshot (PNG), RAW recording (AVI), session file. Each target feeds the
// bytes through the same calls the app makes when a user opens such a file, and must neither crash nor trip
// ASan/UBSan, whatever the bytes. Built two ways: as libFuzzer binaries (clang, IRCAM_FUZZ=ON, CI job "fuzz") and
// as a replay driver that runs valid seeds plus deterministic mutations (always built, run by ctest).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ircam_fuzz {

using Bytes = std::vector<std::uint8_t>;

struct Target {
    const char* name;
    int (*run)(const std::uint8_t* data, std::size_t size);
    std::vector<Bytes> (*seeds)();
};

int snapshot(const std::uint8_t* data, std::size_t size);
int snapshotFrame(const std::uint8_t* data, std::size_t size);
int recording(const std::uint8_t* data, std::size_t size);
int session(const std::uint8_t* data, std::size_t size);

std::vector<Bytes> snapshotSeeds();
std::vector<Bytes> snapshotFrameSeeds();
std::vector<Bytes> recordingSeeds();
std::vector<Bytes> sessionSeeds();

const std::vector<Target>& targets();

// Whether the last input went all the way through (analysis set up / session applied). The replay driver requires
// it of every unmutated seed, so the seeds keep reaching the deep code paths.
bool lastAccepted();

}  // namespace ircam_fuzz

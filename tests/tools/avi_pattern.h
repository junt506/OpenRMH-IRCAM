// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// Deterministic frame-buffer contents for the RAW recording cross-checks. Shared by the core tests, the
// ircam_avi_tool CLI and legacy_opencv_avi.cpp (built against the legacy app's OpenCV 4.9.0); the Python
// cross-check (opencv_avi_crosscheck.py) computes the same formula. Plain C++ so it builds anywhere.
#ifndef IRCAM_TESTS_AVI_PATTERN_H
#define IRCAM_TESTS_AVI_PATTERN_H

#include <cstdint>

// Byte k of the camera frame buffer (frameWidth * (frameHeight + 1) * 3 bytes) for frame number f.
inline std::uint8_t ircam_avi_pattern_byte(std::uint64_t k, std::uint64_t f) {
    return static_cast<std::uint8_t>((k * 7u + f * 13u + k / 251u) & 0xFFu);
}

#endif

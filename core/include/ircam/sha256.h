// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
// SHA-256 (FIPS 180-4) for content digests in tests, tools and file provenance. Not for security use.
#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace ircam {

std::string sha256Hex(std::span<const std::uint8_t> data);

}  // namespace ircam

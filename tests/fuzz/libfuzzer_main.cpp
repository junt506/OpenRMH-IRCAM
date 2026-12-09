// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// libFuzzer entry point; IRCAM_FUZZ_TARGET selects the target at compile time (one binary per target).

#include <cstddef>
#include <cstdint>

#include "fuzz_targets.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    return ircam_fuzz::IRCAM_FUZZ_TARGET(data, size);
}

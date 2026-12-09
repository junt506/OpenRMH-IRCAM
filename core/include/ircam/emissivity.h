// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The material emissivity table of the "Emissivity Table" dialog, served from the author's
// src/RMH_EmissivityTable_Resources.h (source of truth, compiled verbatim, ADR-005).
#pragma once

#include <string_view>

namespace ircam {

struct EmissivityEntry {
    std::string_view material;  // EmissivityMaterialNames[i]
    float value = 0.0f;         // MaterialEmissivityValues[i] (float, as stored)
    // The value the dialog puts in the emissivity box: (System::Decimal)float keeps 7 significant digits, so every
    // table value arrives with its two written decimals (0.98f -> 0.98).
    double dialogValue() const noexcept;
};

int emissivityCount() noexcept;                     // 77
EmissivityEntry emissivity(int index) noexcept;     // index 0 = "Camera Default" (0.98); out of range -> {"", 0}
std::string_view emissivityHeader(int column) noexcept;  // "Type Of Material:", "Emissivity Value:"

}  // namespace ircam

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/emissivity.h"

#include <cmath>
#include <string>
#include <vector>

#include <RMH_EmissivityTable_Resources.h>

namespace ircam {

static_assert(_EmissivityTableNumberOfElements == 77);

double EmissivityEntry::dialogValue() const noexcept {
    // 7 significant digits of a value below 10: round to 6 decimals (decimal rounding of the float's exact value).
    return std::round(static_cast<double>(value) * 1e6) / 1e6;
}

int emissivityCount() noexcept { return _EmissivityTableNumberOfElements; }

EmissivityEntry emissivity(int index) noexcept {
    if (index < 0 || index >= _EmissivityTableNumberOfElements || static_cast<std::size_t>(index) >= EmissivityMaterialNames.size())
        return {};
    return {EmissivityMaterialNames[static_cast<std::size_t>(index)], MaterialEmissivityValues[index]};
}

std::string_view emissivityHeader(int column) noexcept {
    if (column < 0 || static_cast<std::size_t>(column) >= EmissivityTableHeaderStrings.size()) return {};
    return EmissivityTableHeaderStrings[static_cast<std::size_t>(column)];
}

}  // namespace ircam

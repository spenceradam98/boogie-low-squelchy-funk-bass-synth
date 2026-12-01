// Factory presets: each one is the defaults plus a few overrides, and an accent pattern.
#pragma once

#include "Params.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace bl
{
struct Preset
{
    std::string name;
    std::array<float, NumParams> values;
    uint16_t accentMask;
};

const std::vector<Preset>& factoryPresets();
std::array<float, NumParams> defaultValues();

// "x..x..x." style pattern (16 chars, x = accent) to a step mask (bit 0 = step 1).
uint16_t maskFromString (const char* s);
} // namespace bl

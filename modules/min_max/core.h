// SPDX-License-Identifier: GPL-3.0-only
// Min/Max maths (LOGIC-3, proposal 0039 section 8.1). Plain C++17: no ws:: type, no SDK header.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace min_max {
struct MinMaxCore {
    static constexpr float kLimit = 16.f; // CV outputs are clamped to +-16

    // A non-finite input (NaN, +-inf) reads as 0.
    static float read(float x) noexcept { return std::isfinite(x) ? x : 0.f; }

    // One sample: lo is the smaller of a and b, hi the larger, both clamped to +-16.
    // Clamping is monotone, so lo <= hi holds on every sample.
    static void pair(float a, float b, float &lo, float &hi) noexcept {
        const float x = read(a), y = read(b);
        lo = std::clamp(std::min(x, y), -kLimit, kLimit);
        hi = std::clamp(std::max(x, y), -kLimit, kLimit);
    }
};
} // namespace min_max

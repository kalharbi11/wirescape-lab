// SPDX-License-Identifier: GPL-3.0-only
// Arithmetic maths (LOGIC-4, proposal 0039 section 8.1). Plain C++17: no ws:: type, no SDK header.
// dsp.h adapts ports to this; the rules here are the ones tests.cpp checks on this file directly.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace arithmetic {

struct ArithmeticOut {
    float sum;
    float difference;
    float product;
};

struct ArithmeticCore {
    static constexpr float kLimit = 16.f;

    // A non-finite input reads as 0; a finite one is returned unchanged.
    static float read(float x) noexcept { return std::isfinite(x) ? x : 0.f; }

    // Every CV output is clamped to +-16. Inputs are finite and non-NaN here, so the clamp never sees NaN.
    static float limit(float x) noexcept { return std::clamp(x, -kLimit, kLimit); }

    // One sample. `b_connected` false means b is unpatched: sum and difference use b's unpatched value (0),
    // and the product counts b as 1, so the product passes a (bit-identical to a while a is within +-16).
    static ArithmeticOut frame(float a, float b, bool b_connected) noexcept {
        a = read(a);
        const float bv = b_connected ? read(b) : 0.f;
        const float pv = b_connected ? bv : 1.f;
        return {limit(a + bv), limit(a - bv), limit(a * pv)};
    }
};

} // namespace arithmetic

// SPDX-License-Identifier: GPL-3.0-only
// Logic DSP core (LOGIC-2, proposal 0039 section 8.1). Plain C++17: only <algorithm>, <cmath>
// and <cstdint>; no ws:: and no SDK header. dsp.h adapts the ports to this file.
//
// Logic is combinational: each output depends only on the current a, b and threshold, so the
// core keeps no state. reset() has nothing to clear, and a fresh instance and a reset one
// produce the same output for the same input.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace logic {

constexpr float kThresholdMin = 0.1f;
constexpr float kThresholdMax = 0.9f;
constexpr float kThresholdDefault = 0.5f;

struct Gates {
    float and_;  // a AND b
    float or_;   // a OR b
    float xor_;  // a XOR b
    float not_a; // NOT a
};

// The threshold used for comparison. A non-finite threshold reads as the default; a finite one
// is held to the parameter's range.
inline float effective_threshold(float threshold) noexcept {
    return std::isfinite(threshold) ? std::clamp(threshold, kThresholdMin, kThresholdMax)
                                    : kThresholdDefault;
}

// An input is high when it is finite and at or above the threshold. A non-finite input reads
// as 0, which is always low because the threshold is at least kThresholdMin.
inline bool is_high(float x, float threshold) noexcept { return std::isfinite(x) && x >= threshold; }

inline float as_gate(bool high) noexcept { return high ? 1.f : 0.f; }

// The four gate outputs for one sample. Every output is exactly 0.0 or 1.0.
inline Gates combine(float a, float b, float threshold) noexcept {
    const float t = effective_threshold(threshold);
    const bool ha = is_high(a, t);
    const bool hb = is_high(b, t);
    return Gates{as_gate(ha && hb), as_gate(ha || hb), as_gate(ha != hb), as_gate(!ha)};
}

struct LogicCore {
    // Stateless: nothing to prepare or reset.
    static Gates step(float a, float b, float threshold) noexcept { return combine(a, b, threshold); }
};

} // namespace logic

// SPDX-License-Identifier: GPL-3.0-only
// Sample & Hold DSP core (LOGIC-5, A274, proposal 0039 section 8.1): plain C++17; no ws:: and no SDK header.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sample_hold {
constexpr uint32_t kMaxVoices = 16; // WS2_MAX_CHANNELS
constexpr float kGateThreshold = .5f;
constexpr float kLimit = 16.f;

// One voice. Mode 0 = Sample (take `in` on a rising edge), 1 = Track (follow `in` while the trigger is high).
struct Voice {
    float held = 0.f;
    bool prev_high = false; // previous trigger sample; low after reset
    void reset() { held = 0.f; prev_high = false; }
    float step(float in, float trigger, bool track) {
        const bool high = trigger >= kGateThreshold; // NaN compares false: low
        if (!std::isfinite(in)) in = 0.f;
        in = std::min(kLimit, std::max(-kLimit, in));
        if (track ? high : (high && !prev_high)) held = in;
        prev_high = high;
        return held;
    }
};

struct SampleHoldCore {
    Voice voices[kMaxVoices]{};
    void reset() { for (auto &v : voices) v.reset(); }
    float step(uint32_t channel, float in, float trigger, bool track) {
        return voices[channel % kMaxVoices].step(in, trigger, track);
    }
};
} // namespace sample_hold

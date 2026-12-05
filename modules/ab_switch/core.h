// SPDX-License-Identifier: GPL-3.0-only
// A/B Switch core (LOGIC-6, A274, proposal 0039 section 8.1): plain C++17, no ws:: and no SDK header.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ab_switch {
constexpr uint32_t kMaxVoices = 16; // WS2_MAX_CHANNELS

inline float finite_or_zero(float x) { return std::isfinite(x) ? x : 0.f; }

struct AbSwitchCore {
    struct Voice {
        bool choice_b = false; // the side the switch is heading for
        bool prev_high = false; // previous select value is low after reset
        uint32_t pos = 0;       // crossfade position 0..n; 0 is all A, n is all B
        uint32_t n = 0;         // fade length in samples the position is counted in
    };
    Voice voices[kMaxVoices]{};
    float sample_rate = 48000.f;

    void prepare(float rate) {
        sample_rate = rate > 0.f && std::isfinite(rate) ? rate : 48000.f;
        reset();
    }
    void reset() {
        for (auto &v : voices) v = Voice{};
    }
    // Fade length in samples; 0 means switch on the sample.
    uint32_t fade_samples(float fade_ms) const {
        const float ms = std::clamp(finite_or_zero(fade_ms), 0.f, 50.f);
        if (ms <= 0.f) return 0;
        return std::max<uint32_t>(1u, uint32_t(std::lround(ms * sample_rate * 0.001f)));
    }
    // One sample for one voice. toggle: mode 1. select is high at >= 0.5.
    float process(uint32_t c, float a, float b, float select, bool toggle, float fade_ms) {
        Voice &v = voices[c % kMaxVoices];
        a = finite_or_zero(a);
        b = finite_or_zero(b);
        const bool high = finite_or_zero(select) >= .5f;
        if (toggle) {
            if (high && !v.prev_high) v.choice_b = !v.choice_b;
        } else {
            v.choice_b = high;
        }
        v.prev_high = high;

        const uint32_t n = fade_samples(fade_ms);
        if (n == 0) {
            v.n = 0;
            v.pos = 0;
            return v.choice_b ? b : a;
        }
        if (v.n != n) { // first use, or the fade time changed: keep the same mix
            if (v.n == 0) v.pos = v.choice_b ? n : 0;
            else v.pos = uint32_t(std::lround(double(v.pos) * double(n) / double(v.n)));
            v.pos = std::min(v.pos, n);
            v.n = n;
        }
        float out;
        if (v.pos == 0) out = a;
        else if (v.pos == n) out = b;
        else {
            const float m = float(v.pos) / float(n);
            out = a * (1.f - m) + b * m;
        }
        if (v.choice_b) { if (v.pos < n) ++v.pos; }
        else if (v.pos > 0) --v.pos;
        return out;
    }
};
} // namespace ab_switch

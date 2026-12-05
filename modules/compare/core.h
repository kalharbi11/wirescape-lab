// SPDX-License-Identifier: GPL-3.0-only
// Compare (LOGIC-1, A274, proposal 0039 section 8.1): plain C++17 DSP core. No ws:: and no SDK header here.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace compare {
constexpr uint32_t kCoreVoices = 16; // WS2_MAX_CHANNELS

// One Schmitt comparator per voice on d = a - b.
//   on  when d > threshold + h/2,  off when d < threshold - h/2,  otherwise hold.
// h = 0 is strict: high = (d > threshold).
struct CompareCore {
    bool high[kCoreVoices]{};

    void reset() {
        for (bool &h : high) h = false;
    }
    static float clean(float x) { return std::isfinite(x) ? x : 0.f; }

    // Returns the new state of `greater` for voice c; `less` is its complement.
    bool step(uint32_t c, float a, float b, float threshold, float hysteresis) {
        const float d = clean(a) - clean(b);
        const float t = clean(threshold);
        const float h = std::max(0.f, clean(hysteresis));
        bool &s = high[c];
        if (h <= 0.f) {
            s = d > t;
        } else {
            const float half = .5f * h;
            if (d > t + half) s = true;
            else if (d < t - half) s = false;
        }
        return s;
    }
};
} // namespace compare

// SPDX-License-Identifier: GPL-3.0-only
// Min/Max (LOGIC-3, proposal 0039 section 8.1). The descriptor is final (LOGIC-0); the maths is in core.h.
#pragma once
#include "core.h"
#include "wirescape_sdk.h"
#include <array>
#include <cstdint>

namespace min_max {

struct MinMax {
    static constexpr ws::Info info{"essentials.min_max", "Min/Max", 1};
    static constexpr std::array inputs{ws::port("a", "A", WS2_CV_BI, WS2_POLY, 0.f),
                                        ws::port("b", "B", WS2_CV_BI, WS2_POLY, 0.f)};
    static constexpr std::array outputs{ws::port("min", "Min", WS2_CV_BI, WS2_POLY, 0.f),
                                        ws::port("max", "Max", WS2_CV_BI, WS2_POLY, 0.f)};
    static constexpr std::array<ws2_param, 0> params{};

    // Stateless: every sample depends only on the current inputs, so reset() has nothing to clear
    // and no per-voice state exists. Only the save version word is written (0039 section 8.1).
    static constexpr uint32_t kStateVersion = 1;

    void prepare(const ws::Setup &) {}
    void reset() {}

    void process(ws::Block &b) {
        const uint32_t n = b.channels();
        b.out(0).set_channels(n);
        b.out(1).set_channels(n);
        b.out(0).mark_constant(false);
        b.out(1).mark_constant(false);
        for (uint32_t c = 0; c < n; ++c) {
            const auto a = b.in(0).ch(c);
            const auto bb = b.in(1).ch(c);
            float *lo = b.out(0).ch(c);
            float *hi = b.out(1).ch(c);
            if (!lo || !hi) continue;
            for (uint32_t i = 0; i < b.frames(); ++i)
                MinMaxCore::pair(a[i], bb[i], lo[i], hi[i]);
        }
    }

    int save_state(ws::Writer w) { return w.u32(kStateVersion) ? WS2_OK : WS2_CAPACITY; }
    int load_state(ws::Reader r) {
        uint32_t version = 0;
        if (!r.u32(version)) return WS2_INVALID;
        return version == kStateVersion ? WS2_OK : WS2_UNSUPPORTED;
    }
};
} // namespace min_max

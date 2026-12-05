// SPDX-License-Identifier: GPL-3.0-only
// Scaffold (LOGIC-0, A274, proposal 0039): the descriptor is final, the DSP is a stub.
#pragma once
#include "wirescape_sdk.h"
#include <array>
#include <cstdint>

namespace arithmetic {

struct Arithmetic {
    static constexpr ws::Info info{"essentials.arithmetic", "Arithmetic", 1};
    static constexpr std::array inputs{ws::port("a", "A", WS2_CV_BI, WS2_POLY, 0.f),
                                        ws::port("b", "B", WS2_CV_BI, WS2_POLY, 0.f)};
    static constexpr std::array outputs{ws::port("sum", "Sum", WS2_CV_BI, WS2_POLY, 0.f),
                                        ws::port("difference", "Difference", WS2_CV_BI, WS2_POLY, 0.f),
                                        ws::port("product", "Product", WS2_CV_BI, WS2_POLY, 0.f)};
    static constexpr std::array<ws2_param, 0> params{};

    void prepare(const ws::Setup &) {}
    void reset() {}
    // Stub: every output channel is 0.
    void process(ws::Block &b) {
        for (uint32_t k = 0; k < 3; ++k) {
            auto out = b.out(k);
            const uint32_t n = b.channels() ? b.channels() : 1u;
            out.set_channels(n);
            out.mark_constant(false);
            for (uint32_t c = 0; c < n; ++c) {
                float *p = out.ch(c);
                if (!p) continue;
                for (uint32_t i = 0; i < b.frames(); ++i) p[i] = 0.f;
            }
        }
    }
};
} // namespace arithmetic

// SPDX-License-Identifier: GPL-3.0-only
// Arithmetic (LOGIC-4, proposal 0039 section 8.1). The descriptor is final (LOGIC-0); the maths is in core.h.
#pragma once
#include "core.h"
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

    // Stateless: nothing to prepare, nothing to reset. Every output sample is a pure function of this sample.
    void prepare(const ws::Setup &) {}
    void reset() {}

    void process(ws::Block &b) {
        const uint32_t n = b.channels() ? b.channels() : 1u;
        const bool b_connected = b.in(1).connected();
        for (uint32_t k = 0; k < 3; ++k) {
            auto out = b.out(k);
            out.set_channels(n);
            out.mark_constant(false);
        }
        for (uint32_t c = 0; c < n; ++c) {
            float *sum = b.out(0).ch(c);
            float *difference = b.out(1).ch(c);
            float *product = b.out(2).ch(c);
            if (!sum || !difference || !product) continue;
            for (uint32_t i = 0; i < b.frames(); ++i) {
                const ArithmeticOut r = ArithmeticCore::frame(b.in(0).value(c, i), b.in(1).value(c, i), b_connected);
                sum[i] = r.sum;
                difference[i] = r.difference;
                product[i] = r.product;
            }
        }
    }

    // Nothing but the parameters is saved (0038 section 2): a version word only.
    int save_state(ws::Writer w) { return w.u32(1) ? WS2_OK : WS2_CAPACITY; }
    int load_state(ws::Reader r) {
        uint32_t version;
        if (!r.u32(version)) return WS2_INVALID;
        return version == 1 ? WS2_OK : WS2_UNSUPPORTED;
    }
};
} // namespace arithmetic

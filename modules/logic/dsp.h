// SPDX-License-Identifier: GPL-3.0-only
// Scaffold (LOGIC-0, A274, proposal 0039): the descriptor is final, the DSP is a stub.
#pragma once
#include "wirescape_sdk.h"
#include <array>
#include <cstdint>

namespace logic {
enum Param : uint8_t { THRESHOLD, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct Logic {
    static constexpr ws::Info info{"essentials.logic", "Logic", 1};
    static constexpr std::array inputs{ws::port("a", "A", WS2_GATE, WS2_POLY, 0.f),
                                        ws::port("b", "B", WS2_GATE, WS2_POLY, 0.f)};
    static constexpr std::array outputs{ws::port("and", "AND", WS2_GATE, WS2_POLY, 0.f),
                                        ws::port("or", "OR", WS2_GATE, WS2_POLY, 0.f),
                                        ws::port("xor", "XOR", WS2_GATE, WS2_POLY, 0.f),
                                        ws::port("not_a", "NOT A", WS2_GATE, WS2_POLY, 0.f)};
    static constexpr std::array params{
        ws::param("threshold", "Threshold", 0.1f, 0.9f, 0.5f, "", kMod, WS2_LINEAR, 0)};

    void prepare(const ws::Setup &) {}
    void reset() {}
    // Stub: every output channel is 0.
    void process(ws::Block &b) {
        for (uint32_t k = 0; k < 4; ++k) {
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
} // namespace logic

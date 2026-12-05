// SPDX-License-Identifier: GPL-3.0-only
// Scaffold (LOGIC-0, A274, proposal 0039): the descriptor is final, the DSP is a stub.
#pragma once
#include "wirescape_sdk.h"
#include <array>
#include <cstdint>

namespace ab_switch {
enum Param : uint8_t { MODE, FADE, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct AbSwitch {
    static constexpr ws::Info info{"essentials.ab_switch", "A/B Switch", 1};
    static constexpr std::array inputs{ws::port("a", "A", WS2_ANY, WS2_POLY, 0.f),
                                        ws::port("b", "B", WS2_ANY, WS2_POLY, 0.f),
                                        ws::port("select", "Select", WS2_GATE, WS2_POLY, 0.f)};
    static constexpr std::array outputs{ws::port("out", "Out", WS2_ANY, WS2_POLY, 0.f)};
    static constexpr std::array params{
        ws::param("mode", "Mode", 0.f, 1.f, 0.f, "", WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE, WS2_LINEAR, 0, 4, 1),
        ws::param("fade", "Fade", 0.f, 50.f, 1.f, "ms", kMod, WS2_LINEAR, 1)};

    void prepare(const ws::Setup &) {}
    void reset() {}
    // Stub: every output channel is 0.
    void process(ws::Block &b) {
        for (uint32_t k = 0; k < 1; ++k) {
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
} // namespace ab_switch

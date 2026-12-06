// SPDX-License-Identifier: GPL-3.0-only
// Compare (LOGIC-1, A274, proposal 0039 section 8.1): the descriptor is LOGIC-0's; this file adapts ports to core.h.
#pragma once
#include "core.h"
#include "wirescape_sdk.h"
#include <array>
#include <cstdint>

namespace compare {
enum Param : uint8_t { THRESHOLD, HYSTERESIS, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct Compare {
    static constexpr ws::Info info{"essentials.compare", "Compare", 1};
    static constexpr std::array inputs{ws::port("a", "A", WS2_CV_BI, WS2_POLY, 0.f),
                                        ws::port("b", "B", WS2_CV_BI, WS2_POLY, 0.f)};
    static constexpr std::array outputs{ws::port("greater", "Greater", WS2_GATE, WS2_POLY, 0.f),
                                        ws::port("less", "Less", WS2_GATE, WS2_POLY, 0.f)};
    static constexpr std::array params{
        ws::param("threshold", "Threshold", -1.f, 1.f, 0.f, "", kMod, WS2_LINEAR, 0),
        ws::param("hysteresis", "Hysteresis", 0.f, 0.5f, 0.01f, "", kMod, WS2_LINEAR, 1)};

    CompareCore core;

    void prepare(const ws::Setup &) { core.reset(); }
    void reset() { core.reset(); }
    void process(ws::Block &b) {
        const uint32_t n = b.channels() ? std::min<uint32_t>(b.channels(), WS2_MAX_CHANNELS) : 1u;
        auto g = b.out(0), l = b.out(1);
        g.set_channels(n);
        l.set_channels(n);
        g.mark_constant(false);
        l.mark_constant(false);
        for (uint32_t c = 0; c < n; ++c) {
            float *pg = g.ch(c), *pl = l.ch(c);
            if (!pg || !pl) continue;
            for (uint32_t i = 0; i < b.frames(); ++i) {
                const bool on = core.step(c, b.in(0).value(c, i), b.in(1).value(c, i),
                                          b.param(THRESHOLD).value(c, i), b.param(HYSTERESIS).value(c, i));
                pg[i] = on ? 1.f : 0.f;
                pl[i] = on ? 0.f : 1.f;
            }
        }
    }
    int save_state(ws::Writer w) const { return w.u32(1) ? WS2_OK : WS2_CAPACITY; }
    int load_state(ws::Reader r) {
        uint32_t version = 0;
        if (!r.u32(version)) return WS2_INVALID;
        if (version != 1) return WS2_UNSUPPORTED;
        reset();
        return WS2_OK;
    }
};
} // namespace compare

// SPDX-License-Identifier: GPL-3.0-only
// A/B Switch (A274, proposal 0039 section 8.1): ports adapt to core.h.
#pragma once
#include "wirescape_sdk.h"
#include "core.h"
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

    AbSwitchCore core;
    void prepare(const ws::Setup &s) { core.prepare(float(s.sample_rate())); }
    void reset() { core.reset(); }
    void process(ws::Block &b) {
        auto out = b.out(0);
        const uint32_t n = b.channels() ? b.channels() : 1u;
        out.set_channels(n);
        out.mark_constant(false);
        for (uint32_t c = 0; c < n; ++c) {
            float *p = out.ch(c);
            if (!p) continue;
            const bool toggle = b.param(MODE).value(c, 0) >= .5f;
            for (uint32_t i = 0; i < b.frames(); ++i)
                p[i] = core.process(c, b.in(0).value(c, i), b.in(1).value(c, i), b.in(2).value(c, i), toggle,
                                    b.param(FADE).value(c, i));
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
} // namespace ab_switch

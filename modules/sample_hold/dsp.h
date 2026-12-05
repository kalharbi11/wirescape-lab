// SPDX-License-Identifier: GPL-3.0-only
// Sample & Hold (A274, proposal 0039 8.1): the descriptor is final (LOGIC-0); this adapts ports to core.h.
#pragma once
#include "wirescape_sdk.h"
#include "core.h"
#include <array>
#include <cstdint>

namespace sample_hold {
enum Param : uint8_t { MODE, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct SampleHold {
    static constexpr ws::Info info{"essentials.sample_hold", "Sample & Hold", 1};
    static constexpr std::array inputs{ws::port("in", "In", WS2_CV_BI, WS2_POLY, 0.f),
                                        ws::port("trigger", "Trigger", WS2_GATE, WS2_POLY, 0.f)};
    static constexpr std::array outputs{ws::port("out", "Out", WS2_CV_BI, WS2_POLY, 0.f)};
    static constexpr std::array params{
        ws::param("mode", "Mode", 0.f, 1.f, 0.f, "", WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE, WS2_LINEAR, 0, 4, 1)};

    SampleHoldCore core;
    void prepare(const ws::Setup &) { core.reset(); }
    void reset() { core.reset(); }
    void process(ws::Block &b) {
        const uint32_t n = std::min<uint32_t>(b.channels() ? b.channels() : 1u, kMaxVoices);
        auto out = b.out(0);
        out.set_channels(n);
        out.mark_constant(false);
        for (uint32_t c = 0; c < n; ++c) {
            float *p = out.ch(c);
            if (!p) continue;
            for (uint32_t i = 0; i < b.frames(); ++i)
                p[i] = core.step(c, b.in(0).value(c, i), b.in(1).value(c, i), b.param(MODE).value(c, i) >= .5f);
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
} // namespace sample_hold

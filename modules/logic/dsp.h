// SPDX-License-Identifier: GPL-3.0-only
// Logic (LOGIC-2, proposal 0039 section 8.1): the descriptor is final (LOGIC-0); this file only
// adapts the ports to core.h.
#pragma once
#include "core.h"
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

    // Per channel, sample by sample. A channel missing from a connected input reads as 0 (the
    // SDK's Channel), so a non-finite input reads as 0 too. The threshold is a per-sample
    // parameter; when it has no data the module's default is used.
    void process(ws::Block &b) {
        const uint32_t n = b.channels() ? b.channels() : 1u;
        for (uint32_t k = 0; k < 4; ++k) {
            b.out(k).set_channels(n);
            b.out(k).mark_constant(false);
        }
        for (uint32_t c = 0; c < n; ++c) {
            const ws::Channel a = b.in(0).ch(c);
            const ws::Channel bb = b.in(1).ch(c);
            const ws::Channel t = b.param(THRESHOLD).ch(c);
            float *out[4] = {b.out(0).ch(c), b.out(1).ch(c), b.out(2).ch(c), b.out(3).ch(c)};
            for (uint32_t i = 0; i < b.frames(); ++i) {
                const float threshold = t.p ? t[i] : kThresholdDefault;
                const Gates g = LogicCore::step(a[i], bb[i], threshold);
                const float values[4] = {g.and_, g.or_, g.xor_, g.not_a};
                for (uint32_t k = 0; k < 4; ++k)
                    if (out[k]) out[k][i] = values[k];
            }
        }
    }

    // Version word only: the parameters are the module's whole state.
    int save_state(ws::Writer w) { return w.u32(1) ? WS2_OK : WS2_CAPACITY; }
    int load_state(ws::Reader r) {
        uint32_t version = 0;
        if (!r.u32(version)) return WS2_INVALID;
        return version == 1 ? WS2_OK : WS2_UNSUPPORTED;
    }
};
} // namespace logic

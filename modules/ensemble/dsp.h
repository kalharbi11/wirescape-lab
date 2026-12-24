// SPDX-License-Identifier: GPL-3.0-only
// essentials.ensemble: bucket-brigade chorus and string ensemble. See DESIGN.md for every source.
// This file is the SDK adapter; the DSP lives in engine.h / bbd.h (no SDK dependency).
#pragma once
#include "wirescape_sdk.h"
#include "engine.h"
#include <array>

namespace ensemble {
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;
constexpr uint32_t kStep = WS2_STEPPED | WS2_MODULATABLE | WS2_AUTOMATABLE;

struct Ensemble {
    static constexpr ws::Info info{"essentials.ensemble", "Ensemble", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo")};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo")};
    // IDs, order and legacy indices are permanent once on main. kRange (engine.h) holds the same numbers.
    static constexpr std::array params{
        ws::param("mode", "Mode", 0.f, 4.f, 3.f, "", kStep, WS2_LINEAR, 0, 4, 1),
        ws::param("depth", "Depth", 0.f, 1.f, .5f, "", kMod, WS2_LINEAR, 1),
        ws::param("speed", "Speed", .1f, 6.f, 1.f, "x", kMod, WS2_LOG, 2),
        ws::param("shimmer", "Shimmer", 0.f, 1.f, .35f, "", kMod, WS2_LINEAR, 3),
        ws::param("drift", "Drift", 0.f, 1.f, .3f, "", kMod, WS2_LINEAR, 4),
        ws::param("size", "Size", .5f, 4.f, 1.f, "x", kMod, WS2_LOG, 5),
        ws::param("warmth", "Warmth", 0.f, 1.f, .4f, "", kMod, WS2_LINEAR, 6),
        ws::param("bloom", "Bloom", 0.f, 1.f, 0.f, "", kMod, WS2_LINEAR, 7),
        ws::param("width", "Width", 0.f, 2.f, 1.f, "", kMod, WS2_LINEAR, 8),
        ws::param("mix", "Mix", 0.f, 1.f, .5f, "", kMod, WS2_LINEAR, 9)};
    static_assert(params.size() == P_COUNT);

    static ws2_memory memory_requirements(const ws2_config &) {
        ws2_memory m{};
        m.struct_size = sizeof(m);
        m.alignment = 32;
        m.large_bytes = kMemory * sizeof(float) + 64;
        return m;
    }
    bool prepare(const ws::Setup &s) {
        auto *cells = static_cast<float *>(s.alloc(kMemory * sizeof(float), 32, WS2_LARGE));
        if (!cells) return false;
        engine_.prepare(s.sample_rate(), cells, uint32_t(s.config.seed ^ (s.config.seed >> 32)));
        return true;
    }
    void reset() { engine_.reset(); }

    void process(ws::Block &b) {
        auto lout = b.out(0), rout = b.out(1);
        lout.set_channels(1);
        rout.set_channels(1);
        lout.mark_constant(false);
        rout.mark_constant(false);
        float *dl = lout.ch(0), *dr = rout.ch(0);
        const bool stereo = b.in(1).connected();
        uint32_t varying[P_COUNT];
        int nvary = 0;
        for (int p = 0; p < P_COUNT; ++p) {
            const auto sig = b.param(uint32_t(p));
            engine_.set_target(p, sig.value(0, 0));
            if (!sig.constant()) varying[nvary++] = uint32_t(p);
        }
        for (uint32_t i = 0; i < b.frames(); ++i) {
            for (int k = 0; k < nvary; ++k) engine_.set_target(int(varying[k]), b.param(varying[k]).value(0, i));
            const float xl = b.in(0).value(0, i);
            const float xr = stereo ? b.in(1).value(0, i) : xl;
            float yl, yr;
            engine_.frame(xl, xr, yl, yr);
            if (dl) dl[i] = yl;
            if (dr) dr[i] = yr;
        }
    }

private:
    Engine engine_;
};
} // namespace ensemble

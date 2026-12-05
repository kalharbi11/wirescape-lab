// SPDX-License-Identifier: GPL-3.0-only
// Scaffold (MIX-0, A260, proposal 0038): the descriptor is final, the DSP is a stub.
#pragma once
#include "wirescape_sdk.h"
#include <array>
#include <cstdint>

namespace eq {
enum Param : uint8_t { LOW_FREQ, LOW_GAIN, MID_FREQ, MID_GAIN, MID_Q, HIGH_FREQ, HIGH_GAIN, OUTPUT, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct Eq {
    static constexpr ws::Info info{"essentials.eq", "EQ", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo")};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo")};
    static constexpr std::array params{
        ws::param("low_freq", "Low Freq", 20.f, 1000.f, 100.f, "Hz", kMod, WS2_LOG, 0),
        ws::param("low_gain", "Low Gain", -18.f, 18.f, 0.f, "dB", kMod, WS2_LINEAR, 1),
        ws::param("mid_freq", "Mid Freq", 100.f, 10000.f, 1000.f, "Hz", kMod, WS2_LOG, 2),
        ws::param("mid_gain", "Mid Gain", -18.f, 18.f, 0.f, "dB", kMod, WS2_LINEAR, 3),
        ws::param("mid_q", "Mid Q", 0.3f, 8.f, 0.7f, "", kMod, WS2_LOG, 4),
        ws::param("high_freq", "High Freq", 1000.f, 20000.f, 8000.f, "Hz", kMod, WS2_LOG, 5),
        ws::param("high_gain", "High Gain", -18.f, 18.f, 0.f, "dB", kMod, WS2_LINEAR, 6),
        ws::param("output", "Output", -24.f, 24.f, 0.f, "dB", kMod, WS2_LINEAR, 7)};

    void prepare(const ws::Setup &) {}
    void reset() {}
    // Stub: bus outputs equal the inputs (an unpatched right reads left); CV and gate outputs are 0.
    void process(ws::Block &b) {
        auto lout = b.out(0), rout = b.out(1);
        lout.set_channels(1);
        rout.set_channels(1);
        lout.mark_constant(false);
        rout.mark_constant(false);
        const bool right_connected = b.in(1).connected();
        for (uint32_t i = 0; i < b.frames(); ++i) {
            const float l = b.in(0).value(0, i);
            lout.ch(0)[i] = l;
            rout.ch(0)[i] = right_connected ? b.in(1).value(0, i) : l;
        }
    }
};
} // namespace eq

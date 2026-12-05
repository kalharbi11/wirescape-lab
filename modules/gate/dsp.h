// SPDX-License-Identifier: GPL-3.0-only
// Scaffold (MIX-0, A260, proposal 0038): the descriptor is final, the DSP is a stub.
#pragma once
#include "wirescape_sdk.h"
#include <array>
#include <cstdint>

namespace gate {
enum Param : uint8_t { THRESHOLD, RANGE, ATTACK, HOLD, RELEASE, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct Gate {
    static constexpr ws::Info info{"essentials.gate", "Gate", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("sidechain", "Sidechain", WS2_AUDIO, WS2_SUM, 0.f, nullptr)};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("gate", "Gate", WS2_GATE, WS2_POLY, 0.f, nullptr)};
    static constexpr std::array params{
        ws::param("threshold", "Threshold", -80.f, 0.f, -50.f, "dB", kMod, WS2_LINEAR, 0),
        ws::param("range", "Range", 0.f, 80.f, 80.f, "dB", kMod, WS2_LINEAR, 1),
        ws::param("attack", "Attack", 0.1f, 50.f, 1.f, "ms", kMod, WS2_LOG, 2),
        ws::param("hold", "Hold", 0.f, 500.f, 20.f, "ms", kMod, WS2_LINEAR, 3),
        ws::param("release", "Release", 5.f, 2000.f, 100.f, "ms", kMod, WS2_LOG, 4)};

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
        auto cv2 = b.out(2);
        cv2.set_channels(1);
        cv2.mark_constant(false);
        for (uint32_t i = 0; i < b.frames(); ++i) cv2.ch(0)[i] = 0.f;
    }
};
} // namespace gate

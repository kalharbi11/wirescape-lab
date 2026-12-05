// SPDX-License-Identifier: GPL-3.0-only
// Scaffold (MIX-0, A260, proposal 0038): the descriptor is final, the DSP is a stub.
#pragma once
#include "wirescape_sdk.h"
#include <array>
#include <cstdint>

namespace envelope_follower {
enum Param : uint8_t { ATTACK, RELEASE, GAIN, THRESHOLD, MODE, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct EnvelopeFollower {
    static constexpr ws::Info info{"essentials.envelope_follower", "Envelope Follower", 1};
    static constexpr std::array inputs{ws::port("in", "In", WS2_AUDIO, WS2_SUM, 0.f, nullptr)};
    static constexpr std::array outputs{ws::port("envelope", "Envelope", WS2_CV_UNI, WS2_POLY, 0.f, nullptr),
                                        ws::port("gate", "Gate", WS2_GATE, WS2_POLY, 0.f, nullptr)};
    static constexpr std::array params{
        ws::param("attack", "Attack", 0.1f, 500.f, 5.f, "ms", kMod, WS2_LOG, 0),
        ws::param("release", "Release", 1.f, 5000.f, 200.f, "ms", kMod, WS2_LOG, 1),
        ws::param("gain", "Gain", -24.f, 24.f, 0.f, "dB", kMod, WS2_LINEAR, 2),
        ws::param("threshold", "Threshold", 0.f, 1.f, 0.1f, "", kMod, WS2_LINEAR, 3),
        ws::param("mode", "Mode", 0.f, 1.f, 0.f, "", WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE, WS2_LINEAR, 4, 4, 1)};

    void prepare(const ws::Setup &) {}
    void reset() {}
    // Stub: bus outputs equal the inputs (an unpatched right reads left); CV and gate outputs are 0.
    void process(ws::Block &b) {
        auto o0 = b.out(0);
        o0.set_channels(1);
        o0.mark_constant(false);
        for (uint32_t i = 0; i < b.frames(); ++i) o0.ch(0)[i] = 0.f;
        auto o1 = b.out(1);
        o1.set_channels(1);
        o1.mark_constant(false);
        for (uint32_t i = 0; i < b.frames(); ++i) o1.ch(0)[i] = 0.f;
    }
};
} // namespace envelope_follower

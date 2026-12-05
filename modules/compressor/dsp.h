// SPDX-License-Identifier: GPL-3.0-only
// Scaffold (MIX-0, A260, proposal 0038): the descriptor is final, the DSP is a stub.
#pragma once
#include "wirescape_sdk.h"
#include <array>
#include <cstdint>

namespace compressor {
enum Param : uint8_t { THRESHOLD, RATIO, ATTACK, RELEASE, KNEE, MAKEUP, MIX, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct Compressor {
    static constexpr ws::Info info{"essentials.compressor", "Compressor", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("sidechain", "Sidechain", WS2_AUDIO, WS2_SUM, 0.f, nullptr)};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("gain_reduction", "Gain Reduction", WS2_CV_UNI, WS2_POLY, 0.f, nullptr)};
    static constexpr std::array params{
        ws::param("threshold", "Threshold", -60.f, 0.f, -18.f, "dB", kMod, WS2_LINEAR, 0),
        ws::param("ratio", "Ratio", 1.f, 20.f, 4.f, "", kMod, WS2_LOG, 1),
        ws::param("attack", "Attack", 0.1f, 100.f, 10.f, "ms", kMod, WS2_LOG, 2),
        ws::param("release", "Release", 10.f, 2000.f, 150.f, "ms", kMod, WS2_LOG, 3),
        ws::param("knee", "Knee", 0.f, 12.f, 6.f, "dB", kMod, WS2_LINEAR, 4),
        ws::param("makeup", "Makeup", 0.f, 24.f, 0.f, "dB", kMod, WS2_LINEAR, 5),
        ws::param("mix", "Mix", 0.f, 1.f, 1.f, "", kMod, WS2_LINEAR, 6)};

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
} // namespace compressor

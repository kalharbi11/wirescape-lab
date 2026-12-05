// SPDX-License-Identifier: GPL-3.0-only
// Scaffold (MIX-0, A260, proposal 0038): the descriptor is final, the DSP is a stub.
#pragma once
#include "wirescape_sdk.h"
#include <array>
#include <cstdint>

namespace stereo_tool {
enum Param : uint8_t { GAIN, BALANCE, WIDTH, MONO, INVERT_LEFT, INVERT_RIGHT, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct StereoTool {
    static constexpr ws::Info info{"essentials.stereo_tool", "Stereo Tool", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo")};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo")};
    static constexpr std::array params{
        ws::param("gain", "Gain", -24.f, 24.f, 0.f, "dB", kMod, WS2_LINEAR, 0),
        ws::param("balance", "Balance", -1.f, 1.f, 0.f, "", kMod, WS2_LINEAR, 1),
        ws::param("width", "Width", 0.f, 2.f, 1.f, "", kMod, WS2_LINEAR, 2),
        ws::param("mono", "Mono", 0.f, 1.f, 0.f, "", WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE, WS2_LINEAR, 3, 4, 1),
        ws::param("invert_left", "Invert L", 0.f, 1.f, 0.f, "", WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE, WS2_LINEAR, 4, 4, 1),
        ws::param("invert_right", "Invert R", 0.f, 1.f, 0.f, "", WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE, WS2_LINEAR, 5, 4, 1)};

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
} // namespace stereo_tool

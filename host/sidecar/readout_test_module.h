// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Test-only module for the null-audio readout test (0029 J3). The sidecar registers it only
// with `--test-readout-module` (requires `--null-audio`); product runs never see it. The SDK
// witness is step_sequencer (J4).
#include "wirescape_sdk.h"
#include <array>
#include <limits>

namespace wirescape::sidecar::test {
struct ReadoutModule {
    static constexpr ws::Info info{"test.readouts", "Readout test", 1};
    static constexpr std::array<ws2_port, 0> inputs{};
    static constexpr std::array outputs{ws::port("audio", "Audio", WS2_AUDIO)};
    static constexpr std::array<ws2_param, 0> params{};
    // level: a known constant; blocks: counts rendered blocks; broken: always non-finite.
    static constexpr std::array readouts{ws::readout("level", "Level", 0, 1),
                                         ws::readout("blocks", "Blocks", 0, 1e9f, "", 2, 0),
                                         ws::readout("broken", "Broken", 0, 1)};
    float blocks = 0;
    void prepare(const ws::Setup &) {}
    void reset() {}
    void process(ws::Block &b) {
        b.out(0).set_channels(1);
        b.out(0).mark_constant(true);
        b.out(0).ch(0)[0] = 0;
        auto r = b.readouts();
        r.set(0, 0.25f);
        r.set(1, ++blocks);
        r.set(2, std::numeric_limits<float>::quiet_NaN());
    }
};
inline const ws2_descriptor *readout_module() { return ws::Module<ReadoutModule>::descriptor(); }
} // namespace wirescape::sidecar::test

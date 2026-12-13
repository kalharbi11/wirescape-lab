// SPDX-License-Identifier: GPL-3.0-only
// ports.random_sampler: random gates (T1-T3), random voltages (X1-X3, Y) and Déjà vu loops from
// the pinned upstream generators (DESIGN.md "Origin and licence"). The core runs at 32 kHz in
// 5-frame blocks; host frames map to core frames with integer counters, inputs are read at the
// host frame at or before each core frame and outputs are held (zero-order hold).
#pragma once
#include "core.h"
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace random_sampler {
enum Param : uint32_t {
    RATE, T_BIAS, T_JITTER, DEJA_VU, LENGTH, X_SPREAD, X_BIAS, X_STEPS, T_DEJA_VU, X_DEJA_VU,
    T_MODEL, T_RANGE, X_MODE, X_RANGE, X_SCALE, EXTERNAL, PW_MEAN, PW_RANDOM, Y_SPREAD, Y_BIAS,
    Y_STEPS, Y_DIVIDER, Y_RANGE, COUNT
};
enum Input : uint32_t { IN_T_CLOCK, IN_XY_CLOCK, IN_RESET, IN_X_EXT };
enum Output : uint32_t { OUT_T1, OUT_T2, OUT_T3, OUT_X1, OUT_X2, OUT_X3, OUT_Y, OUTPUTS };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;
constexpr uint32_t kStep = WS2_STEPPED | kMod; // no stepped parameter here re-lays memory
constexpr uint32_t kRing = 4;                  // core blocks kept for the output hold

// Per-instance generator seed, mixed from ws2_config.seed (the firmware uses 1).
inline uint32_t rng_seed(uint64_t seed) {
    return static_cast<uint32_t>(seed ^ (seed >> 32) ^ 0x9e3779b9u);
}
// Unit scaling of the firmware's volts: DacCode clamps to +-5 V; X is 1 V/oct = 1.0, Y is V / 5.
inline float clamp_volts(float v) { return std::clamp(v, -5.f, 5.f); }
inline float pitch_of(float volts) { return clamp_volts(volts); }
inline float cv_of(float volts) { return clamp_volts(volts) / 5.f; }

struct RandomSampler {
    static constexpr ws::Info info{"ports.random_sampler", "Random Sampler", 1};
    static constexpr std::array inputs{ws::port("t_clock", "T Clock", WS2_GATE, WS2_FIRST),
                                       ws::port("xy_clock", "X Clock", WS2_GATE, WS2_FIRST),
                                       ws::port("reset", "Reset", WS2_TRIGGER, WS2_FIRST),
                                       ws::port("x_ext", "X Ext", WS2_PITCH, WS2_FIRST)};
    static constexpr std::array outputs{ws::port("t1", "T1", WS2_GATE),  ws::port("t2", "T2", WS2_GATE),
                                        ws::port("t3", "T3", WS2_GATE),  ws::port("x1", "X1", WS2_PITCH),
                                        ws::port("x2", "X2", WS2_PITCH), ws::port("x3", "X3", WS2_PITCH),
                                        ws::port("y", "Y", WS2_CV_BI)};
    static constexpr std::array params{
        ws::param("rate", "Rate", -60, 60, 0, "st", kMod, WS2_LINEAR, RATE),
        ws::param("t_bias", "T Bias", 0, 1, .5f, "", kMod, WS2_LINEAR, T_BIAS),
        ws::param("t_jitter", "T Jitter", 0, 1, 0, "", kMod, WS2_LINEAR, T_JITTER),
        ws::param("deja_vu", "Deja Vu", 0, 1, 0, "", kMod, WS2_LINEAR, DEJA_VU),
        ws::param("length", "Length", 0, 1, .5f, "", kMod, WS2_LINEAR, LENGTH),
        ws::param("x_spread", "X Spread", 0, 1, .5f, "", kMod, WS2_LINEAR, X_SPREAD),
        ws::param("x_bias", "X Bias", 0, 1, .5f, "", kMod, WS2_LINEAR, X_BIAS),
        ws::param("x_steps", "X Steps", 0, 1, .5f, "", kMod, WS2_LINEAR, X_STEPS),
        ws::param("t_deja_vu", "T Deja Vu", 0, 2, 0, "", kStep, WS2_LINEAR, T_DEJA_VU, 4, 1),
        ws::param("x_deja_vu", "X Deja Vu", 0, 2, 0, "", kStep, WS2_LINEAR, X_DEJA_VU, 4, 1),
        ws::param("t_model", "T Model", 0, 5, 0, "", kStep, WS2_LINEAR, T_MODEL, 4, 1),
        ws::param("t_range", "T Range", 0, 2, 1, "", kStep, WS2_LINEAR, T_RANGE, 4, 1),
        ws::param("x_mode", "X Mode", 0, 2, 0, "", kStep, WS2_LINEAR, X_MODE, 4, 1),
        ws::param("x_range", "X Range", 0, 2, 2, "", kStep, WS2_LINEAR, X_RANGE, 4, 1),
        ws::param("x_scale", "X Scale", 0, 5, 0, "", kStep, WS2_LINEAR, X_SCALE, 4, 1),
        ws::param("external", "External", 0, 1, 0, "", kStep, WS2_LINEAR, EXTERNAL, 4, 1),
        ws::param("pw_mean", "Gate Length", 0, 1, .5f, "", kMod, WS2_LINEAR, PW_MEAN),
        ws::param("pw_random", "Gate Random", 0, 1, 0, "", kMod, WS2_LINEAR, PW_RANDOM),
        ws::param("y_spread", "Y Spread", 0, 1, .5f, "", kMod, WS2_LINEAR, Y_SPREAD),
        ws::param("y_bias", "Y Bias", 0, 1, .5f, "", kMod, WS2_LINEAR, Y_BIAS),
        ws::param("y_steps", "Y Steps", 0, 1, 0, "", kMod, WS2_LINEAR, Y_STEPS),
        ws::param("y_divider", "Y Divider", 0, 1, .5f, "", kMod, WS2_LINEAR, Y_DIVIDER),
        ws::param("y_range", "Y Range", 0, 2, 2, "", kStep, WS2_LINEAR, Y_RANGE, 4, 1)};

    Core core;
    uint64_t seed = 1;
    uint64_t host_rate = kCoreRate; // integral host rate in Hz
    // Integer frame counters: core frame k reads its inputs at host frame floor(k * R / 32000);
    // host frame n outputs core frame floor(n * 32000 / R) - kBlock (one block of FIFO latency).
    uint64_t host_frames = 0, core_frames = 0;
    uint32_t fill = 0;
    Controls controls{};
    uint8_t t_flags[kBlock]{}, xy_flags[kBlock]{};
    uint8_t t_prev = 0, xy_prev = 0;
    BlockOut ring[kRing]{};
    // Host-rate edge tracking: a rising edge between two core frames still reaches the core.
    ws::Schmitt t_in{}, xy_in{}, reset_in{};
    bool t_high = false, xy_high = false, reset_high = false;
    bool t_rise = false, xy_rise = false, reset_pending = false;

    bool prepare(const ws::Setup &setup) {
        const double rate = setup.sample_rate();
        if (!std::isfinite(rate) || rate < 8000. || rate > 192000.) return false;
        host_rate = static_cast<uint64_t>(std::llround(rate));
        seed = setup.config.seed;
        reset();
        return true;
    }
    void reset() {
        core.init(rng_seed(seed));
        host_frames = core_frames = 0;
        fill = 0;
        controls = Controls{};
        std::fill_n(t_flags, kBlock, uint8_t(0));
        std::fill_n(xy_flags, kBlock, uint8_t(0));
        t_prev = xy_prev = 0;
        for (auto &block : ring) block = BlockOut{};
        t_in.reset();
        xy_in.reset();
        reset_in.reset();
        t_high = xy_high = reset_high = false;
        t_rise = xy_rise = reset_pending = false;
    }
    // CV outputs lag their inputs by one core block; gates by a further kGateDelay core frames.
    uint32_t latency_frames() const {
        return static_cast<uint32_t>((uint64_t(kBlock) * host_rate + kCoreRate / 2) / kCoreRate);
    }
    static int32_t step_of(float v) { return std::isfinite(v) ? static_cast<int32_t>(std::lround(v)) : 0; }
    void capture(ws::Block &b, uint32_t i) {
        auto p = [&](uint32_t slot) { return b.param(slot).value(0, i); };
        controls.rate = p(RATE);
        controls.t_bias = p(T_BIAS);
        controls.t_jitter = p(T_JITTER);
        controls.deja_vu = p(DEJA_VU);
        controls.length = p(LENGTH);
        controls.x_spread = p(X_SPREAD);
        controls.x_bias = p(X_BIAS);
        controls.x_steps = p(X_STEPS);
        controls.t_deja_vu = step_of(p(T_DEJA_VU));
        controls.x_deja_vu = step_of(p(X_DEJA_VU));
        controls.t_model = step_of(p(T_MODEL));
        controls.t_range = step_of(p(T_RANGE));
        controls.x_mode = step_of(p(X_MODE));
        controls.x_range = step_of(p(X_RANGE));
        controls.x_scale = step_of(p(X_SCALE));
        controls.external = step_of(p(EXTERNAL));
        controls.pw_mean = p(PW_MEAN);
        controls.pw_random = p(PW_RANDOM);
        controls.y_spread = p(Y_SPREAD);
        controls.y_bias = p(Y_BIAS);
        controls.y_steps = p(Y_STEPS);
        controls.y_divider = p(Y_DIVIDER);
        controls.y_range = step_of(p(Y_RANGE));
        controls.x_ext = b.in(IN_X_EXT).value(0, i);
        controls.t_patched = b.in(IN_T_CLOCK).connected();
        controls.xy_patched = b.in(IN_XY_CLOCK).connected();
        controls.reset = reset_pending;
        reset_pending = false;
    }
    // One core frame's inputs, read at host frame i; runs the core when the block is full.
    void core_tick(ws::Block &b, uint32_t i) {
        if (fill == 0) capture(b, i);
        t_prev = t_flags[fill] = gate_flags(t_prev, t_high || t_rise);
        xy_prev = xy_flags[fill] = gate_flags(xy_prev, xy_high || xy_rise);
        t_rise = xy_rise = false;
        if (++fill == kBlock) {
            core.run(controls, t_flags, xy_flags, ring[(core_frames / kBlock) % kRing]);
            fill = 0;
        }
        ++core_frames;
    }
    void process(ws::Block &b) {
        for (uint32_t o = 0; o < OUTPUTS; ++o) {
            b.out(o).set_channels(1);
            b.out(o).mark_constant(false);
        }
        float *out[OUTPUTS];
        for (uint32_t o = 0; o < OUTPUTS; ++o) out[o] = b.out(o).ch(0);
        for (uint32_t i = 0; i < b.frames(); ++i) {
            const bool t = t_in.process(b.in(IN_T_CLOCK).value(0, i));
            const bool xy = xy_in.process(b.in(IN_XY_CLOCK).value(0, i));
            const bool r = reset_in.process(b.in(IN_RESET).value(0, i));
            t_rise |= t && !t_high;
            xy_rise |= xy && !xy_high;
            reset_pending |= r && !reset_high;
            t_high = t;
            xy_high = xy;
            reset_high = r;
            while (core_frames * host_rate / kCoreRate <= host_frames) core_tick(b, i);
            const uint64_t now = host_frames * kCoreRate / host_rate;
            if (now < kBlock) {
                for (uint32_t o = 0; o < OUTPUTS; ++o) out[o][i] = 0.f;
            } else {
                const uint64_t k = now - kBlock;
                const BlockOut &block = ring[(k / kBlock) % kRing];
                const uint32_t f = static_cast<uint32_t>(k % kBlock);
                out[OUT_T1][i] = block.gate[f][0] ? 1.f : 0.f;
                out[OUT_T2][i] = block.gate[f][1] ? 1.f : 0.f;
                out[OUT_T3][i] = block.gate[f][2] ? 1.f : 0.f;
                out[OUT_X1][i] = pitch_of(block.cv[f][0]);
                out[OUT_X2][i] = pitch_of(block.cv[f][1]);
                out[OUT_X3][i] = pitch_of(block.cv[f][2]);
                out[OUT_Y][i] = cv_of(block.cv[f][3]);
            }
            ++host_frames;
        }
    }
    // State v1: a version word. Loading resets the generators (a locked loop is not saved).
    int save_state(ws::Writer writer) { return writer.u32(1) ? WS2_OK : WS2_CAPACITY; }
    int load_state(ws::Reader reader) {
        uint32_t version;
        if (!reader.u32(version)) return WS2_INVALID;
        if (version != 1) return WS2_UNSUPPORTED;
        reset();
        return WS2_OK;
    }
};
} // namespace random_sampler

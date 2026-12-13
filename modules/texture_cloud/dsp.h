// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "core.h"
#include "resampler.h"
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace texture_cloud {
enum Param : uint32_t { MODE, POSITION, SIZE, PITCH, DENSITY, TEXTURE, MIX, SPREAD, FEEDBACK, REVERB, FREEZE, QUALITY, COUNT };
enum Input : uint32_t { IN_LEFT, IN_RIGHT, IN_FREEZE, IN_TRIGGER };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;
constexpr double kCoreRate = 32000.;
constexpr float kGateHigh = .5f;

// The int16 codec boundary: x32768, rounded, clipped; NaN reads as silence. The oracle uses the same.
inline int16_t to_short(float x) {
    float s = x * 32768.f;
    if (!(s == s)) s = 0.f;
    return static_cast<int16_t>(std::clamp(std::floor(s + .5f), -32768.f, 32767.f));
}
inline float to_float(int16_t x) { return static_cast<float>(x) / 32768.f; }
// Per-instance register, mixed from ws2_config.seed as Macro Oscillator does for its voice 0.
inline uint32_t rng_seed(uint64_t seed) {
    return static_cast<uint32_t>(seed ^ (seed >> 32) ^ 0x9e3779b9u);
}

struct TextureCloud {
    static constexpr ws::Info info{"ports.texture_cloud", "Texture Cloud", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0, "stereo"),
                                       ws::port("freeze", "Freeze", WS2_GATE, WS2_FIRST),
                                       ws::port("trigger", "Trigger", WS2_GATE, WS2_FIRST)};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0, "stereo")};
    static constexpr std::array params{
        ws::param("mode", "Mode", 0, kModeCount - 1, 0, "", WS2_STEPPED | kMod, WS2_LINEAR, MODE, 4, 1),
        ws::param("position", "Position", 0, 1, .5f, "", kMod, WS2_LINEAR, POSITION),
        ws::param("size", "Size", 0, 1, .5f, "", kMod, WS2_LINEAR, SIZE),
        ws::param("pitch", "Pitch", -24, 24, 0, "st", kMod, WS2_LINEAR, PITCH),
        ws::param("density", "Density", 0, 1, .7f, "", kMod, WS2_LINEAR, DENSITY),
        ws::param("texture", "Texture", 0, 1, .5f, "", kMod, WS2_LINEAR, TEXTURE),
        ws::param("mix", "Mix", 0, 1, .5f, "", kMod, WS2_LINEAR, MIX),
        ws::param("spread", "Spread", 0, 1, .5f, "", kMod, WS2_LINEAR, SPREAD),
        ws::param("feedback", "Feedback", 0, 1, 0, "", kMod, WS2_LINEAR, FEEDBACK),
        ws::param("reverb", "Reverb", 0, 1, .3f, "", kMod, WS2_LINEAR, REVERB),
        ws::param("freeze", "Freeze", 0, 1, 0, "", WS2_STEPPED | kMod, WS2_LINEAR, FREEZE, 4, 1),
        ws::param("quality", "Quality", 0, 3, 0, "", WS2_STEPPED | WS2_AUTOMATABLE, WS2_LINEAR, QUALITY, 4, 1)};

    Core core;
    uint32_t rng = 1;
    uint64_t seed = 1;
    // 32-frame FIFO around the core: input fills `in`, output drains the previous block's `out`.
    Frame16 in[kBlock]{}, out[kBlock]{};
    uint32_t fill = 0;
    Controls controls{};
    bool trigger_high = false, trigger_latched = false;
    // Host <-> 32 kHz conversion; both disabled (bypass) when the host runs at 32 kHz.
    RateConverter down{}, up{};
    RateConverter::State down_state{}, up_state{};
    uint64_t host_frames = 0, core_frames = 0;
    double host_rate = kCoreRate;

    static bool bypass(double rate) { return rate == kCoreRate; }
    static ws2_memory memory_requirements(const ws2_config &c) {
        ws2_memory m{};
        m.struct_size = sizeof(m);
        m.alignment = 32;
        m.large_bytes = kLargeBytes + kSmallBytes + kReverbBytes + kPreDelayBytes + 4 * 32;
        if (!bypass(c.sample_rate)) {
            m.large_bytes += RateConverter::table_bytes(c.sample_rate, kCoreRate)
                + RateConverter::table_bytes(kCoreRate, c.sample_rate)
                + RateConverter::ring_bytes(c.sample_rate, kCoreRate)
                + RateConverter::ring_bytes(kCoreRate, c.sample_rate) + 4 * 32;
        }
        return m;
    }
    bool prepare(const ws::Setup &setup) {
        const double rate = setup.sample_rate();
        if (!std::isfinite(rate) || rate < 8000. || rate > 192000.) return false;
        // A re-prepare must not keep memory owned by a previous host arena.
        down = RateConverter{};
        up = RateConverter{};
        down_state = RateConverter::State{};
        up_state = RateConverter::State{};
        host_rate = rate;
        seed = setup.config.seed;
        auto *large = static_cast<uint8_t *>(setup.alloc(kLargeBytes, 32, WS2_LARGE));
        auto *small = static_cast<uint8_t *>(setup.alloc(kSmallBytes, 32, WS2_LARGE));
        auto *reverb = static_cast<uint16_t *>(setup.alloc(kReverbBytes, 32, WS2_LARGE));
        auto *predelay = static_cast<FrameF *>(setup.alloc(kPreDelayBytes, 32, WS2_LARGE));
        if (!large || !small || !reverb || !predelay) return false;
        core.attach(large, small, reverb, predelay);
        if (!bypass(rate)) {
            auto *down_table = static_cast<float *>(setup.alloc(RateConverter::table_bytes(rate, kCoreRate), 32, WS2_LARGE));
            auto *up_table = static_cast<float *>(setup.alloc(RateConverter::table_bytes(kCoreRate, rate), 32, WS2_LARGE));
            down_state.history = static_cast<RateConverter::Frame *>(
                setup.alloc(RateConverter::ring_bytes(rate, kCoreRate), 32, WS2_LARGE));
            up_state.history = static_cast<RateConverter::Frame *>(
                setup.alloc(RateConverter::ring_bytes(kCoreRate, rate), 32, WS2_LARGE));
            if (!down_table || !up_table || !down_state.history || !up_state.history) return false;
            down.prepare(down_table, rate, kCoreRate);
            up.prepare(up_table, kCoreRate, rate);
        }
        return true;
    }
    void reset() {
        if (!core.attached()) return; // not prepared
        rng = rng_seed(seed);
        core.rebuild(rng);
        std::fill_n(in, kBlock, Frame16{});
        std::fill_n(out, kBlock, Frame16{});
        fill = 0;
        controls = Controls{};
        trigger_high = trigger_latched = false;
        down.reset(down_state);
        up.reset(up_state);
        host_frames = core_frames = 0;
    }
    // Input converter + output converter + FIFO, in host frames.
    uint32_t latency_frames() const {
        if (!down.enabled()) return kBlock;
        const double frames = down.delay_input() + (up.delay_input() + kBlock) * host_rate / kCoreRate;
        return static_cast<uint32_t>(std::lround(frames));
    }
    void capture(ws::Block &b, uint32_t i) {
        auto p = [&](uint32_t slot) { return b.param(slot).value(0, i); };
        controls.mode = static_cast<int32_t>(std::lround(std::clamp(p(MODE), 0.f, float(kModeCount - 1))));
        controls.quality = static_cast<int32_t>(std::lround(std::clamp(p(QUALITY), 0.f, 3.f)));
        controls.position = p(POSITION);
        controls.size = p(SIZE);
        controls.pitch = p(PITCH);
        controls.density = p(DENSITY);
        controls.texture = p(TEXTURE);
        controls.mix = p(MIX);
        controls.spread = p(SPREAD);
        controls.feedback = p(FEEDBACK);
        controls.reverb = p(REVERB);
        controls.freeze = p(FREEZE) >= kGateHigh || b.in(IN_FREEZE).value(0, i) >= kGateHigh;
        controls.trigger = trigger_latched; // one core block per rising edge
        trigger_latched = false;
        controls.gate = trigger_high;       // the level; spectral glitch reads it
    }
    // One 32 kHz frame through the FIFO; runs the core when the FIFO fills.
    RateConverter::Frame core_tick(ws::Block &b, uint32_t i, RateConverter::Frame x) {
        if (fill == 0) capture(b, i);
        in[fill].l = to_short(x.l);
        in[fill].r = to_short(x.r);
        const RateConverter::Frame y{to_float(out[fill].l), to_float(out[fill].r)};
        if (++fill == kBlock) {
            core.run(rng, controls, in, out);
            fill = 0;
        }
        return y;
    }
    void process(ws::Block &b) {
        auto left = b.out(0), right = b.out(1);
        left.set_channels(1);
        right.set_channels(1);
        left.mark_constant(false);
        right.mark_constant(false);
        const bool right_connected = b.in(IN_RIGHT).connected();
        const double core_per_host = kCoreRate / host_rate, host_per_core = host_rate / kCoreRate;
        for (uint32_t i = 0; i < b.frames(); ++i) {
            const bool high = b.in(IN_TRIGGER).value(0, i) >= kGateHigh;
            if (high && !trigger_high) trigger_latched = true;
            trigger_high = high;
            const float l = b.in(IN_LEFT).value(0, i);
            const RateConverter::Frame x{l, right_connected ? b.in(IN_RIGHT).value(0, i) : l};
            RateConverter::Frame y{};
            if (!down.enabled()) {
                y = core_tick(b, i, x);
            } else {
                down.push(down_state, x);
                const double now = double(host_frames) * core_per_host;
                while (double(core_frames) <= now + RateConverter::kEpsilon) {
                    const auto core_in = down.at(down_state, double(core_frames) * host_per_core);
                    up.push(up_state, core_tick(b, i, core_in));
                    ++core_frames;
                }
                y = up.at(up_state, now);
                ++host_frames;
            }
            left.ch(0)[i] = y.l;
            right.ch(0)[i] = y.r;
        }
    }
    int save_state(ws::Writer writer) { return writer.u32(1) ? WS2_OK : WS2_CAPACITY; }
    int load_state(ws::Reader reader) {
        uint32_t version;
        if (!reader.u32(version)) return WS2_INVALID;
        if (version != 1) return WS2_UNSUPPORTED;
        reset();
        return WS2_OK;
    }
};
} // namespace texture_cloud

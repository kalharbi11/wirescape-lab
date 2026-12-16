// SPDX-License-Identifier: GPL-3.0-only
// essentials.tape: tape that gets pulled back and catches up. The sound lives in engine.h; sources in DESIGN.md.
// This file is the SDK adapter.
#pragma once
#include "wirescape_sdk.h"
#include "engine.h"
#include <array>
#include <cmath>

namespace tape {
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;
constexpr uint32_t kStep = WS2_STEPPED | WS2_MODULATABLE | WS2_AUTOMATABLE;

struct Tape {
    static constexpr ws::Info info{"essentials.tape", "Tape", 1};
    enum In : uint32_t { IN_LEFT, IN_RIGHT, IN_PULL, IN_CLOCK };
    enum Out : uint32_t { OUT_LEFT, OUT_RIGHT, OUT_PULLED, OUT_SPEED };
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("pull", "Pull", WS2_GATE, WS2_FIRST),
                                       ws::port("clock", "Clock", WS2_TRIGGER, WS2_FIRST)};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("pulled", "Pulled", WS2_GATE, WS2_POLY),
                                        ws::port("speed", "Speed", WS2_CV_BI, WS2_POLY)};
    // IDs, order and legacy indices are permanent once on main.
    static constexpr std::array params{
        ws::param("often", "How Often", 0.f, 60.f, 8.f, "/min", kMod, WS2_EXP, P_OFTEN, 3.f),
        ws::param("pull", "Pull", .03f, 4.f, .5f, "s", kMod, WS2_LOG, P_PULL),
        ws::param("motion", "Motion", 0.f, 1.f, .5f, "", kMod, WS2_LINEAR, P_MOTION),
        ws::param("weight", "Weight", 0.f, 1.f, .4f, "", kMod, WS2_LINEAR, P_WEIGHT),
        ws::param("catch_up", "Catch Up", 0.f, 1.f, .5f, "", kMod, WS2_LINEAR, P_CATCH),
        ws::param("tuning", "Tuning", 0.f, 2.f, 0.f, "", kStep, WS2_LINEAR, P_TUNING, 4, 1),
        ws::param("snag", "Snag", 0.f, 1.f, .15f, "", kMod, WS2_LINEAR, P_SNAG),
        ws::param("vary", "Vary", 0.f, 1.f, .5f, "", kMod, WS2_LINEAR, P_VARY),
        ws::param("react", "React", -1.f, 1.f, .5f, "", kMod, WS2_LINEAR, P_REACT),
        ws::param("hold", "Hold", 0.f, 1.f, 0.f, "", kStep, WS2_LINEAR, P_HOLD, 4, 1),
        ws::param("drive", "Drive", 0.f, 24.f, 4.f, "dB", kMod, WS2_LINEAR, P_DRIVE),
        ws::param("age", "Age", 0.f, 1.f, .25f, "", kMod, WS2_LINEAR, P_AGE),
        ws::param("wear", "Wear", 0.f, 1.f, .2f, "", kMod, WS2_LINEAR, P_WEAR),
        ws::param("wow", "Wow", 0.f, 1.f, .3f, "", kMod, WS2_LINEAR, P_WOW),
        ws::param("flutter", "Flutter", 0.f, 1.f, .2f, "", kMod, WS2_LINEAR, P_FLUTTER),
        ws::param("time", "Echo Time", .04f, 4.f, .6f, "s", kMod, WS2_LOG, P_TIME),
        ws::param("repeats", "Repeats", 0.f, 1.1f, .4f, "", kMod, WS2_LINEAR, P_REPEATS),
        ws::param("smear", "Smear", 0.f, 1.f, .4f, "", kMod, WS2_LINEAR, P_SMEAR),
        ws::param("echo", "Echo", 0.f, 1.f, .3f, "", kMod, WS2_LINEAR, P_ECHO),
        ws::param("spread", "Spread", 0.f, 1.f, .5f, "", kMod, WS2_LINEAR, P_SPREAD),
        ws::param("output", "Output", -24.f, 12.f, 0.f, "dB", kMod, WS2_LINEAR, P_OUTPUT),
        ws::param("mix", "Mix", 0.f, 1.f, 1.f, "", kMod, WS2_LINEAR, P_MIX)};
    static_assert(params.size() == P_COUNT);
    static constexpr std::array readouts{ws::readout("behind", "Behind", 0.f, 8.2f, "s", 0, 2),
                                         ws::readout("tape_speed", "Speed", -2.5f, 2.f, "x", 0, 2),
                                         ws::readout("worn", "Wear", 0.f, 1.f, "", 0, 2),
                                         ws::readout("level", "Level", -60.f, 6.f, "dB", 0, 1),
                                         ws::readout("reel", "Reel", 0.f, 1.f, "", 0, 3)};

    static ws2_memory memory_requirements(const ws2_config &c) {
        ws2_memory m{};
        m.struct_size = sizeof(m);
        m.alignment = 32;
        m.large_bytes = Engine::floats_needed(c.sample_rate) * sizeof(float) + 64;
        return m;
    }
    bool prepare(const ws::Setup &s) {
        auto *memory = static_cast<float *>(s.alloc(Engine::floats_needed(s.sample_rate()) * sizeof(float), 32, WS2_LARGE));
        if (!memory) return false;
        engine_.prepare(s.sample_rate(), memory, uint32_t(s.config.seed ^ (s.config.seed >> 32)));
        fall_ = float(std::exp(-1.0 / (.3 * s.sample_rate())));
        return true; // the SDK calls reset() next
    }
    void reset() {
        engine_.reset();
        peak_ = 0.f;
        readout_phase_ = 0;
    }
    // Settings belong to the host; the tape itself is not saved. Loading starts with blank tape.
    int save_state(ws::Writer w) const { return w.u32(1) ? WS2_OK : WS2_CAPACITY; }
    int load_state(ws::Reader r) {
        uint32_t version = 0;
        if (!r.u32(version)) return WS2_INVALID;
        if (version != 1) return WS2_UNSUPPORTED;
        reset();
        return WS2_OK;
    }

    void process(ws::Block &b) {
        float *dst[4];
        for (uint32_t o = 0; o < 4; ++o) {
            auto out = b.out(o);
            out.set_channels(1);
            out.mark_constant(false);
            dst[o] = out.ch(0);
        }
        const auto left = b.in(IN_LEFT).ch(0), right = b.in(IN_RIGHT).ch(0);
        const auto pull = b.in(IN_PULL).ch(0), clock = b.in(IN_CLOCK).ch(0);
        const bool stereo = b.in(IN_RIGHT).connected(), clocked = b.in(IN_CLOCK).connected();
        for (uint32_t i = 0; i < b.frames(); ++i) {
            // The engine reads its settings every 16 frames, wherever the block starts.
            if (engine_.wants_params())
                for (uint32_t p = 0; p < P_COUNT; ++p) engine_.set_target(int(p), b.param(p).value(0, i));
            const float xl = left[i], xr = stereo ? right[i] : xl;
            float yl, yr;
            engine_.frame(xl, xr, pull[i], clock[i], clocked, yl, yr);
            dst[0][i] = yl;
            dst[1][i] = yr;
            dst[2][i] = engine_.pulled() ? 1.f : 0.f;
            dst[3][i] = clamp(float(engine_.speed()) - 1.f, -1.f, 1.f);
            peak_ = std::max(std::max(std::fabs(yl), std::fabs(yr)), peak_ * fall_);
        }
        if (readout_phase_++ % 4 == 0) {
            auto live = b.readouts();
            live.set(0, float(engine_.behind()));
            live.set(1, float(engine_.speed()));
            live.set(4, engine_.reel());
            live.set(2, engine_.worn());
            live.set(3, std::max(-60.f, std::min(6.f, 20.f * std::log10(peak_ + 1e-6f))));
        }
    }

private:
    Engine engine_;
    float peak_ = 0.f, fall_ = .9999f;
    uint32_t readout_phase_ = 0;
};
} // namespace tape

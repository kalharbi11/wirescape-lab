// SPDX-License-Identifier: GPL-3.0-only
// essentials.ember: tone-shaped stereo character box. Original code; see DESIGN.md for every source.
// This file is the SDK adapter; the DSP lives in engine.h / core.h (no SDK dependency).
#pragma once
#include "wirescape_sdk.h"
#include "engine.h"
#include <array>
#include <cmath>

namespace ember {
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;
constexpr uint32_t kStep = WS2_STEPPED | WS2_MODULATABLE | WS2_AUTOMATABLE;

struct Ember {
    static constexpr ws::Info info{"essentials.ember", "Ember", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo")};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("env", "Envelope", WS2_CV_UNI, WS2_POLY, 0.f, nullptr)};
    // IDs, order and legacy indices are permanent once on main. kRange (engine.h) holds the same numbers.
    static constexpr std::array params{
        ws::param("drive", "Drive", 0.f, 40.f, 8.f, "dB", kMod, WS2_LINEAR, 0),
        ws::param("circuit", "Circuit", 0.f, 7.f, 3.f, "", kStep, WS2_LINEAR, 1, 4, 1),
        ws::param("character", "Character", 0.f, 1.f, .5f, "", kMod, WS2_LINEAR, 2),
        ws::param("emphasis", "Emphasis", -1.f, 1.f, 0.f, "", kMod, WS2_LINEAR, 3),
        ws::param("filter_type", "Filter", 0.f, 5.f, 0.f, "", kStep, WS2_LINEAR, 4, 4, 1),
        ws::param("cutoff", "Cutoff", 20.f, 20000.f, 1200.f, "Hz", kMod, WS2_LOG, 5),
        ws::param("resonance", "Resonance", 0.f, 1.f, .3f, "", kMod, WS2_LINEAR, 6),
        ws::param("low", "Low", -12.f, 12.f, 0.f, "dB", kMod, WS2_LINEAR, 7),
        ws::param("high", "High", -12.f, 12.f, 0.f, "dB", kMod, WS2_LINEAR, 8),
        ws::param("env_attack", "Env Attack", .5f, 200.f, 5.f, "ms", kMod, WS2_LOG, 9),
        ws::param("env_release", "Env Release", 5.f, 2000.f, 150.f, "ms", kMod, WS2_LOG, 10),
        ws::param("env_drive", "Env > Drive", -24.f, 24.f, 0.f, "dB", kMod, WS2_LINEAR, 11),
        ws::param("env_filter", "Env > Filter", -6.f, 6.f, 0.f, "oct", kMod, WS2_LINEAR, 12),
        ws::param("auto_gain", "Auto Gain", 0.f, 1.f, 1.f, "", kMod, WS2_LINEAR, 13),
        ws::param("width", "Width", 0.f, 2.f, 1.f, "", kMod, WS2_LINEAR, 14),
        ws::param("output", "Output", -24.f, 12.f, 0.f, "dB", kMod, WS2_LINEAR, 15),
        ws::param("mix", "Mix", 0.f, 1.f, 1.f, "", kMod, WS2_LINEAR, 16)};
    static constexpr std::array readouts{ws::readout("in_level", "Input", -60.f, 6.f, "dB", 0, 1),
                                         ws::readout("out_level", "Output", -60.f, 6.f, "dB", 0, 1),
                                         ws::readout("envelope", "Envelope", 0.f, 1.f, "", 0, 2)};
    static_assert(params.size() == P_COUNT);

    void prepare(const ws::Setup &s) {
        engine_.prepare(s.sample_rate());
        meter_fall_ = float(std::exp(-1.0 / (.3 * s.sample_rate()))); // 300 ms meter fall
        reset();
    }
    void reset() {
        engine_.reset();
        in_peak_ = out_peak_ = env_ = 0.f;
        readout_phase_ = 0;
    }
    uint32_t latency_frames() const noexcept { return Engine::latency(); }

    void process(ws::Block &b) {
        auto lout = b.out(0), rout = b.out(1), eout = b.out(2);
        lout.set_channels(1);
        rout.set_channels(1);
        eout.set_channels(1);
        lout.mark_constant(false);
        rout.mark_constant(false);
        eout.mark_constant(false);
        float *dl = lout.ch(0), *dr = rout.ch(0), *de = eout.ch(0);
        const bool stereo = b.in(1).connected();
        // Constant parameters are read once per block; per-sample rows every frame.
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
            float yl, yr, e;
            engine_.frame(xl, xr, stereo, yl, yr, e);
            if (dl) dl[i] = yl;
            if (dr) dr[i] = yr;
            if (de) de[i] = e;
            const float ip = std::max(std::fabs(std::isfinite(xl) ? xl : 0.f), std::fabs(std::isfinite(xr) ? xr : 0.f));
            const float op = std::max(std::fabs(yl), std::fabs(yr));
            in_peak_ = std::max(ip, in_peak_ * meter_fall_);
            out_peak_ = std::max(op, out_peak_ * meter_fall_);
            env_ = e;
        }
        if (readout_phase_++ % 4 == 0) {
            auto live = b.readouts();
            live.set(0, to_db(in_peak_));
            live.set(1, to_db(out_peak_));
            live.set(2, env_);
        }
    }

private:
    static float to_db(float v) { return std::max(-60.f, std::min(6.f, 20.f * std::log10(v + 1e-6f))); }
    Engine engine_;
    float in_peak_ = 0.f, out_peak_ = 0.f, env_ = 0.f, meter_fall_ = .9999f;
    uint32_t readout_phase_ = 0;
};
} // namespace ember

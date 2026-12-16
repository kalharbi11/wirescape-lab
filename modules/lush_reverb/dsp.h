// SPDX-License-Identifier: GPL-3.0-only
// essentials.lush_reverb: the SDK adapter. The reverb is in kernel.h (a port, see LICENSE-MIT.txt and DESIGN.md);
// this file turns seventeen controls into the kernel's settings and does the dry/wet mix.
#pragma once
#include "wirescape_sdk.h"
#include "kernel.h"
#include "spaces.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace lush_reverb {
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;
// Order, IDs and meaning are permanent once on main.
enum Param : uint32_t { SPACE, SIZE, DECAY, SMEAR, BLOOM, MOTION, RATE, PREDELAY, LOW_CUT, HIGH_CUT, LOW_DAMP, HIGH_DAMP,
                        DAMP_FREQ, WIDTH, FREEZE, LEVEL, MIX, COUNT };

// The controls as kernel settings. At smear 0, bloom 0, motion 1 and rate 1 a space is its program, unchanged.
inline lush::Settings settings(const float *v) {
    const Space &p = kSpace[std::min(kSpaces - 1, std::max(0, int(v[SPACE] + .5f)))];
    const double smear = v[SMEAR], more = std::max(0., smear), less = 1. + std::min(0., smear);
    const auto toward = [more](double from, double to) { return more > 0. ? from + (to - from) * more : from; };
    lush::Settings s;
    s.input_mix = p.input_mix;
    s.low_cut_on = v[LOW_CUT] > 20.f;
    s.low_cut = v[LOW_CUT];
    s.high_cut_on = v[HIGH_CUT] < 20000.f;
    s.high_cut = v[HIGH_CUT];
    s.late_gain = p.trim;
    s.early_gain = p.trim * p.early;
    s.predelay_ms = v[PREDELAY];
    s.taps_on = p.taps_on;
    s.tap_count = p.tap_count;
    s.tap_length_ms = p.tap_length_ms;
    s.tap_decay = p.tap_decay;
    s.early_stages = toward(p.early_stages, 12.) * less;
    s.early_delay_ms = toward(p.early_delay_ms, 100.);
    s.early_feedback = toward(p.early_feedback, .8);
    s.early_mod_ms = p.early_mod_ms * v[MOTION];
    s.early_rate = p.early_rate * v[RATE];
    s.late_stages = toward(p.late_stages, 8.) * less;
    s.late_delay_ms = toward(p.late_delay_ms, 100.);
    s.late_feedback = toward(p.late_feedback, std::max(.8, p.late_feedback));
    s.late_mod_ms = p.late_mod_ms * v[MOTION];
    s.late_rate = p.late_rate * v[RATE];
    s.line_count = p.line_count;
    s.line_size_ms = v[SIZE];
    s.line_decay_s = v[DECAY];
    s.line_mod_ms = p.line_mod_ms * v[MOTION];
    s.line_rate = p.line_rate * v[RATE];
    s.low_shelf_on = v[LOW_DAMP] < 0.f;
    s.low_gain_db = v[LOW_DAMP];
    s.low_freq = p.low_freq;
    s.high_shelf_on = v[HIGH_DAMP] < 0.f;
    s.high_gain_db = v[HIGH_DAMP];
    s.high_freq = v[DAMP_FREQ];
    s.cross_seed = p.cross_seed;
    s.seed_tap = p.seed_tap;
    s.seed_diffusion = p.seed_diffusion;
    s.seed_delay = p.seed_delay;
    s.seed_post = p.seed_post;
    s.bloom = v[BLOOM];
    s.freeze = v[FREEZE] >= .5f;
    return s;
}

struct LushReverb {
    static constexpr ws::Info info{"essentials.lush_reverb", "Lush Reverb", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo")};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo")};
    static constexpr std::array params{
        ws::param("space", "Space", 0.f, 5.f, 0.f, "", WS2_STEPPED | WS2_AUTOMATABLE, WS2_LINEAR, SPACE, 4, 1),
        ws::param("size", "Size", 20.f, 1000.f, 96.f, "ms", kMod, WS2_LOG, SIZE),
        ws::param("decay", "Decay", .1f, 300.f, 4.8f, "s", kMod, WS2_LOG, DECAY),
        ws::param("smear", "Smear", -1.f, 1.f, 0.f, "", kMod, WS2_LINEAR, SMEAR),
        ws::param("bloom", "Bloom", 0.f, 1.f, 0.f, "", kMod, WS2_LINEAR, BLOOM),
        ws::param("motion", "Motion", 0.f, 4.f, 1.f, "x", kMod, WS2_LINEAR, MOTION),
        ws::param("rate", "Rate", .1f, 4.f, 1.f, "x", kMod, WS2_LOG, RATE),
        ws::param("predelay", "Pre-delay", 0.f, 1000.f, 0.f, "ms", kMod, WS2_LINEAR, PREDELAY),
        ws::param("low_cut", "Low Cut", 20.f, 1000.f, 340.f, "Hz", kMod, WS2_LOG, LOW_CUT),
        ws::param("high_cut", "High Cut", 400.f, 20000.f, 20000.f, "Hz", kMod, WS2_LOG, HIGH_CUT),
        ws::param("low_damp", "Low Damp", -20.f, 0.f, 0.f, "dB", kMod, WS2_LINEAR, LOW_DAMP),
        ws::param("high_damp", "High Damp", -20.f, 0.f, -4.6f, "dB", kMod, WS2_LINEAR, HIGH_DAMP),
        ws::param("damp_freq", "Damp Freq", 400.f, 20000.f, 4500.f, "Hz", kMod, WS2_LOG, DAMP_FREQ),
        ws::param("width", "Width", 0.f, 2.f, 1.f, "", kMod, WS2_LINEAR, WIDTH),
        ws::param("freeze", "Freeze", 0.f, 1.f, 0.f, "", WS2_STEPPED | kMod, WS2_LINEAR, FREEZE, 4, 1),
        ws::param("level", "Level", -24.f, 12.f, 0.f, "dB", kMod, WS2_LINEAR, LEVEL),
        ws::param("mix", "Mix", 0.f, 1.f, .35f, "", kMod, WS2_LINEAR, MIX)};
    static_assert(params.size() == COUNT);

    static ws2_memory memory_requirements(const ws2_config &c) {
        ws2_memory m{};
        m.struct_size = sizeof(m);
        m.alignment = 32;
        m.large_bytes = lush::Kernel::floats(c.sample_rate) * sizeof(float) + 32;
        return m;
    }
    bool prepare(const ws::Setup &s) {
        const double rate = s.sample_rate();
        if (!(rate >= 8000.) || !std::isfinite(rate)) return false;
        auto *memory = static_cast<float *>(s.alloc(lush::Kernel::floats(rate) * sizeof(float), 32, WS2_LARGE));
        if (!memory) return false;
        glide_ = float(1. - std::exp(-lush::kTick / (.02 * rate)));
        kernel_.prepare(rate, memory);
        reset();
        return true;
    }
    void reset() {
        kernel_.reset();
        tick_at_ = 0;
        fresh_ = true;
    }

    void process(ws::Block &b) {
        auto lout = b.out(0), rout = b.out(1);
        lout.set_channels(1);
        rout.set_channels(1);
        lout.mark_constant(false);
        rout.mark_constant(false); // the tail goes on when the input stops
        float *ol = lout.ch(0), *orr = rout.ch(0);
        const bool stereo = b.in(1).connected();
        for (uint32_t at = 0; at < b.frames();) {
            if (tick_at_ == 0) control(b, at);
            const int n = int(std::min<uint32_t>(b.frames() - at, uint32_t(lush::kTick - tick_at_)));
            float xl[lush::kTick], xr[lush::kTick], yl[lush::kTick], yr[lush::kTick];
            for (int i = 0; i < n; ++i) {
                xl[i] = sane(b.in(0).value(0, at + uint32_t(i)));
                xr[i] = stereo ? sane(b.in(1).value(0, at + uint32_t(i))) : xl[i];
            }
            kernel_.process(xl, xr, yl, yr, n);
            for (int i = 0; i < n; ++i) {
                const float t = float(tick_at_ + i + 1) / float(lush::kTick);
                const float dry = ramp(dry_, t), wet = ramp(wet_, t), width = ramp(width_, t);
                const float mid = .5f * (yl[i] + yr[i]);
                const float wl = width == 1.f ? yl[i] : mid + width * (yl[i] - mid);
                const float wr = width == 1.f ? yr[i] : mid + width * (yr[i] - mid);
                if (ol) ol[at + uint32_t(i)] = dry * xl[i] + knee(wet * wl);
                if (orr) orr[at + uint32_t(i)] = dry * xr[i] + knee(wet * wr);
            }
            at += uint32_t(n);
            tick_at_ += n;
            if (tick_at_ == lush::kTick) tick_at_ = 0;
        }
    }

private:
    struct Ramp { float from = 0.f, to = 0.f; };
    static float ramp(const Ramp &r, float t) { return r.from == r.to || t == 1.f ? r.to : r.from + (r.to - r.from) * t; }
    static float sane(float v) { return std::isfinite(v) ? std::min(16.f, std::max(-16.f, v)) : 0.f; }
    // The wet signal is untouched below 1.5 and never passes 2.
    static float knee(float v) {
        const float a = std::fabs(v);
        if (a <= 1.5f) return v;
        const float over = a - 1.5f;
        return std::copysign(1.5f + .5f * over / (.5f + over), v);
    }
    // Every 32 samples: read the controls, glide the continuous ones, hand changes to the kernel.
    void control(const ws::Block &b, uint32_t at) {
        bool changed = fresh_;
        for (uint32_t p = 0; p < COUNT; ++p) {
            const ws2_param &d = params[p];
            float target = b.param(p).value(0, at);
            target = std::isfinite(target) ? std::min(d.maximum, std::max(d.minimum, target)) : d.initial;
            if (p == SPACE) target = std::floor(target + .5f);
            if (p == FREEZE) target = target >= .5f ? 1.f : 0.f;
            float v = value_[p];
            if (fresh_ || p == SPACE || p == FREEZE) {
                v = target;
            } else if (v != target) {
                v += (target - v) * glide_;
                if (std::fabs(target - v) <= 1e-4f * std::max(std::fabs(target), (d.maximum - d.minimum) * .01f)) v = target;
            }
            if (v != value_[p] && p != WIDTH && p != LEVEL && p != MIX) changed = true;
            value_[p] = v;
        }
        if (changed) kernel_.set(settings(value_));
        kernel_.tick();
        const float mix = value_[MIX], angle = mix * float(lush::kPi * .5);
        next(dry_, mix >= 1.f ? 0.f : std::cos(angle));
        next(wet_, (mix >= 1.f ? 1.f : mix <= 0.f ? 0.f : std::sin(angle)) * (value_[LEVEL] == 0.f ? 1.f : lush::db_to_gain(value_[LEVEL])));
        next(width_, value_[WIDTH]);
        fresh_ = false;
    }
    void next(Ramp &r, float to) const {
        r.from = fresh_ ? to : r.to;
        r.to = to;
    }

    lush::Kernel kernel_;
    float value_[COUNT]{}, glide_ = 1.f;
    Ramp dry_, wet_, width_;
    int tick_at_ = 0;
    bool fresh_ = true;
};
} // namespace lush_reverb

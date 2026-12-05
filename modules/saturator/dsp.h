// SPDX-License-Identifier: GPL-3.0-only
// essentials.saturator (MIX-5, A260, proposal 0038 section 3.5). Original code; see DESIGN.md.
#pragma once
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace saturator {
enum Param : uint8_t { DRIVE, SHAPE, TONE, OUTPUT, MIX, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct Saturator {
    static constexpr ws::Info info{"essentials.saturator", "Saturator", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo")};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo")};
    static constexpr std::array params{
        ws::param("drive", "Drive", 0.f, 36.f, 6.f, "dB", kMod, WS2_LINEAR, 0),
        ws::param("shape", "Shape", 0.f, 2.f, 0.f, "", WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE, WS2_LINEAR, 1, 4, 1),
        ws::param("tone", "Tone", -1.f, 1.f, 0.f, "", kMod, WS2_LINEAR, 2),
        ws::param("output", "Output", -24.f, 12.f, 0.f, "dB", kMod, WS2_LINEAR, 3),
        ws::param("mix", "Mix", 0.f, 1.f, 1.f, "", kMod, WS2_LINEAR, 4)};

    // Oversampler: 47-tap Kaiser half-band, 2x. Group delay 23 base-rate samples (see README).
    static constexpr uint32_t kTaps = 24, kLatency = 23, kRing = 32, kMask = kRing - 1;
    static constexpr float kInputLimit = 1.0e6f; // keeps every FIR sum finite
    static constexpr float kWarmBias = .25f;
    static constexpr double kPi = 3.14159265358979323846;

    struct Channel {
        float x[kRing]{}, ve[kRing]{}, vo[kRing]{};
        float lp = 0.f, dc_x = 0.f, dc_y = 0.f;
    };
    struct Smooth {
        float v = 0.f;
        void to(float t, float a) {
            v += (t - v) * a;
            if (std::fabs(t - v) < 1e-5f) v = t;
        }
    };

    static double bessel_i0(double x) {
        double sum = 1, term = 1;
        for (int k = 1; k < 60; ++k) {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
        }
        return sum;
    }

    void prepare(const ws::Setup &s) {
        rate_ = s.sample_rate();
        constexpr int N = 47, C = 23;
        constexpr double beta = 8.0;
        double h[N]{}, others = 0;
        for (int n = 0; n < N; ++n) {
            const int d = n - C;
            if (d == 0 || (d % 2) == 0) continue; // half-band: only odd offsets and the centre
            const double r = double(d) / C;
            const double w = bessel_i0(beta * std::sqrt(1.0 - r * r)) / bessel_i0(beta);
            h[n] = .5 * std::sin(kPi * d / 2.0) / (kPi * d / 2.0) * w;
            others += h[n];
        }
        for (int j = 0; j < int(kTaps); ++j) {
            const double v = h[2 * j] * (.5 / others); // unity DC gain; the centre stays exactly 0.5
            half_[j] = float(v);
            twice_[j] = float(2.0 * v);
        }
        smooth_a_ = float(1.0 - std::exp(-1.0 / (.010 * rate_)));
        fade_step_ = float(1.0 / (.005 * rate_));
        tone_a_ = float(1.0 - std::exp(-2.0 * kPi * std::min(1000.0, .45 * rate_) / rate_));
        dc_r_ = float(1.0 - 2.0 * kPi * 10.0 / (2.0 * rate_));
        warm_k_ = std::tanh(kWarmBias);
        warm_inv_ = 1.f / (1.f - warm_k_ * warm_k_);
        reset();
    }
    void reset() {
        for (auto &c : ch_) c = {};
        pos_ = 0;
        primed_ = false;
        drive_ = out_ = tone_ = mix_ = {};
        cur_ = prev_ = 0;
        fade_ = 1.f;
        seen_drive_ = seen_out_ = seen_tone_ = 1e9f;
        drive_gain_ = out_gain_ = 1.f;
        tone_lo_ = tone_hi_ = 1.f;
    }

    float shape_fn(int kind, float u) const {
        if (kind == 0) return std::tanh(u);
        if (kind == 1) return std::min(1.f, std::max(-1.f, u));
        return (std::tanh(u + kWarmBias) - warm_k_) * warm_inv_;
    }
    static float flush(float v) { return std::fabs(v) < 1e-30f ? 0.f : v; }
    float param(ws::Block &b, uint32_t k, uint32_t i, float lo, float hi, float prior) const {
        const float v = b.param(k).value(0, i);
        return std::isfinite(v) ? std::min(hi, std::max(lo, v)) : prior;
    }

    void process(ws::Block &b) {
        auto lout = b.out(0), rout = b.out(1);
        lout.set_channels(1);
        rout.set_channels(1);
        lout.mark_constant(false);
        rout.mark_constant(false);
        float *dst[2] = {lout.ch(0), rout.ch(0)};
        const bool right_connected = b.in(1).connected();
        for (uint32_t i = 0; i < b.frames(); ++i) {
            const float t_drive = param(b, DRIVE, i, 0.f, 36.f, drive_.v);
            const float t_tone = param(b, TONE, i, -1.f, 1.f, tone_.v);
            const float t_out = param(b, OUTPUT, i, -24.f, 12.f, out_.v);
            const float t_mix = param(b, MIX, i, 0.f, 1.f, mix_.v);
            const float sh = b.param(SHAPE).value(0, i);
            const int t_shape = std::isfinite(sh) ? int(std::lround(std::min(2.f, std::max(0.f, sh)))) : cur_;
            if (!primed_) {
                drive_.v = t_drive; tone_.v = t_tone; out_.v = t_out; mix_.v = t_mix;
                cur_ = prev_ = t_shape;
                fade_ = 1.f;
                primed_ = true;
            }
            drive_.to(t_drive, smooth_a_);
            tone_.to(t_tone, smooth_a_);
            out_.to(t_out, smooth_a_);
            mix_.to(t_mix, smooth_a_);
            if (t_shape != cur_) { // short crossfade between shapes
                prev_ = cur_;
                cur_ = t_shape;
                fade_ = 0.f;
            }
            if (fade_ < 1.f) fade_ = std::min(1.f, fade_ + fade_step_);
            const bool fading = fade_ < 1.f;
            if (drive_.v != seen_drive_) { seen_drive_ = drive_.v; drive_gain_ = std::pow(10.f, drive_.v * .05f); }
            if (out_.v != seen_out_) { seen_out_ = out_.v; out_gain_ = std::pow(10.f, out_.v * .05f); }
            if (tone_.v != seen_tone_) {
                seen_tone_ = tone_.v;
                tone_lo_ = std::pow(10.f, -tone_.v * 6.f * .05f);
                tone_hi_ = std::pow(10.f, tone_.v * 6.f * .05f);
            }
            const bool warm = cur_ == 2 || (fading && prev_ == 2);
            const float mix = mix_.v;
            const float l = b.in(0).value(0, i);
            const float in_v[2] = {l, right_connected ? b.in(1).value(0, i) : l};
            for (int k = 0; k < 2; ++k) {
                Channel &c = ch_[k];
                float x = in_v[k];
                if (!std::isfinite(x)) x = 0.f;
                x = std::min(kInputLimit, std::max(-kInputLimit, x));
                const uint32_t n = pos_ + 1;
                c.x[n & kMask] = x;
                float u0 = 0.f, wet = 0.f;
                for (uint32_t j = 0; j < kTaps; ++j) u0 += twice_[j] * c.x[(n - j) & kMask];
                const float u1 = c.x[(n - 11) & kMask];
                float v[2] = {u0 * drive_gain_, u1 * drive_gain_};
                for (int m = 0; m < 2; ++m) {
                    float s = shape_fn(cur_, v[m]);
                    float sp = fading ? shape_fn(prev_, v[m]) : 0.f;
                    if (warm) {
                        // Warm: DC blocker at the oversampled rate, on whichever path is Warm.
                        float &dx = c.dc_x, &dy = c.dc_y;
                        const float wi = cur_ == 2 ? s : sp;
                        const float wo = flush(wi - dx + dc_r_ * dy);
                        dx = wi;
                        dy = wo;
                        if (cur_ == 2) s = wo; else sp = wo;
                    }
                    v[m] = fading ? sp + (s - sp) * fade_ : s;
                }
                if (!warm) c.dc_x = c.dc_y = 0.f;
                c.ve[n & kMask] = v[0];
                c.vo[n & kMask] = v[1];
                for (uint32_t j = 0; j < kTaps; ++j) wet += half_[j] * c.ve[(n - j) & kMask];
                wet += .5f * c.vo[(n - 12) & kMask];
                if (k == 1) pos_ = n;
                // Tilt EQ around 1 kHz after the shaper.
                c.lp = flush(c.lp + tone_a_ * (wet - c.lp));
                if (tone_.v != 0.f) wet = tone_lo_ * c.lp + tone_hi_ * (wet - c.lp);
                wet *= out_gain_;
                const float dry = c.x[(n - kLatency) & kMask];
                float o = dry * (1.f - mix) + wet * mix;
                if (!std::isfinite(o)) o = 0.f;
                dst[k][i] = o;
            }
        }
    }

    float half_[kTaps]{}, twice_[kTaps]{};
    Channel ch_[2];
    Smooth drive_, out_, tone_, mix_;
    double rate_ = 48000;
    float smooth_a_ = .002f, fade_step_ = .004f, tone_a_ = .1f, dc_r_ = .9999f, warm_k_ = 0.f, warm_inv_ = 1.f;
    float fade_ = 1.f, seen_drive_ = 1e9f, seen_out_ = 1e9f, seen_tone_ = 1e9f;
    float drive_gain_ = 1.f, out_gain_ = 1.f, tone_lo_ = 1.f, tone_hi_ = 1.f;
    uint32_t pos_ = 0;
    int cur_ = 0, prev_ = 0;
    bool primed_ = false;
};
} // namespace saturator

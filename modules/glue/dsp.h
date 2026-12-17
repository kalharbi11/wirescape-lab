// SPDX-License-Identifier: GPL-3.0-only
// essentials.glue: a VCA-style stereo bus compressor with a feedback-leaning detector, stepped hardware-like
// controls, a two-path Auto release, a sidechain high-pass, a range limit and a gain-cell colour stage.
// Original code; see DESIGN.md for the source behind each choice.
#pragma once
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace glue {
enum Param : uint8_t { THRESHOLD, RATIO, ATTACK, RELEASE, MAKEUP, MIX, SC_HPF, RANGE, COLOUR, VOICE, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;
constexpr uint32_t kStep = WS2_STEPPED | WS2_MODULATABLE | WS2_AUTOMATABLE;

// Stepped choices. Index = parameter value.
constexpr std::array<double, 6> kRatios{1.0, 1.5, 2.0, 4.0, 10.0, 20.0};
constexpr std::array<double, 6> kAttackMs{0.1, 0.3, 1.0, 3.0, 10.0, 30.0};
constexpr std::array<double, 4> kReleaseS{0.1, 0.3, 0.6, 1.2}; // index 4 = Auto
constexpr uint32_t kAutoRelease = 4;

// Voice constants. Glue (0) and Slam (1); the engine blends them through a 5 ms smoother so a switch never clicks.
struct VoiceShape {
    double feedback;     // beta: share of the applied reduction the detector sees (0 = feed-forward, 1 = feedback)
    double knee_db;      // gain-computer knee width
    double auto_fast_s;  // Auto release: fast path
    double auto_slow_s;  // Auto release: slow path (release)
    double auto_charge_s;// Auto release: how fast sustained reduction charges the slow path
    double drive_base_db;// colour drive at colour 1 and no reduction (added to -12 dB)
    double drive_gr;     // extra drive per dB of gain reduction (first 18 dB); above 1 so colour rises with reduction
    double bias;         // shaper asymmetry (even harmonics)
};
constexpr VoiceShape kGlue{0.7, 6.0, 0.12, 1.6, 0.5, 18.0, 1.15, 0.15};
constexpr VoiceShape kSlam{0.0, 1.0, 0.05, 0.45, 0.2, 24.0, 1.3, 0.35};

struct Glue {
    static constexpr ws::Info info{"essentials.glue", "Glue", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("sidechain", "Sidechain", WS2_AUDIO, WS2_SUM, 0.f, nullptr)};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("gain_reduction", "Gain Reduction", WS2_CV_UNI, WS2_POLY, 0.f, nullptr)};
    static constexpr std::array params{
        ws::param("threshold", "Threshold", -40.f, 0.f, -16.f, "dB", kMod, WS2_LINEAR, 0),
        ws::param("ratio", "Ratio", 0.f, 5.f, 3.f, "", kStep, WS2_LINEAR, 1, 4, 1),
        ws::param("attack", "Attack", 0.f, 5.f, 4.f, "", kStep, WS2_LINEAR, 2, 4, 1),
        ws::param("release", "Release", 0.f, 4.f, 4.f, "", kStep, WS2_LINEAR, 3, 4, 1),
        ws::param("makeup", "Makeup", -12.f, 24.f, 0.f, "dB", kMod, WS2_LINEAR, 4),
        ws::param("mix", "Mix", 0.f, 1.f, 1.f, "", kMod, WS2_LINEAR, 5),
        ws::param("sc_hpf", "SC HPF", 20.f, 500.f, 20.f, "Hz", kMod, WS2_LOG, 6),
        ws::param("range", "Range", 1.f, 40.f, 40.f, "dB", kMod, WS2_LINEAR, 7),
        ws::param("colour", "Colour", 0.f, 1.f, .25f, "", kMod, WS2_LINEAR, 8),
        ws::param("voice", "Voice", 0.f, 1.f, 0.f, "", kStep, WS2_LINEAR, 9, 4, 1)};
    static constexpr std::array readouts{ws::readout("gr", "Gain reduction", 0.f, 24.f, "dB", 1, 1)};

    void prepare(const ws::Setup &s) {
        rate_ = s.sample_rate();
        smooth_coef_ = 1.0 - std::exp(-1.0 / (kSmoothSeconds * rate_));
        dc_pole_ = 1.0 - 2.0 * 3.141592653589793 * 8.0 / rate_;
        reset();
    }
    void reset() {
        primed_ = false;
        fast_ = slow_ = reduction_ = 0.0;
        cached_hpf_ = -1.0;
        cached_voice_ = -1.0;
        cached_ai_ = cached_reli_ = ~0u;
        cached_makeup_db_ = 1e9;
        hpf_g_ = hpf_h_ = 0.0;
        for (auto &f : hpf_) f = {};
        for (auto &c : shaper_) c = {};
    }
    void process(ws::Block &b) {
        const uint32_t frames = b.frames();
        auto lout = b.out(0), rout = b.out(1), grout = b.out(2);
        lout.set_channels(1);
        rout.set_channels(1);
        grout.set_channels(1);
        lout.mark_constant(false);
        rout.mark_constant(false);
        grout.mark_constant(false);
        float *lo = lout.ch(0), *ro = rout.ch(0), *go = grout.ch(0);
        const bool right_connected = b.in(1).connected();
        const bool side_connected = b.in(2).connected();
        if (!primed_) {
            for (uint32_t k = 0; k < kSmoothed; ++k) smooth_[k] = target_of(b, k, 0);
            primed_ = true;
        }
        double block_peak_gr = 0.0;
        for (uint32_t i = 0; i < frames; ++i) {
            for (uint32_t k = 0; k < kSmoothed; ++k) {
                const double target = target_of(b, k, i);
                double &s = smooth_[k];
                s += (target - s) * smooth_coef_;
                if (std::fabs(target - s) <= 1e-7 * std::max(1.0, std::fabs(target))) s = target;
            }
            const double threshold = smooth_[0], makeup_db = smooth_[1], mix = std::clamp(smooth_[2], 0.0, 1.0);
            const double hpf_hz = smooth_[3], range = smooth_[4], colour = std::clamp(smooth_[5], 0.0, 1.0);
            const double v = std::clamp(smooth_[6], 0.0, 1.0); // 0 Glue .. 1 Slam
            const VoiceShape shape = blend(v);
            const uint32_t ri = index_of(b.param(RATIO).value(0, i), kRatios.size());
            const uint32_t ai = index_of(b.param(ATTACK).value(0, i), kAttackMs.size());
            const uint32_t reli = index_of(b.param(RELEASE).value(0, i), kReleaseS.size() + 1);
            const bool automatic = reli == kAutoRelease;
            set_hpf(hpf_hz);

            const float l = finite(b.in(0).value(0, i));
            const float r = right_connected ? finite(b.in(1).value(0, i)) : l;
            // Detector: high-passed, rectified, the louder side (one gain for both), in dB.
            double e;
            if (side_connected) {
                e = std::fabs(hpf_step(hpf_[2], finite(b.in(2).value(0, i))));
                hpf_step(hpf_[0], l); // keep the main filters running so unpatching the sidechain is seamless
                hpf_step(hpf_[1], r);
            } else {
                e = std::max(std::fabs(hpf_step(hpf_[0], l)), std::fabs(hpf_step(hpf_[1], r)));
                hpf_step(hpf_[2], 0.f);
            }
            const double level_db = 20.0 * std::log10(std::max(e, 1e-9));

            // Gain computer + ballistics in the dB domain, with feedback share beta solved implicitly.
            const double ratio = kRatios[ri];
            const double strength = 1.0 - 1.0 / ratio;
            const double beta = shape.feedback;
            const double slope = strength / (1.0 - beta * strength); // so the settled curve has slope 1 - 1/R
            update_coefs(v, shape, ai, reli);
            // The detector sees the output through the feedback share beta: the held reduction f satisfies
            // f = slope * knee(level - threshold - beta * f). Solved exactly (piecewise quadratic), so the loop
            // shapes the knee without the transient overshoot a sample-delayed loop would latch into the hold stage.
            const double target = std::min(60.0, equilibrium(level_db - threshold, slope, beta, shape.knee_db)); // one wild sample cannot pump for seconds
            // Decoupled peak detector on the reduction (Giannoulis et al. 2012, sec. III-B): the release stage
            // holds peaks, the attack stage smooths them.
            fast_ = std::max(target, fast_ + c_rel_ * (target - fast_));
            if (automatic) {
                slow_ += (fast_ > slow_ ? c_charge_ : c_slow_) * (fast_ - slow_);
            } else {
                slow_ = fast_;
            }
            const double held = automatic ? std::max(fast_, slow_) : fast_;
            reduction_ += c_att_ * (held - reduction_);
            if (fast_ < 1e-12) fast_ = 0.0;
            if (slow_ < 1e-12) slow_ = 0.0;
            if (reduction_ < 1e-12) reduction_ = 0.0;
            const double total = reduction_;
            const double applied = soft_limit(total, range);
            block_peak_gr = std::max(block_peak_gr, applied);

            const double gain = std::exp(-applied * kDbToNeper);
            if (makeup_db != cached_makeup_db_) { cached_makeup_db_ = makeup_db; makeup_ = std::exp(makeup_db * kDbToNeper); }
            const double makeup = makeup_;
            double wl = l * gain, wr = r * gain;
            if (colour > 0.0) {
                // Gain-cell colour: the base drive follows colour, and every dB of reduction adds drive_gr dB
                // (> 1, so the cell is pushed harder than the level it loses: colour rises with compression).
                // Only the distortion part is antialiased (ADAA1) and DC-blocked, so the linear path stays exact.
                const double amount = std::min(1.0, colour * 5.0);
                const double drive = std::exp(std::min(24.0, -12.0 + colour * shape.drive_base_db + shape.drive_gr * std::min(applied, 18.0)) * kDbToNeper);
                wl += amount * colour_step(shaper_[0], wl, drive);
                wr += amount * colour_step(shaper_[1], wr, drive);
            } else {
                shaper_[0] = {};
                shaper_[1] = {};
            }
            wl *= makeup;
            wr *= makeup;
            lo[i] = finite(float(wl * mix + double(l) * (1.0 - mix)));
            ro[i] = finite(float(wr * mix + double(r) * (1.0 - mix)));
            go[i] = float(std::clamp(applied / 24.0, 0.0, 1.0));
        }
        b.readouts().set(0, float(std::min(block_peak_gr, 24.0)));
    }

  private:
    static constexpr double kSmoothSeconds = .005;
    static constexpr double kDbToNeper = 0.11512925464970229; // ln(10) / 20
    static constexpr uint32_t kSmoothed = 7;
    static constexpr std::array<uint8_t, kSmoothed> kSmoothedIds{THRESHOLD, MAKEUP, MIX, SC_HPF, RANGE, COLOUR, VOICE};
    struct Svf { double s1 = 0, s2 = 0; };
    struct Shaper { double u1 = 0, big_g1 = 0, big_m1 = 0, dc_x1 = 0, dc_y1 = 0; bool primed = false; };

    static float finite(float x) { return std::isfinite(x) ? x : 0.f; }
    static double flush(double x) { return std::fabs(x) < 1e-20 ? 0.0 : x; }
    static uint32_t index_of(float v, size_t n) {
        if (!std::isfinite(v)) return 0;
        return uint32_t(std::lround(std::clamp(double(v), 0.0, double(n - 1))));
    }
    double target_of(ws::Block &b, uint32_t k, uint32_t i) const {
        const auto &p = params[kSmoothedIds[k]];
        float v = b.param(kSmoothedIds[k]).value(0, i);
        if (!std::isfinite(v)) v = p.initial;
        const double c = std::clamp(double(v), double(p.minimum), double(p.maximum));
        return p.step > 0.f ? std::round(c) : c; // voice: two states, blended only by the glide
    }
    static VoiceShape blend(double v) {
        auto mix = [v](double a, double b) { return a + (b - a) * v; };
        return {mix(kGlue.feedback, kSlam.feedback), mix(kGlue.knee_db, kSlam.knee_db),
                mix(kGlue.auto_fast_s, kSlam.auto_fast_s), mix(kGlue.auto_slow_s, kSlam.auto_slow_s),
                mix(kGlue.auto_charge_s, kSlam.auto_charge_s), mix(kGlue.drive_base_db, kSlam.drive_base_db),
                mix(kGlue.drive_gr, kSlam.drive_gr), mix(kGlue.bias, kSlam.bias)};
    }
    // Ballistics coefficients and shaper constants change only with the stepped indices or the voice blend.
    void update_coefs(double v, const VoiceShape &shape, uint32_t ai, uint32_t reli) {
        if (v == cached_voice_ && ai == cached_ai_ && reli == cached_reli_) return;
        const bool voice_changed = v != cached_voice_;
        cached_voice_ = v;
        cached_ai_ = ai;
        cached_reli_ = reli;
        c_att_ = coef(kAttackMs[ai] * 1e-3);
        c_rel_ = coef(reli == kAutoRelease ? shape.auto_fast_s : kReleaseS[std::min<uint32_t>(reli, 3)]);
        if (!voice_changed) return;
        c_charge_ = coef(shape.auto_charge_s);
        c_slow_ = coef(shape.auto_slow_s);
        bias_ = shape.bias;
        tb_ = std::tanh(bias_);
        norm_ = 1.0 / (1.0 - tb_ * tb_);
        lcb_ = logcosh(bias_);
        // The antiderivative changed with the bias: re-evaluate the stored history so ADAA never mixes two shapers.
        for (auto &c : shaper_)
            if (c.primed) {
                c.big_g1 = dist_integral(c.u1, bias_, tb_, norm_, lcb_);
                c.big_m1 = dist_integral(-c.u1, bias_, tb_, norm_, lcb_);
            }
    }
    double coef(double seconds) const { return 1.0 - std::exp(-1.0 / (std::max(seconds, 1e-5) * rate_)); }

    // Quadratic soft knee on the overshoot o = level - threshold (Giannoulis et al. 2012, eq. 4), and its slope.
    static double knee(double o, double w) {
        if (w < 1e-6) return o > 0.0 ? o : 0.0;
        if (2.0 * o <= -w) return 0.0;
        if (2.0 * o >= w) return o;
        const double t = o + .5 * w;
        return t * t / (2.0 * w);
    }
    // Reduction f >= 0 with f = k * knee(o - beta * f, w): the settled feedback loop for an overshoot o.
    // Linear region: f = k o / (1 + k beta). Knee region, with t = o + w/2 - beta f in [0, w]:
    // k beta t^2 / (2w) + t - (o + w/2) = 0, then f = k t^2 / (2w).
    static double equilibrium(double o, double k, double beta, double w) {
        if (k <= 0.0) return 0.0;
        if (w < 1e-6) return o > 0.0 ? k * o / (1.0 + k * beta) : 0.0;
        if (2.0 * o <= -w) return 0.0;
        const double linear = k * o / (1.0 + k * beta);
        if (2.0 * (o - beta * linear) >= w) return linear;
        const double c = o + .5 * w;
        const double q = k * beta / w; // t^2 * q / 2 + t - c = 0
        const double t = 2.0 * c / (1.0 + std::sqrt(1.0 + 2.0 * q * c)); // = (sqrt(1 + 2qc) - 1) / q, exact as q -> 0
        return k * t * t / (2.0 * w);
    }
    // Smooth minimum of the reduction and the range (quadratic corner, 3 dB wide or the range if smaller).
    static double soft_limit(double r, double range) {
        const double w = std::min(3.0, range); // the corner starts at range/2 or above, so 0 stays 0
        if (r <= range - .5 * w) return r;
        if (r >= range + .5 * w) return range;
        const double t = r - range + .5 * w;
        return r - t * t / (2.0 * w);
    }

    // 12 dB/octave TPT state-variable high-pass (Zavalishin, The Art of VA Filter Design, ch. 4), Q = 0.707.
    void set_hpf(double hz) {
        if (hz == cached_hpf_) return;
        cached_hpf_ = hz;
        const double f = std::min(hz, .45 * rate_);
        hpf_g_ = std::tan(3.141592653589793 * f / rate_);
        hpf_h_ = 1.0 / (1.0 + hpf_g_ * (kSvfK + hpf_g_));
    }
    double hpf_step(Svf &s, double x) const {
        const double hp = (x - (kSvfK + hpf_g_) * s.s1 - s.s2) * hpf_h_;
        const double v1 = hpf_g_ * hp, bp = v1 + s.s1;
        s.s1 = flush(bp + v1);
        const double v2 = hpf_g_ * bp, lp = v2 + s.s2;
        s.s2 = flush(lp + v2);
        return hp;
    }
    static constexpr double kSvfK = 1.4142135623730951;

    // Shaper f(u) = (tanh(u + b) - tanh b) / (1 - tanh^2 b): unity slope at 0, asymmetric for b > 0.
    // Its distortion part d(u) = f(u) - u and the antiderivative D(u) (logcosh form) give first-order ADAA
    // (Parker, Zavalishin, Le Bivic, DAFx-16; Bilbao et al. 2017).
    static double logcosh(double x) {
        const double a = std::fabs(x);
        return a + std::log1p(std::exp(-2.0 * a)) - 0.6931471805599453;
    }
    static double dist(double u, double b, double tb, double norm) { return (std::tanh(u + b) - tb) * norm - u; }
    static double dist_integral(double u, double b, double tb, double norm, double lcb) {
        return (logcosh(u + b) - lcb - u * tb) * norm - .5 * u * u;
    }
    // First-order ADAA of d over [u1, u]: (D(u) - D(u1)) / (u - u1), or d at the midpoint when the step is tiny.
    static double adaa(double u, double u1, double big, double big1, double b, double tb, double norm) {
        return std::fabs(u - u1) > 1e-5 ? (big - big1) / (u - u1) : dist(.5 * (u + u1), b, tb, norm);
    }
    // Returns the distortion to add to x. d splits into an odd part (no DC) and an even part (the bias: all
    // the DC); only the even part goes through the DC blocker, so the blocker's phase never touches the odd
    // part, which holds the -u that cancels the linear path in saturation.
    double colour_step(Shaper &s, double x, double drive) const {
        const double b = bias_, tb = tb_, norm = norm_, lcb = lcb_;
        const double u = std::clamp(x * drive, -1e4, 1e4);
        const double big = dist_integral(u, b, tb, norm, lcb), big_m = dist_integral(-u, b, tb, norm, lcb);
        double d, d_m; // d(u) and d(-u), antialiased
        if (!s.primed) {
            d = dist(u, b, tb, norm);
            d_m = dist(-u, b, tb, norm);
            s.primed = true;
        } else {
            d = adaa(u, s.u1, big, s.big_g1, b, tb, norm);
            d_m = std::fabs(u - s.u1) > 1e-5 ? -(big_m - s.big_m1) / (u - s.u1) : dist(-.5 * (u + s.u1), b, tb, norm);
        }
        s.u1 = u;
        s.big_g1 = big;
        s.big_m1 = big_m;
        const double odd = .5 * (d - d_m), even = .5 * (d + d_m);
        // One-pole DC blocker (8 Hz) on the even part only.
        const double y = even - s.dc_x1 + dc_pole_ * s.dc_y1;
        s.dc_x1 = even;
        s.dc_y1 = flush(y);
        return (odd + s.dc_y1) / drive;
    }

    double rate_ = 48000.0, smooth_coef_ = 0.0, dc_pole_ = 0.999;
    std::array<double, kSmoothed> smooth_{};
    bool primed_ = false;
    double cached_voice_ = -1.0, cached_makeup_db_ = 1e9, makeup_ = 1.0;
    uint32_t cached_ai_ = ~0u, cached_reli_ = ~0u;
    double c_att_ = 1.0, c_rel_ = 1.0, c_charge_ = 1.0, c_slow_ = 1.0, bias_ = 0.0, tb_ = 0.0, norm_ = 1.0, lcb_ = 0.0;
    // dB of reduction: the release stage (fast path), Auto's slow path, and the attack stage (the applied reduction).
    double fast_ = 0.0, slow_ = 0.0, reduction_ = 0.0;
    double cached_hpf_ = -1.0, hpf_g_ = 0.0, hpf_h_ = 0.0;
    std::array<Svf, 3> hpf_{};
    std::array<Shaper, 2> shaper_{};
};
} // namespace glue

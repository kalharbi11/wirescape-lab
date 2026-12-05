// SPDX-License-Identifier: GPL-3.0-only
// Mix Filter (MIX-8, A260, proposal 0038 section 3.8): Butterworth high-pass and low-pass in series.
// The descriptor below is the MIX-0 contract and does not change.
#pragma once
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace mix_filter {
constexpr double kPi = 3.14159265358979323846;
enum Param : uint8_t { HP_FREQ, LP_FREQ, SLOPE, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct MixFilter {
    static constexpr ws::Info info{"essentials.mix_filter", "Mix Filter", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo")};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo")};
    static constexpr std::array params{
        ws::param("hp_freq", "HP Freq", 20.f, 2000.f, 20.f, "Hz", kMod, WS2_LOG, 0),
        ws::param("lp_freq", "LP Freq", 1000.f, 20000.f, 20000.f, "Hz", kMod, WS2_LOG, 1),
        ws::param("slope", "Slope", 0.f, 1.f, 0.f, "", WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE, WS2_LINEAR, 2, 4, 1)};

    void prepare(const ws::Setup &s) {
        rate_ = s.sample_rate();
        // One-pole smoothing of the log frequency, 5 ms time constant.
        smooth_ = 1.0 - std::exp(-1.0 / (.005 * rate_));
        reset();
    }

    void reset() {
        primed_ = false;
        designed_ = false;
        hp_last_ = lp_last_ = std::numeric_limits<float>::quiet_NaN();
        for (auto &c : channels_)
            for (auto &s : c.stage) s = {};
    }

    void process(ws::Block &b) {
        auto lout = b.out(0), rout = b.out(1);
        lout.set_channels(1);
        rout.set_channels(1);
        lout.mark_constant(false);
        rout.mark_constant(false);
        float *lo = lout.ch(0), *ro = rout.ch(0);
        if (!lo || !ro) return;
        const bool right_connected = b.in(1).connected();
        for (uint32_t i = 0; i < b.frames(); ++i) {
            // Targets change only when a parameter value changes; the log is taken then.
            const float hv = b.param(HP_FREQ).value(0, i);
            if (hv != hp_last_) {
                hp_last_ = hv;
                hp_target_ = std::log(double(std::isfinite(hv) ? std::clamp(hv, 20.f, 2000.f) : 20.f));
            }
            const float lv = b.param(LP_FREQ).value(0, i);
            if (lv != lp_last_) {
                lp_last_ = lv;
                lp_target_ = std::log(double(std::isfinite(lv) ? std::clamp(lv, 1000.f, 20000.f) : 20000.f));
            }
            if (!primed_) {
                hp_log_ = hp_target_;
                lp_log_ = lp_target_;
                primed_ = true;
            }
            hp_log_ = step(hp_log_, hp_target_);
            lp_log_ = step(lp_log_, lp_target_);
            const bool two = b.param(SLOPE).value(0, i) >= .5f;
            if (!designed_ || hp_log_ != hp_design_ || lp_log_ != lp_design_ || two != two_design_) redesign(two);

            // The filter enters over the first 5% above the HP minimum and below the LP maximum, linearly in
            // log frequency. At the bound the mix is exactly 0 (bypass, bit-identical); without the fade, the
            // LP at 20 kHz (about 20 degrees of phase at 5 kHz) would step the output when it switches in.
            const double hp_mix = std::clamp((hp_log_ - hp_floor_) / kFade, 0.0, 1.0);
            const double lp_mix = std::clamp((lp_ceiling_ - lp_log_) / kFade, 0.0, 1.0);

            const float xl = finite_or_zero(b.in(0).value(0, i));
            const float xr = right_connected ? finite_or_zero(b.in(1).value(0, i)) : xl;
            lo[i] = run_channel(channels_[0], xl, hp_mix, lp_mix, two);
            ro[i] = run_channel(channels_[1], xr, hp_mix, lp_mix, two);
        }
    }

  private:
    // Transposed direct form II biquad, double precision.
    struct Coef { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct Stage { double z1 = 0, z2 = 0; };
    struct Channel { std::array<Stage, 4> stage{}; };  // hp[0], hp[1], lp[0], lp[1]

    static constexpr double kQ2 = 0.70710678118654752440;   // 1/sqrt(2)
    static constexpr double kQ4a = 0.54119610014619698440;  // 1/(2 cos(pi/8))
    static constexpr double kQ4b = 1.30656296487637652785;  // 1/(2 cos(3 pi/8))
    static constexpr double kFade = 0.048790164169432;  // ln(1.05): the 5% entry band, in log frequency
    static constexpr double kMaxFloat = double(std::numeric_limits<float>::max());

    static float finite_or_zero(float v) { return std::isfinite(v) ? v : 0.f; }

    double step(double cur, double target) const {
        const double d = target - cur;
        return std::fabs(d) < 1e-9 ? target : cur + smooth_ * d;
    }

    // Prewarped bilinear transform of a Butterworth-type section with quality q (cutoff f, rate rate_).
    Coef design(double k, double q, bool highpass) const {
        const double norm = 1.0 / (1.0 + k / q + k * k);
        Coef c;
        const double g = highpass ? norm : k * k * norm;
        c.b0 = g;
        c.b1 = highpass ? -2.0 * g : 2.0 * g;
        c.b2 = g;
        c.a1 = 2.0 * (k * k - 1.0) * norm;
        c.a2 = (1.0 - k / q + k * k) * norm;
        return c;
    }

    void redesign(bool two) {
        const double top = .45 * rate_;  // coefficients clamped to 0.45 x sample rate
        const double hp_f = std::min(std::exp(hp_log_), top);
        const double lp_f = std::min(std::exp(lp_log_), top);
        const double kh = std::tan(kPi * hp_f / rate_), kl = std::tan(kPi * lp_f / rate_);
        const double q1 = two ? kQ4a : kQ2;
        hp_[0] = design(kh, q1, true);
        hp_[1] = design(kh, kQ4b, true);
        lp_[0] = design(kl, q1, false);
        lp_[1] = design(kl, kQ4b, false);
        hp_design_ = hp_log_;
        lp_design_ = lp_log_;
        two_design_ = two;
        designed_ = true;
    }

    // mix 0 returns the dry value exactly; mix 1 returns the wet value.
    static double mix(double dry, double wet, double m) {
        return m <= 0.0 ? dry : (m >= 1.0 ? wet : dry + m * (wet - dry));
    }

    static double biquad(const Coef &c, Stage &s, double x) {
        const double y = c.b0 * x + s.z1;
        s.z1 = c.b1 * x - c.a1 * y + s.z2;
        s.z2 = c.b2 * x - c.a2 * y;
        return y;
    }

    // Both stages of each filter run while either is active; the outputs select them. While both filters are
    // bypassed their state is cleared (below), so a filter that enters starts from rest.
    float run_channel(Channel &c, double x, double hp_mix, double lp_mix, bool two) {
        // Fully bypassed (default settings): the output is the dry input, so skip the eight biquads. Their state is
        // cleared, so a filter that enters later starts from rest.
        if (hp_mix <= 0.0 && lp_mix <= 0.0) {
            c = {};
            return float(x);
        }
        const double h0 = biquad(hp_[0], c.stage[0], x);
        const double h1 = biquad(hp_[1], c.stage[1], h0);
        const double y1 = mix(x, two ? h1 : h0, hp_mix);
        const double l0 = biquad(lp_[0], c.stage[2], y1);
        const double l1 = biquad(lp_[1], c.stage[3], l0);
        const double y = mix(y1, two ? l1 : l0, lp_mix);
        if (!std::isfinite(y)) {
            c = {};
            return 0.f;
        }
        return float(std::clamp(y, -kMaxFloat, kMaxFloat));
    }

    double rate_ = 48000.0;
    double smooth_ = 0.0;
    double hp_floor_ = std::log(20.0);
    double lp_ceiling_ = std::log(20000.0);
    double hp_log_ = 0, lp_log_ = 0, hp_target_ = 0, lp_target_ = 0;
    double hp_design_ = 0, lp_design_ = 0;
    float hp_last_ = std::numeric_limits<float>::quiet_NaN();
    float lp_last_ = std::numeric_limits<float>::quiet_NaN();
    bool primed_ = false, designed_ = false, two_design_ = false;
    Coef hp_[2], lp_[2];
    std::array<Channel, 2> channels_{};
};
} // namespace mix_filter

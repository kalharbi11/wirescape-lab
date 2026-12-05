// SPDX-License-Identifier: GPL-3.0-only
// MIX-6 (A260, proposal 0038 section 3.6). The descriptor is final (MIX-0); this file is the DSP.
#pragma once
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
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

    // Every control is smoothed by one pole with a 10 ms time constant (stepped ones too, so a
    // switch is a 10 ms crossfade, not a click). Targets are recomputed per sample from the
    // parameter values, so modulated controls work at audio rate.
    void prepare(const ws::Setup &s) {
        smooth_ = 1.0 - std::exp(-1.0 / (kSmoothSeconds * s.sample_rate()));
        reset();
    }

    // No audio state exists. Reset makes the next block snap the smoothers to the live
    // parameters, so the module does not glide from the defaults after a reset.
    void reset() { primed_ = false; }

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
            aim(b, i);
            if (!primed_) {
                v_ = t_;
                primed_ = true;
            } else {
                for (uint32_t k = 0; k < kSmoothers; ++k) glide(v_[k], t_[k]);
            }
            const float gain = float(v_[kGain]), balance_l = float(v_[kBalanceL]), balance_r = float(v_[kBalanceR]);
            const float width = float(v_[kWidth]), mono = float(v_[kMono]);
            const float invert_l = float(v_[kInvertL]), invert_r = float(v_[kInvertR]);
            // An unpatched right input is normalled to left (proposal 0038 section 2).
            const float l = finite_or_zero(b.in(0).value(0, i));
            const float r = right_connected ? finite_or_zero(b.in(1).value(0, i)) : l;

            // Gain, balance, width (mid/side), mono, polarity. Each stage is exact at its neutral setting.
            float left = l * gain * balance_l;
            float right = r * gain * balance_r;
            if (v_[kWidth] != 1.0) {
                const float mid = .5f * (left + right);
                const float side = .5f * (left - right);
                left = mid + width * side;
                right = mid - width * side;
            }
            const float mono_mid = .5f * (left + right);
            left = (1.f - mono) * left + mono * mono_mid;
            right = (1.f - mono) * right + mono * mono_mid;
            left *= 1.f - 2.f * invert_l;
            right *= 1.f - 2.f * invert_r;

            lo[i] = finite_or_zero(left);
            ro[i] = finite_or_zero(right);
        }
    }

private:
    static constexpr double kSmoothSeconds = .010;
    // Smoother state is double: a float glide stalls about 5e-4 short of a target near 16 (the step
    // rounds to zero), which broke the settled-state reference. kSnap lands a smoother exactly.
    static constexpr double kSnap = 1e-9;
    enum Smoother : uint32_t { kGain, kBalanceL, kBalanceR, kWidth, kMono, kInvertL, kInvertR, kSmoothers };

    std::array<double, kSmoothers> v_{1., 1., 1., 1., 0., 0., 0.};
    std::array<double, kSmoothers> t_{1., 1., 1., 1., 0., 0., 0.};
    float gain_db_ = 0.f; // Cache: the linear gain is recomputed only when the dB value changes.
    double smooth_ = 0.;
    bool primed_ = false;

    static float param(ws::Block &b, uint32_t k, uint32_t i, float fallback) {
        const float v = b.param(k).value(0, i);
        return std::isfinite(v) ? v : fallback;
    }
    static float finite_or_zero(float x) { return std::isfinite(x) ? x : 0.f; }

    void aim(ws::Block &b, uint32_t i) {
        const float gain_db = std::clamp(param(b, GAIN, i, 0.f), -24.f, 24.f);
        if (gain_db != gain_db_) {
            gain_db_ = gain_db;
            t_[kGain] = std::pow(10.0, double(gain_db) / 20.0);
        }
        const float balance = std::clamp(param(b, BALANCE, i, 0.f), -1.f, 1.f);
        t_[kBalanceL] = std::min(1.0, 1.0 - double(balance));
        t_[kBalanceR] = std::min(1.0, 1.0 + double(balance));
        t_[kWidth] = std::clamp(double(param(b, WIDTH, i, 1.f)), 0.0, 2.0);
        t_[kMono] = param(b, MONO, i, 0.f) >= .5f ? 1. : 0.;
        t_[kInvertL] = param(b, INVERT_LEFT, i, 0.f) >= .5f ? 1. : 0.;
        t_[kInvertR] = param(b, INVERT_RIGHT, i, 0.f) >= .5f ? 1. : 0.;
    }

    void glide(double &v, double target) const {
        const double d = target - v;
        v = std::fabs(d) < kSnap ? target : v + smooth_ * d;
    }
};
} // namespace stereo_tool

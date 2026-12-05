// SPDX-License-Identifier: GPL-3.0-only
// essentials.compressor (MIX-2, A260, proposal 0038 section 3.2). The descriptor is the MIX-0 one, unchanged.
#pragma once
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace compressor {
enum Param : uint8_t { THRESHOLD, RATIO, ATTACK, RELEASE, KNEE, MAKEUP, MIX, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct Compressor {
    static constexpr ws::Info info{"essentials.compressor", "Compressor", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("sidechain", "Sidechain", WS2_AUDIO, WS2_SUM, 0.f, nullptr)};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("gain_reduction", "Gain Reduction", WS2_CV_UNI, WS2_POLY, 0.f, nullptr)};
    static constexpr std::array params{
        ws::param("threshold", "Threshold", -60.f, 0.f, -18.f, "dB", kMod, WS2_LINEAR, 0),
        ws::param("ratio", "Ratio", 1.f, 20.f, 4.f, "", kMod, WS2_LOG, 1),
        ws::param("attack", "Attack", 0.1f, 100.f, 10.f, "ms", kMod, WS2_LOG, 2),
        ws::param("release", "Release", 10.f, 2000.f, 150.f, "ms", kMod, WS2_LOG, 3),
        ws::param("knee", "Knee", 0.f, 12.f, 6.f, "dB", kMod, WS2_LINEAR, 4),
        ws::param("makeup", "Makeup", 0.f, 24.f, 0.f, "dB", kMod, WS2_LINEAR, 5),
        ws::param("mix", "Mix", 0.f, 1.f, 1.f, "", kMod, WS2_LINEAR, 6)};

    void prepare(const ws::Setup &s) {
        rate_ = s.sample_rate();
        smooth_coef_ = float(1.0 - std::exp(-1.0 / (kSmoothSeconds * rate_)));
        reset();
    }
    void reset() {
        primed_ = false;
        cached_attack_ = cached_release_ = -1.f;
        attack_coef_ = release_coef_ = 0.0;
        held_ = reduction_ = 0.0;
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
            for (uint32_t k = 0; k < kSmoothed; ++k) smooth_[k] = b.param(kSmoothedIds[k]).value(0, 0);
            primed_ = true;
        }
        for (uint32_t i = 0; i < frames; ++i) {
            for (uint32_t k = 0; k < kSmoothed; ++k) {
                const float target = b.param(kSmoothedIds[k]).value(0, i);
                float &s = smooth_[k];
                s += (target - s) * smooth_coef_;
                if (std::fabs(target - s) <= 1e-6f * std::max(1.f, std::fabs(target))) s = target;
            }
            const float threshold = smooth_[0], ratio = std::max(1.f, smooth_[1]), knee = std::max(0.f, smooth_[2]);
            const float makeup = smooth_[3], mix = std::clamp(smooth_[4], 0.f, 1.f);
            update_times(b.param(ATTACK).value(0, i), b.param(RELEASE).value(0, i));

            const float l = finite(b.in(0).value(0, i));
            const float r = right_connected ? finite(b.in(1).value(0, i)) : l;
            const float detect = side_connected ? std::fabs(finite(b.in(2).value(0, i)))
                                                : std::max(std::fabs(l), std::fabs(r));
            const double level_db = 20.0 * std::log10(std::max(double(detect), 1e-9));
            const double target = gain_reduction_db(level_db, threshold, ratio, knee);
            // Decoupled peak detector: the release stage holds the peak, the attack stage smooths it.
            held_ = std::max(target, release_coef_ * held_ + (1.0 - release_coef_) * target);
            reduction_ = attack_coef_ * reduction_ + (1.0 - attack_coef_) * held_;
            if (held_ < 1e-12) held_ = 0.0;
            if (reduction_ < 1e-12) reduction_ = 0.0;

            const float gain = float(std::exp(-reduction_ * 0.11512925464970229)) * float(std::exp(makeup * 0.11512925464970229f));
            lo[i] = finite(l * (gain * mix) + l * (1.f - mix));
            ro[i] = finite(r * (gain * mix) + r * (1.f - mix));
            go[i] = std::clamp(float(reduction_ / 24.0), 0.f, 1.f);
        }
    }

  private:
    static constexpr double kSmoothSeconds = .005;
    static constexpr uint32_t kSmoothed = 5;
    static constexpr std::array<uint8_t, kSmoothed> kSmoothedIds{THRESHOLD, RATIO, KNEE, MAKEUP, MIX};
    static float finite(float v) { return std::isfinite(v) ? v : 0.f; }
    // Reduction in dB (>= 0) for a detector level in dB: x - y of Giannoulis et al. 2012 eq. 4.
    static double gain_reduction_db(double x, double threshold, double ratio, double knee) {
        const double over = x - threshold, slope = 1.0 - 1.0 / ratio;
        if (knee < 1e-4) return over > 0.0 ? slope * over : 0.0;
        if (2.0 * over < -knee) return 0.0;
        if (2.0 * over > knee) return slope * over;
        const double t = over + .5 * knee;
        return slope * t * t / (2.0 * knee);
    }
    void update_times(float attack_ms, float release_ms) {
        if (attack_ms != cached_attack_) {
            cached_attack_ = attack_ms;
            attack_coef_ = std::exp(-1.0 / (std::max(1e-4, double(attack_ms) * .001) * rate_));
        }
        if (release_ms != cached_release_) {
            cached_release_ = release_ms;
            release_coef_ = std::exp(-1.0 / (std::max(1e-4, double(release_ms) * .001) * rate_));
        }
    }
    double rate_ = 48000.0;
    float smooth_coef_ = 0.f;
    std::array<float, kSmoothed> smooth_{};
    bool primed_ = false;
    float cached_attack_ = -1.f, cached_release_ = -1.f;
    double attack_coef_ = 0.0, release_coef_ = 0.0;
    double held_ = 0.0, reduction_ = 0.0; // dB of reduction after the release and attack stages.
};
} // namespace compressor

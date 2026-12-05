// SPDX-License-Identifier: GPL-3.0-only
// MIX-7 (A260, proposal 0038 section 3.7): envelope follower.
// Peak and RMS detectors, each a one-pole with separate attack and release time constants.
// The mode parameter crossfades between the two detector outputs over about 10 ms.
#pragma once
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace envelope_follower {
enum Param : uint8_t { ATTACK, RELEASE, GAIN, THRESHOLD, MODE, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct EnvelopeFollower {
    static constexpr ws::Info info{"essentials.envelope_follower", "Envelope Follower", 1};
    static constexpr std::array inputs{ws::port("in", "In", WS2_AUDIO, WS2_SUM, 0.f, nullptr)};
    static constexpr std::array outputs{ws::port("envelope", "Envelope", WS2_CV_UNI, WS2_POLY, 0.f, nullptr),
                                        ws::port("gate", "Gate", WS2_GATE, WS2_POLY, 0.f, nullptr)};
    static constexpr std::array params{
        ws::param("attack", "Attack", 0.1f, 500.f, 5.f, "ms", kMod, WS2_LOG, 0),
        ws::param("release", "Release", 1.f, 5000.f, 200.f, "ms", kMod, WS2_LOG, 1),
        ws::param("gain", "Gain", -24.f, 24.f, 0.f, "dB", kMod, WS2_LINEAR, 2),
        ws::param("threshold", "Threshold", 0.f, 1.f, 0.1f, "", kMod, WS2_LINEAR, 3),
        ws::param("mode", "Mode", 0.f, 1.f, 0.f, "", WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE, WS2_LINEAR, 4, 4, 1)};

    void prepare(const ws::Setup &s) {
        rate_ = s.sample_rate();
        // Time constants are coefficients: c = 1 - exp(-1 / (tau * rate)), computed in double, stored as float.
        mode_coef_ = coef(10.0); // Mode crossfade, about 10 ms.
        window_ = coef(kRmsWindowMs);
        cached_attack_ = -1.f; // Sentinel: forces the first block to compute the coefficients.
        cached_release_ = -1.f;
        cached_gain_db_ = 0.f;
        gain_ = 1.f;
        reset();
    }
    void reset() {
        mean_square_ = 0.f;
        peak_hold_ = 0.f;
        peak_env_ = 0.f;
        rms_hold_ = 0.f;
        rms_env_ = 0.f;
        blend_ = 0.f;
    }
    void process(ws::Block &b) {
        auto o0 = b.out(0);
        o0.set_channels(1);
        o0.mark_constant(false);
        auto o1 = b.out(1);
        o1.set_channels(1);
        o1.mark_constant(false);
        float *envelope = o0.ch(0);
        float *gate = o1.ch(0);
        const ws::Signal in = b.in(0);
        const uint32_t frames = b.frames();
        for (uint32_t i = 0; i < frames; ++i) {
            // Non-finite or out-of-range parameter values fall back to the default and are clamped.
            const float attack_ms = sanitize(b.param(ATTACK).value(0, i), .1f, 500.f, 5.f);
            const float release_ms = sanitize(b.param(RELEASE).value(0, i), 1.f, 5000.f, 200.f);
            const float gain_db = sanitize(b.param(GAIN).value(0, i), -24.f, 24.f, 0.f);
            const float threshold = sanitize(b.param(THRESHOLD).value(0, i), 0.f, 1.f, .1f);
            const float mode = sanitize(b.param(MODE).value(0, i), 0.f, 1.f, 0.f);
            update(attack_ms, release_ms);
            if (gain_db != cached_gain_db_) {
                cached_gain_db_ = gain_db;
                gain_ = float(std::pow(10.0, double(gain_db) / 20.0));
            }

            float x = in.ch(0)[i];
            x = std::isfinite(x) ? std::clamp(x, -kMaxInput, kMaxInput) : 0.f; // Non-finite input reads as silence.

            // Both chains share one shape: a level (peak or RMS), an instant-attack hold with the release
            // time constant, then an attack smoother on the rise. Falls follow the hold, so release is exact.
            const float a = std::fabs(x);
            mean_square_ += window_ * (x * x - mean_square_);
            const float rms = std::sqrt(std::max(mean_square_, 0.f));
            peak_hold_ = a > peak_hold_ ? a : peak_hold_ + release_ * (a - peak_hold_);
            peak_env_ = peak_hold_ > peak_env_ ? peak_env_ + attack_ * (peak_hold_ - peak_env_) : peak_hold_;
            rms_hold_ = rms > rms_hold_ ? rms : rms_hold_ + release_ * (rms - rms_hold_);
            rms_env_ = rms_hold_ > rms_env_ ? rms_env_ + attack_ * (rms_hold_ - rms_env_) : rms_hold_;
            blend_ += mode_coef_ * (mode - blend_);
            flush(mean_square_);
            flush(peak_hold_);
            flush(peak_env_);
            flush(rms_hold_);
            flush(rms_env_);
            flush(blend_);

            const float level = peak_env_ * (1.f - blend_) + rms_env_ * blend_;
            const float out = std::clamp(level * gain_, 0.f, 1.f);
            envelope[i] = out;
            gate[i] = out > threshold ? 1.f : 0.f;
        }
    }

  private:
    static constexpr float kMaxInput = 1e4f;  // Keeps the squared detector finite.
    static constexpr float kTiny = 1e-30f;    // Flushes decaying state to zero, away from denormals.
    static constexpr double kRmsWindowMs = 5.0; // Mean-square averaging before the RMS hold.

    static float sanitize(float v, float lo, float hi, float fallback) {
        if (!std::isfinite(v)) v = fallback;
        return std::clamp(v, lo, hi);
    }
    static void flush(float &v) {
        if (v < kTiny) v = 0.f;
    }
    float coef(double ms) const {
        return float(-std::expm1(-1000.0 / (ms * rate_)));
    }
    void update(float attack_ms, float release_ms) {
        if (attack_ms == cached_attack_ && release_ms == cached_release_) return;
        cached_attack_ = attack_ms;
        cached_release_ = release_ms;
        attack_ = coef(double(attack_ms));
        release_ = coef(double(release_ms));
    }

    double rate_ = 48000.0; // Configuration, not state.
    float mode_coef_ = 0.f;
    float window_ = 0.f;
    float attack_ = 0.f, release_ = 0.f;
    float cached_attack_ = -1.f, cached_release_ = -1.f;
    float cached_gain_db_ = 0.f, gain_ = 1.f;
    float mean_square_ = 0.f, peak_hold_ = 0.f, peak_env_ = 0.f, rms_hold_ = 0.f, rms_env_ = 0.f, blend_ = 0.f;
};
} // namespace envelope_follower

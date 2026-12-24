// SPDX-License-Identifier: GPL-3.0-only
// Transient Shaper (MIX-9, A260, proposal 0038 §3.9). Descriptor fixed by MIX-0.
#pragma once
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace transient_shaper {
enum Param : uint8_t { ATTACK, SUSTAIN, OUTPUT, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct TransientShaper {
    static constexpr ws::Info info{"essentials.transient_shaper", "Transient Shaper", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo")};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo")};
    static constexpr std::array params{
        ws::param("attack", "Attack", -1.f, 1.f, 0.f, "", kMod, WS2_LINEAR, 0),
        ws::param("sustain", "Sustain", -1.f, 1.f, 0.f, "", kMod, WS2_LINEAR, 1),
        ws::param("output", "Output", -24.f, 24.f, 0.f, "dB", kMod, WS2_LINEAR, 2)};

    // Timing of the two linked followers (0038 §3.9) and the smoothing time of the controls.
    static constexpr double kFastAttackMs = 1., kFastReleaseMs = 20., kSlowAttackMs = 20., kSlowReleaseMs = 200.;
    static constexpr double kSmoothMs = 5.;
    static constexpr float kRangeDb = 12.f;  // each control spans +-12 dB
    static constexpr float kAttackSpanDb = 24.f; // fast-over-slow difference at which the attack control is at full weight
    static constexpr float kSustainSpanDb = 6.f; // difference at which the sustain control has faded out entirely
    static constexpr float kFloor = 1e-6f;   // -120 dBFS, keeps the dB ratio finite

    void prepare(const ws::Setup &s) {
        const double rate = std::max(1000., s.sample_rate());
        const auto coef = [rate](double ms) { return float(std::exp(-1. / (ms * .001 * rate))); };
        fast_attack_ = coef(kFastAttackMs);
        fast_release_ = coef(kFastReleaseMs);
        slow_attack_ = coef(kSlowAttackMs);
        slow_release_ = coef(kSlowReleaseMs);
        smooth_ = coef(kSmoothMs);
        reset();
    }
    void reset() {
        fast_ = slow_ = 0.f;
        primed_ = false;
        for (float &v : smoothed_) v = 0.f;
    }
    static float finite(float v) { return std::isfinite(v) ? v : 0.f; }
    void process(ws::Block &b) {
        auto lout = b.out(0), rout = b.out(1);
        lout.set_channels(1);
        rout.set_channels(1);
        lout.mark_constant(false);
        rout.mark_constant(false);
        const bool right_connected = b.in(1).connected();
        if (!primed_) {
            for (uint32_t k = 0; k < COUNT; ++k) smoothed_[k] = target(b, k, 0);
            primed_ = true;
        }
        for (uint32_t i = 0; i < b.frames(); ++i) {
            for (uint32_t k = 0; k < COUNT; ++k) {
                const float t = target(b, k, i);
                smoothed_[k] = t + smooth_ * (smoothed_[k] - t);
                if (std::fabs(smoothed_[k] - t) < 1e-7f) smoothed_[k] = t;
            }
            const float l = b.in(0).value(0, i);
            const float r = right_connected ? b.in(1).value(0, i) : l;
            const float fl = finite(l), fr = finite(r);
            // Linked detector: both channels share one gain.
#ifdef __EMSCRIPTEN__
            // A floor at -360 dB. In silence the two followers would otherwise decay into denormal numbers, which
            // WebAssembly can't flush to zero (the desktop engine does) and which are very slow.
            const float x = std::min(1e6f, std::max(std::fabs(fl), std::fabs(fr))) + 1e-18f;
#else
            const float x = std::min(1e6f, std::max(std::fabs(fl), std::fabs(fr)));
#endif
            fast_ = x + (x > fast_ ? fast_attack_ : fast_release_) * (fast_ - x);
            slow_ = x + (x > slow_ ? slow_attack_ : slow_release_) * (slow_ - x);
            const float diff_db = 20.f * std::log10((fast_ + kFloor) / (slow_ + kFloor));
            const float attack_w = std::clamp(diff_db / kAttackSpanDb, 0.f, 1.f);
            const float sustain_w = 1.f - std::clamp(diff_db / kSustainSpanDb, 0.f, 1.f);
            const float gain_db = kRangeDb * (smoothed_[ATTACK] * attack_w + smoothed_[SUSTAIN] * sustain_w) +
                                  smoothed_[OUTPUT];
            const float gain = gain_db == 0.f ? 1.f : std::exp(gain_db * 0.11512925464970229f); // 10^(dB/20)
            lout.ch(0)[i] = finite(l * gain);
            rout.ch(0)[i] = finite(r * gain);
        }
    }

private:
    static float target(ws::Block &b, uint32_t k, uint32_t i) {
        const float v = finite(b.param(k).value(0, i));
        return k == OUTPUT ? std::clamp(v, -24.f, 24.f) : std::clamp(v, -1.f, 1.f);
    }
    float fast_attack_ = 0.f, fast_release_ = 0.f, slow_attack_ = 0.f, slow_release_ = 0.f, smooth_ = 0.f;
    float fast_ = 0.f, slow_ = 0.f;
    float smoothed_[COUNT]{};
    bool primed_ = false;
};
} // namespace transient_shaper

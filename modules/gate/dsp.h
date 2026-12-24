// SPDX-License-Identifier: GPL-3.0-only
// Gate / downward expander (MIX-4, A260, proposal 0038 section 3.4). Original code; see DESIGN.md.
#pragma once
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace gate {
enum Param : uint8_t { THRESHOLD, RANGE, ATTACK, HOLD, RELEASE, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct Gate {
    static constexpr ws::Info info{"essentials.gate", "Gate", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("sidechain", "Sidechain", WS2_AUDIO, WS2_SUM, 0.f, nullptr)};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("gate", "Gate", WS2_GATE, WS2_POLY, 0.f, nullptr)};
    static constexpr std::array params{
        ws::param("threshold", "Threshold", -80.f, 0.f, -50.f, "dB", kMod, WS2_LINEAR, 0),
        ws::param("range", "Range", 0.f, 80.f, 80.f, "dB", kMod, WS2_LINEAR, 1),
        ws::param("attack", "Attack", 0.1f, 50.f, 1.f, "ms", kMod, WS2_LOG, 2),
        ws::param("hold", "Hold", 0.f, 500.f, 20.f, "ms", kMod, WS2_LINEAR, 3),
        ws::param("release", "Release", 5.f, 2000.f, 100.f, "ms", kMod, WS2_LOG, 4)};

    void prepare(const ws::Setup &s) {
        rate_ = s.sample_rate();
        env_release_ = float(std::exp(-1.0 / (kDetectorReleaseMs * .001 * rate_)));
        smooth_ = float(1.0 - std::exp(-1.0 / (kSmoothMs * .001 * rate_)));
        last_attack_ms_ = last_release_ms_ = -1.f; // Force the coefficient recompute.
        reset();
    }
    void reset() {
        env_ = 0.f;
        gain_db_ = 0.f;
        thr_db_ = 0.f;
        range_db_ = 0.f;
        hold_left_ = 0;
        open_ = false;
        primed_ = false;
    }
    void process(ws::Block &b) {
        auto lout = b.out(0), rout = b.out(1), gout = b.out(2);
        for (auto *o : {&lout, &rout, &gout}) {
            o->set_channels(1);
            o->mark_constant(false);
        }
        const bool right_connected = b.in(1).connected();
        const bool side_connected = b.in(2).connected();
        const float rate = float(rate_);
        const uint32_t frames = b.frames();
        if (!primed_) { // The first block starts closed, at the closed gain, with no ramp from 0 dB.
            thr_db_ = clean(b.param(THRESHOLD).value(0, 0), -80.f, 0.f);
            range_db_ = clean(b.param(RANGE).value(0, 0), 0.f, 80.f);
            gain_db_ = -range_db_;
            primed_ = true;
        }
        for (uint32_t i = 0; i < frames; ++i) {
            const float l = finite(b.in(0).value(0, i));
            const float r = right_connected ? finite(b.in(1).value(0, i)) : l;
            const float det = side_connected ? std::fabs(finite(b.in(2).value(0, i)))
                                             : std::max(std::fabs(l), std::fabs(r));
            // Parameters: threshold and range are smoothed (5 ms); times set coefficients when they change.
            thr_db_ += (clean(b.param(THRESHOLD).value(0, i), -80.f, 0.f) - thr_db_) * smooth_;
            const float range_target = clean(b.param(RANGE).value(0, i), 0.f, 80.f);
            range_db_ += (range_target - range_db_) * smooth_;
            if (std::fabs(range_target - range_db_) < 1e-4f) range_db_ = range_target;
            const float attack_ms = clean(b.param(ATTACK).value(0, i), .1f, 50.f);
            const float release_ms = clean(b.param(RELEASE).value(0, i), 5.f, 2000.f);
            if (attack_ms != last_attack_ms_) {
                last_attack_ms_ = attack_ms;
                attack_a_ = float(std::exp(-1.0 / (double(attack_ms) * .001 * rate_)));
            }
            if (release_ms != last_release_ms_) {
                last_release_ms_ = release_ms;
                release_a_ = float(std::exp(-1.0 / (double(release_ms) * .001 * rate_)));
            }
            const float hold_ms = clean(b.param(HOLD).value(0, i), 0.f, 500.f);

            // Peak detector: instant attack, 20 ms release (hides the zero crossings of a sine).
#ifdef __EMSCRIPTEN__
            // A floor at -360 dB. In silence the peak follower would otherwise decay into denormal numbers, which
            // WebAssembly can't flush to zero (the desktop engine does) and which are very slow.
            env_ = std::max(det + 1e-18f, env_ * env_release_);
#else
            env_ = std::max(det, env_ * env_release_);
#endif
            const float open_level = std::exp(thr_db_ * kLn10Over20);
            const float close_level = open_level * kHysteresis;
            if (env_ >= open_level) {
                open_ = true;
                hold_left_ = uint32_t(hold_ms * .001f * rate + .5f);
            } else if (open_) {
                if (env_ >= close_level) hold_left_ = uint32_t(hold_ms * .001f * rate + .5f);
                else if (hold_left_ > 0) --hold_left_;
                else open_ = false;
            }
            // Gain in dB, one pole toward 0 dB (open) or -range (closed): attack opens, release closes.
            const float target = open_ ? 0.f : -range_db_;
            const float a = target > gain_db_ ? attack_a_ : release_a_;
            gain_db_ = target + (gain_db_ - target) * a;
            if (std::fabs(gain_db_ - target) < 1e-3f) gain_db_ = target;
            const float g = gain_db_ == 0.f ? 1.f : std::exp(gain_db_ * kLn10Over20);
            lout.ch(0)[i] = l * g;
            rout.ch(0)[i] = r * g;
            gout.ch(0)[i] = open_ ? 1.f : 0.f;
        }
    }

  private:
    static constexpr double kDetectorReleaseMs = 20.0, kSmoothMs = 5.0;
    static constexpr float kLn10Over20 = .115129254649702f;
    static constexpr float kHysteresis = .501187234f; // 10^(-6/20): the close level sits 6 dB under the open level.
    static float finite(float x) { return std::isfinite(x) ? x : 0.f; }
    static float clean(float x, float lo, float hi) { return std::isfinite(x) ? std::clamp(x, lo, hi) : lo; }
    double rate_ = 48000.0;
    float env_ = 0, gain_db_ = 0, thr_db_ = 0, range_db_ = 0, env_release_ = 0, smooth_ = 0;
    float attack_a_ = 0, release_a_ = 0, last_attack_ms_ = -1, last_release_ms_ = -1;
    uint32_t hold_left_ = 0;
    bool open_ = false, primed_ = false;
};
} // namespace gate

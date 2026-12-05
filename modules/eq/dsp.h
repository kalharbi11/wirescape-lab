// SPDX-License-Identifier: GPL-3.0-only
// essentials.eq (A260, proposal 0038 section 3.1). The descriptor is the MIX-0 one, unchanged.
// Three RBJ cookbook biquads (see DESIGN.md) in double precision, then output gain.
#pragma once
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace eq {
enum Param : uint8_t { LOW_FREQ, LOW_GAIN, MID_FREQ, MID_GAIN, MID_Q, HIGH_FREQ, HIGH_GAIN, OUTPUT, COUNT };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;

struct Eq {
    static constexpr ws::Info info{"essentials.eq", "EQ", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_SUM, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_SUM, 0.f, "stereo")};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo")};
    static constexpr std::array params{
        ws::param("low_freq", "Low Freq", 20.f, 1000.f, 100.f, "Hz", kMod, WS2_LOG, 0),
        ws::param("low_gain", "Low Gain", -18.f, 18.f, 0.f, "dB", kMod, WS2_LINEAR, 1),
        ws::param("mid_freq", "Mid Freq", 100.f, 10000.f, 1000.f, "Hz", kMod, WS2_LOG, 2),
        ws::param("mid_gain", "Mid Gain", -18.f, 18.f, 0.f, "dB", kMod, WS2_LINEAR, 3),
        ws::param("mid_q", "Mid Q", 0.3f, 8.f, 0.7f, "", kMod, WS2_LOG, 4),
        ws::param("high_freq", "High Freq", 1000.f, 20000.f, 8000.f, "Hz", kMod, WS2_LOG, 5),
        ws::param("high_gain", "High Gain", -18.f, 18.f, 0.f, "dB", kMod, WS2_LINEAR, 6),
        ws::param("output", "Output", -24.f, 24.f, 0.f, "dB", kMod, WS2_LINEAR, 7)};

    void prepare(const ws::Setup &s) {
        rate_ = s.sample_rate() > 0.0 ? s.sample_rate() : 48000.0;
        // One-pole smoothing, 5 ms time constant at every rate.
        smooth_ = 1.0 - std::exp(-1.0 / (0.005 * rate_));
        reset();
    }
    void reset() {
        primed_ = false;
        raw_.fill(std::numeric_limits<float>::quiet_NaN());
        for (auto &b : band_) b = {};
        for (auto &c : chan_)
            for (auto &z : c) z = {};
        gain_ = 1.0;
    }
    // How many times a band's coefficients (or the output gain) were recomputed. For tests.
    uint32_t coefficient_updates() const { return updates_; }

    void process(ws::Block &b) {
        auto lout = b.out(0), rout = b.out(1);
        lout.set_channels(1);
        rout.set_channels(1);
        lout.mark_constant(false);
        rout.mark_constant(false);
        const bool right_connected = b.in(1).connected();
        float *const ol = lout.ch(0);
        float *const orr = rout.ch(0);
        if (settled(b)) { // every band at exactly 0 dB, output 0 dB, nothing moving: exact passthrough
            bypass(0, b.in(0).ch(0), ol, b.frames());
            if (right_connected) bypass(1, b.in(1).ch(0), orr, b.frames());
            else bypass(1, b.in(0).ch(0), orr, b.frames());
            return;
        }
        for (uint32_t i = 0; i < b.frames(); ++i) {
            bool dirty[4] = {!primed_, !primed_, !primed_, !primed_};
            for (uint32_t k = 0; k < COUNT; ++k) {
                const float raw = b.param(k).value(0, i);
                if (raw != raw_[k]) { // NaN compares unequal: a non-finite value is re-sanitised each time.
                    raw_[k] = raw;
                    target_[k] = to_domain(k, raw);
                }
                if (!primed_) cur_[k] = target_[k];
                else if (cur_[k] != target_[k]) {
                    cur_[k] += smooth_ * (target_[k] - cur_[k]);
                    if (std::fabs(target_[k] - cur_[k]) < 1e-5) cur_[k] = target_[k]; // snap: exact 0 dB bypass
                    dirty[band_of(k)] = true;
                }
            }
            primed_ = true;
            if (dirty[0]) update_low();
            if (dirty[1]) update_mid();
            if (dirty[2]) update_high();
            if (dirty[3]) update_output();

            const float xl = finite(b.in(0).value(0, i));
            const float xr = right_connected ? finite(b.in(1).value(0, i)) : xl;
            ol[i] = tick(0, xl);
            orr[i] = tick(1, xr);
        }
    }

  private:
    struct Biquad { // direct form I: y = b0 x + b1 x1 + b2 x2 - a1 y1 - a2 y2
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        bool active = false;
    };
    struct Z { double x1 = 0, x2 = 0, y1 = 0, y2 = 0; }; // history of this band's input and output
    static constexpr double kPi = 3.14159265358979323846;

    static float finite(float x) { return std::isfinite(x) ? x : 0.f; }

    // True when the whole block is an exact bypass: primed, every parameter block-constant and equal
    // to the raw value already applied, smoothing finished, every band off and unity output gain.
    // The per-sample loop would then only copy the input, so the block takes the cheap path instead.
    bool settled(ws::Block &b) const {
        if (!primed_ || gain_ != 1.0 || band_[0].active || band_[1].active || band_[2].active) return false;
        for (uint32_t k = 0; k < COUNT; ++k) {
            const auto p = b.param(k);
            if (!p.constant() || !(p.value(0, 0) == raw_[k]) || cur_[k] != target_[k]) return false;
        }
        return true;
    }
    // Bypassed copy of one channel. The history ends exactly as the per-sample loop leaves it: in
    // bypass every band's input and output equal the channel input, so switching a band on stays seamless.
    void bypass(uint32_t ch, ws::Channel in, float *out, uint32_t frames) {
        for (uint32_t i = 0; i < frames; ++i) out[i] = finite(in[i]);
        if (!frames) return;
        const double last = out[frames - 1];
        for (auto &z : chan_[ch]) {
            if (frames > 1) z.x2 = z.y2 = out[frames - 2];
            else z.x2 = z.x1, z.y2 = z.y1;
            z.x1 = z.y1 = last;
        }
    }
    static uint32_t band_of(uint32_t k) { return k <= LOW_GAIN ? 0 : k <= MID_Q ? 1 : k <= HIGH_GAIN ? 2 : 3; }
    // Smoothing domain: log frequency, dB gain, log Q. Non-finite or out-of-range values clamp to the range.
    static double to_domain(uint32_t k, float raw) {
        const auto &p = params[k];
        const double v = std::isfinite(raw) ? std::clamp(double(raw), double(p.minimum), double(p.maximum)) : double(p.initial);
        return (k == LOW_FREQ || k == MID_FREQ || k == HIGH_FREQ || k == MID_Q) ? std::log(v) : v;
    }
    double frequency(uint32_t k) const { return std::min(std::exp(cur_[k]), 0.45 * rate_); }

    void update_low() {
        ++updates_;
        auto &q = band_[0];
        const double db = cur_[LOW_GAIN];
        q.active = db != 0.0;
        if (!q.active) return;
        const double A = std::pow(10.0, db / 40.0), w = 2.0 * kPi * frequency(LOW_FREQ) / rate_;
        const double c = std::cos(w), alpha = std::sin(w) / 2.0 * std::sqrt(2.0); // S = 1
        const double t = 2.0 * std::sqrt(A) * alpha;
        const double a0 = (A + 1) + (A - 1) * c + t;
        q.b0 = A * ((A + 1) - (A - 1) * c + t) / a0;
        q.b1 = 2 * A * ((A - 1) - (A + 1) * c) / a0;
        q.b2 = A * ((A + 1) - (A - 1) * c - t) / a0;
        q.a1 = -2 * ((A - 1) + (A + 1) * c) / a0;
        q.a2 = ((A + 1) + (A - 1) * c - t) / a0;
    }
    void update_mid() {
        ++updates_;
        auto &q = band_[1];
        const double db = cur_[MID_GAIN];
        q.active = db != 0.0;
        if (!q.active) return;
        const double A = std::pow(10.0, db / 40.0), w = 2.0 * kPi * frequency(MID_FREQ) / rate_;
        const double c = std::cos(w), alpha = std::sin(w) / (2.0 * std::exp(cur_[MID_Q]));
        const double a0 = 1 + alpha / A;
        q.b0 = (1 + alpha * A) / a0;
        q.b1 = -2 * c / a0;
        q.b2 = (1 - alpha * A) / a0;
        q.a1 = -2 * c / a0;
        q.a2 = (1 - alpha / A) / a0;
    }
    void update_high() {
        ++updates_;
        auto &q = band_[2];
        const double db = cur_[HIGH_GAIN];
        q.active = db != 0.0;
        if (!q.active) return;
        const double A = std::pow(10.0, db / 40.0), w = 2.0 * kPi * frequency(HIGH_FREQ) / rate_;
        const double c = std::cos(w), alpha = std::sin(w) / 2.0 * std::sqrt(2.0); // S = 1
        const double t = 2.0 * std::sqrt(A) * alpha;
        const double a0 = (A + 1) - (A - 1) * c + t;
        q.b0 = A * ((A + 1) + (A - 1) * c + t) / a0;
        q.b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0;
        q.b2 = A * ((A + 1) + (A - 1) * c - t) / a0;
        q.a1 = 2 * ((A - 1) - (A + 1) * c) / a0;
        q.a2 = ((A + 1) - (A - 1) * c - t) / a0;
    }
    void update_output() {
        ++updates_;
        gain_ = cur_[OUTPUT] == 0.0 ? 1.0 : std::pow(10.0, cur_[OUTPUT] / 20.0);
    }
    float tick(uint32_t ch, float in) {
        double y = in;
        for (uint32_t k = 0; k < 3; ++k) {
            const Biquad &q = band_[k];
            Z &z = chan_[ch][k];
            const double x = y;
            if (q.active) {
                y = q.b0 * x + q.b1 * z.x1 + q.b2 * z.x2 - q.a1 * z.y1 - q.a2 * z.y2;
                if (std::fabs(y) < 1e-30) y = 0; // no denormals in the recursion
            }
            // A bypassed band keeps its history equal to the signal, so switching it on is seamless.
            z.x2 = z.x1;
            z.x1 = x;
            z.y2 = z.y1;
            z.y1 = y;
        }
        if (gain_ != 1.0) y *= gain_;
        if (!(std::fabs(y) <= 3.0e38)) { // overflow of a float, or NaN: clear this channel's state
            for (auto &z : chan_[ch]) z = {};
            return 0.f;
        }
        return float(y);
    }

    double rate_ = 48000.0, smooth_ = 0.0, gain_ = 1.0;
    bool primed_ = false;
    uint32_t updates_ = 0;
    std::array<float, COUNT> raw_{};
    std::array<double, COUNT> target_{}, cur_{};
    std::array<Biquad, 3> band_{};
    std::array<std::array<Z, 3>, 2> chan_{};
};
} // namespace eq

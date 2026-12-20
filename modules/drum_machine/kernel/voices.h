// SPDX-License-Identifier: GPL-3.0-only
// Drum Machine kernel: the drum voices. Plain C++17, no SDK dependency (core2-ready).
// Original code written from published synthesis theory; see DESIGN.md "Sources" for the recipes
// (Werner/Abel/Smith TR-808 papers, Sound on Sound "Synth Secrets", the Plaits/DaisySP drum designs
// read as references, MIT). No code was copied.
#pragma once
#include "util.h"
#include <array>

namespace drum {

enum class Kind : uint8_t {
    Kick, Snare, Clap, ClosedHat, OpenHat, Cymbal,
    // Model 1/2 models, in the order of the `model` parameter.
    Tom, Conga, Rim, Cowbell, Clave, Fm, Metal
};
constexpr uint32_t kModelCount = 7;
inline Kind model_kind(uint32_t model) noexcept {
    return static_cast<Kind>(static_cast<uint32_t>(Kind::Tom) + std::min(model, kModelCount - 1));
}

// Everything a voice needs at the moment of a hit. Values are real parameter units
// (tune in semitones, decay in seconds T60, the rest 0..1). `gain` is the hit's velocity factor.
struct Hit {
    float tune = 0, decay = 0.3f, tone = 0.5f, attack = 0.4f, sweep = 0.5f, snappy = 0.6f;
    float accent = 0;      // 0..1: how hard this hit is accented (step accent x global Accent)
    float gain = 1;        // velocity: random level and accent, applied by the voice
    uint32_t seed = 1;     // per-hit noise and phase seed
};

// The six-oscillator metallic bank. Frequencies: the set widely published for the TR-808 hat and
// cymbal oscillators (Werner/Abel/Smith, ICMC-SMC 2014). Band-limited squares (polyBLEP).
constexpr float kBank808[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};
// Inharmonic ratios used for the Metal model (a gong/bell-like spread, read from Plaits' hi-hat).
constexpr float kBankMetal[6] = {1.f, 1.304f, 1.466f, 1.787f, 1.932f, 2.536f};

class Voice {
public:
    void prepare(float rate) noexcept { rate_ = rate; clear(); }
    void clear() noexcept {
        const float r = rate_;
        *this = Voice{};
        rate_ = r;
    }
    bool active() const noexcept { return active_; }
    Kind kind() const noexcept { return kind_; }

    void trigger(Kind kind, const Hit &h) noexcept {
        // De-click: the old sound's last value fades out over 3 ms instead of jumping to the new hit.
        tail_ = active_ ? last_ : 0.f;
        tail_step_ = tail_ / (0.003f * rate_);
        kind_ = kind;
        active_ = true;
        choke_ = 1.f; choke_coef_ = 1.f;
        gain_ = h.gain;
        noise_.seed(h.seed);
        age_ = 0;
        f1_.clear(); f2_.clear(); f3_.clear();
        env_ = env2_ = aux_env_ = 0.f; env2_coef_ = 0.f; attack_ = 1.f; attack_inc_ = 1.f;
        const float a = clamp01(h.accent);
        const float tone = clamp01(h.tone + 0.15f * a);
        const float decay = std::max(h.decay, 0.005f);
        switch (kind) {
            case Kind::Kick: start_kick(h, tone, decay, a); break;
            case Kind::Snare: start_snare(h, tone, decay, a); break;
            case Kind::Clap: start_clap(h, tone, decay); break;
            case Kind::ClosedHat: case Kind::OpenHat: case Kind::Cymbal: start_hat(h, kind, tone, decay); break;
            case Kind::Tom: case Kind::Conga: case Kind::Rim: case Kind::Clave: start_hit(h, kind, tone, decay, a); break;
            case Kind::Cowbell: start_cowbell(h, tone, decay); break;
            case Kind::Fm: start_fm(h, tone, decay, a); break;
            case Kind::Metal: start_metal(h, tone, decay); break;
        }
    }
    // Closed hat cuts the open hat: a 2 ms fade.
    void choke() noexcept { if (active_) choke_coef_ = tau_coef(0.002f, rate_); }

    float tick() noexcept {
        if (!active_) return tick_tail();
        float y = 0;
        switch (kind_) {
            case Kind::Kick: y = tick_kick(); break;
            case Kind::Snare: y = tick_snare(); break;
            case Kind::Clap: y = tick_clap(); break;
            case Kind::ClosedHat: case Kind::OpenHat: case Kind::Cymbal: y = tick_hat(); break;
            case Kind::Tom: case Kind::Conga: case Kind::Rim: case Kind::Clave: y = tick_hit(); break;
            case Kind::Cowbell: y = tick_cowbell(); break;
            case Kind::Fm: y = tick_fm(); break;
            case Kind::Metal: y = tick_metal(); break;
        }
        choke_ *= choke_coef_;
        y *= gain_ * choke_;
        // DC blocker (about 8 Hz): an asymmetric first cycle leaves no offset.
        const float dc = y - dc_x_ + dc_r() * dc_y_;
        dc_x_ = y; dc_y_ = dc;
        ++age_;
        if (env_ < 1e-4f && env2_ < 1e-4f && aux_env_ < 1e-4f && age_ > 64) active_ = false;
        if (choke_ < 1e-4f) active_ = false;
        last_ = dc + tail();
        return last_;
    }

private:
    float dc_r() const noexcept { return 1.f - kTwoPi * 8.f / rate_; }
    float tail() noexcept {
        if (tail_ == 0.f) return 0.f;
        const float v = tail_;
        tail_ = std::fabs(tail_) <= std::fabs(tail_step_) ? 0.f : tail_ - tail_step_;
        return v;
    }
    float tick_tail() noexcept {
        if (tail_ == 0.f && dc_y_ == 0.f) return 0.f;
        const float dc = -dc_x_ + dc_r() * dc_y_;  // let the DC blocker settle to zero
        dc_x_ = 0; dc_y_ = std::fabs(dc) < 1e-7f ? 0.f : dc;
        last_ = dc_y_ + tail();
        return last_;
    }
    float sine(float &phase, float hz) noexcept {
        phase += hz / rate_;
        phase -= std::floor(phase);
        return std::sin(kTwoPi * phase);
    }

    // --- Kick: swept sine (808/909 bridged-T and VCO designs reduced to a pitch envelope), a curved
    // "(1 + x) e^-x" amplitude envelope that holds before it falls, a band-passed noise click, a
    // tone low-pass and a little body saturation.
    void start_kick(const Hit &h, float tone, float decay, float a) {
        base_ = 50.f * semitones(h.tune);
        const float s = clamp01(h.sweep + 0.15f * a);
        sweep_ratio_ = 6.f * s;               // start at up to 7x the base pitch
        sweep_env_ = 1.f;
        sweep_coef_ = tau_coef(0.006f + 0.03f * s, rate_);
        phase_ = 0.f;
        env_ = env2_ = 1.f; x_ = 0.f; dx_ = 9.23f / (decay * rate_);
        env_coef_ = std::exp(-dx_);
        click_ = clamp01(h.attack + 0.3f * a) * 2.2f;
        aux_env_ = 1.f; aux_coef_ = tau_coef(0.0012f, rate_);
        f1_.set(3000.f, 0.7f, rate_);                        // click band
        f2_.set(80.f * std::exp2(tone * 7.5f), 0.707f, rate_);  // tone low-pass, 80 Hz..14.5 kHz
        shape_ = 1.f + 2.f * tone;
        shape_norm_ = 1.f / soft(shape_);
    }
    float tick_kick() noexcept {
        const float hz = base_ * (1.f + sweep_ratio_ * sweep_env_);
        sweep_env_ *= sweep_coef_;
        const float body = soft(sine(phase_, hz) * shape_) * shape_norm_;
        // env_ = (1 + x) e^-x, with e^-x kept as a running product in env2_.
        x_ += dx_; env2_ *= env_coef_;
        env_ = env2_ * (1.f + x_);
        const float click = click_ * aux_env_ * f1_.bp(noise_.next());
        aux_env_ *= aux_coef_;
        return f2_.lp(body * env_ + click);
    }

    // --- Snare: two membrane modes (ratio 1 : 1.62) with a short pitch drop, plus white noise
    // through a high-pass and a tone low-pass ("snappy" = noise level), as in the 909 snare.
    void start_snare(const Hit &h, float tone, float decay, float a) {
        base_ = 180.f * semitones(h.tune);
        const float snappy = clamp01(h.snappy + 0.1f * a);
        phase_ = phase2_ = 0.f;
        sweep_env_ = 1.f; sweep_coef_ = tau_coef(0.01f, rate_);
        env_ = 1.f; env_coef_ = t60_coef(0.6f * decay, rate_);        // body
        env2_ = 1.f; env2_coef_ = t60_coef(decay, rate_);             // noise
        mode2_ = 0.35f + 0.4f * tone;
        body_gain_ = 1.f - 0.45f * snappy;
        noise_gain_ = 1.3f * snappy;
        f1_.set(1200.f, 0.6f, rate_);                                  // noise high-pass
        f2_.set(3500.f * std::exp2(tone * 2.f), 0.6f, rate_);          // noise colour 3.5..14 kHz
    }
    float tick_snare() noexcept {
        const float drop = 1.f + 0.22f * sweep_env_;
        sweep_env_ *= sweep_coef_;
        const float body = (sine(phase_, base_ * drop) + mode2_ * sine(phase2_, base_ * 1.62f * drop)) * env_;
        env_ *= env_coef_;
        const float n = f2_.lp(f1_.hp(noise_.next())) * env2_;
        env2_ *= env2_coef_;
        return soft((body * body_gain_ * 0.7f + n * noise_gain_) * 1.1f);
    }

    // --- Clap: band-passed noise, four quick bursts (spacing varies a little per hit) then a tail.
    void start_clap(const Hit &h, float tone, float decay) {
        f1_.set(800.f * std::exp2(tone * 1.8f), 1.2f, rate_);  // 0.8..2.8 kHz
        f2_.set(400.f, 0.7f, rate_);
        const float gap = 0.0095f + 0.003f * float(h.seed & 0xffu) / 255.f;
        for (uint32_t b = 0; b < 4; ++b)
            burst_at_[b] = uint32_t(float(b) * gap * (1.f + 0.12f * float((h.seed >> (8 + 4 * b)) & 0xfu) / 15.f) * rate_);
        burst_ = 0;
        aux_env_ = 0.f; aux_coef_ = tau_coef(0.0022f, rate_);
        env_ = 0.f; env_coef_ = t60_coef(decay, rate_);
        env2_ = 1.f;  // keeps the voice alive until the tail starts
    }
    float tick_clap() noexcept {
        if (burst_ < 4 && age_ >= burst_at_[burst_]) {
            aux_env_ = 1.f;
            if (++burst_ == 4) { env_ = 1.f; env2_ = 0.f; }
        }
        const float e = 0.9f * aux_env_ + 0.75f * env_;
        aux_env_ *= aux_coef_;
        env_ *= env_coef_;
        const float n = f2_.hp(f1_.bp(noise_.next()));
        return soft(n * e * 1.6f);
    }

    // --- Hats and cymbal: six band-limited squares (808 set) plus noise, band-pass then high-pass.
    void start_hat(const Hit &h, Kind kind, float tone, float decay) {
        const float scale = semitones(h.tune) * (kind == Kind::Cymbal ? 1.25f : 1.f);
        for (uint32_t i = 0; i < 6; ++i) {
            bank_[i].inc = std::min(kBank808[i] * scale / rate_, 0.45f);
            bank_[i].phase = float((h.seed >> (i * 5)) & 31u) / 32.f;
        }
        if (kind == Kind::Cymbal) {
            noise_mix_ = 0.35f;
            f1_.set(3500.f * std::exp2(tone * 1.4f), 0.6f, rate_);
            f2_.set(3000.f * std::exp2(tone * 0.8f), 0.7f, rate_);
            env_ = 0.6f; env_coef_ = t60_coef(decay, rate_);
            env2_ = 0.4f; env2_coef_ = t60_coef(0.2f * decay, rate_);
            attack_ = 0.f; attack_inc_ = 1.f / (0.002f * rate_);
        } else {
            noise_mix_ = 0.12f + 0.1f * (1.f - tone);
            f1_.set(6500.f * std::exp2(tone * 0.9f), 0.9f, rate_);   // 6.5..12 kHz
            f2_.set(6000.f * std::exp2(tone * 0.5f), 0.7f, rate_);
            env_ = 1.f; env_coef_ = t60_coef(decay, rate_);
            env2_ = 0.f; env2_coef_ = 0.f;
            attack_ = 0.f; attack_inc_ = 1.f / ((kind == Kind::OpenHat ? 0.0006f : 0.0002f) * rate_);
        }
    }
    float bank() noexcept {
        float s = 0;
        for (auto &o : bank_) s += o.tick();
        return s * (1.f / 6.f);
    }
    float tick_hat() noexcept {
        const float x = bank() + noise_mix_ * noise_.next();
        const float y = f2_.hp(f1_.bp(x));
        attack_ = std::min(1.f, attack_ + attack_inc_);
        const float e = (env_ + env2_) * attack_;
        env_ *= env_coef_; env2_ *= env2_coef_;
        return y * e * 3.f;
    }

    // --- Tom, Conga, Rim, Clave: swept sines with an inharmonic second partial and a noise strike.
    void start_hit(const Hit &h, Kind kind, float tone, float decay, float a) {
        const float s = clamp01(h.sweep + 0.1f * a);
        float b = 110.f, ratio2 = 1.5f, w2 = 0.15f, sweep_t = 0.02f + 0.04f * s;
        float depth = 1.5f * s, strike = 0.1f + 0.4f * tone, strike_hz = 2000.f, lp = 600.f * std::exp2(tone * 5.f);
        if (kind == Kind::Conga) { b = 330.f; ratio2 = 1.58f; w2 = 0.25f; sweep_t = 0.008f; depth = 0.6f * s;
                                   strike = 0.6f * tone; strike_hz = 2200.f; }
        if (kind == Kind::Rim) { b = 455.f; ratio2 = 3.67f; w2 = 0.8f; sweep_t = 0.004f; depth = 0.3f * s;
                                 strike = 0.3f + 0.5f * tone; strike_hz = 3500.f; lp = 4000.f * std::exp2(tone * 2.f); }
        if (kind == Kind::Clave) { b = 2500.f; ratio2 = 2.03f; w2 = 0.05f; sweep_t = 0.003f; depth = 0.2f * s;
                                   strike = 0.15f * tone; strike_hz = 5000.f; lp = 6000.f * std::exp2(tone * 1.5f); }
        base_ = b * semitones(h.tune);
        ratio2_ = ratio2; mode2_ = w2;
        sweep_ratio_ = depth; sweep_env_ = 1.f; sweep_coef_ = tau_coef(sweep_t, rate_);
        phase_ = phase2_ = 0.f;
        env_ = 1.f; env_coef_ = t60_coef(decay, rate_);
        env2_ = 1.f; env2_coef_ = t60_coef(decay * 0.35f, rate_);
        click_ = strike; aux_env_ = 1.f; aux_coef_ = tau_coef(kind == Kind::Conga ? 0.004f : 0.002f, rate_);
        f1_.set(strike_hz, 1.0f, rate_);
        f2_.set(lp, 0.707f, rate_);
        shape_ = kind == Kind::Rim ? 2.f : 1.2f;
        shape_norm_ = 1.f / soft(shape_);
    }
    float tick_hit() noexcept {
        const float hz = base_ * (1.f + sweep_ratio_ * sweep_env_);
        sweep_env_ *= sweep_coef_;
        float y = sine(phase_, hz) * env_ + mode2_ * sine(phase2_, hz * ratio2_) * env2_;
        env_ *= env_coef_; env2_ *= env2_coef_;
        y += click_ * aux_env_ * f1_.bp(noise_.next());
        aux_env_ *= aux_coef_;
        return f2_.lp(soft(y * shape_) * shape_norm_);
    }

    // --- Cowbell: two band-limited squares (540 : 800, the 808 pair) through a resonant band-pass,
    // a two-stage envelope (fast strike, slower ring), per Werner/Abel/Smith "More Cowbell".
    void start_cowbell(const Hit &h, float tone, float decay) {
        const float s = semitones(h.tune);
        bank_[0].inc = std::min(540.f * s / rate_, 0.45f);
        bank_[1].inc = std::min(800.f * s / rate_, 0.45f);
        bank_[0].phase = 0; bank_[1].phase = 0.37f;
        f1_.set(2640.f * std::exp2(tone - 0.5f) * std::sqrt(s), 3.f, rate_);
        f2_.set(600.f, 0.7f, rate_);
        env_ = 0.3f; env_coef_ = t60_coef(decay, rate_);
        env2_ = 0.7f; env2_coef_ = tau_coef(0.015f, rate_);
    }
    float tick_cowbell() noexcept {
        const float x = 0.5f * (bank_[0].tick() + bank_[1].tick());
        const float y = f2_.hp(f1_.bp(x)) * (env_ + env2_);
        env_ *= env_coef_; env2_ *= env2_coef_;
        return soft(y * 2.2f);
    }

    // --- FM: two-operator FM (Chowning 1973) with a decaying index. Tone sets an inharmonic ratio,
    // Sweep the index.
    void start_fm(const Hit &h, float tone, float decay, float a) {
        base_ = 220.f * semitones(h.tune);
        ratio2_ = 1.f + 3.51f * tone;
        index_ = 8.f * clamp01(h.sweep + 0.1f * a);
        aux_env_ = 1.f; aux_coef_ = t60_coef(0.03f + 0.4f * decay, rate_);
        phase_ = phase2_ = 0.f;
        env_ = 1.f; env_coef_ = t60_coef(decay, rate_);
    }
    float tick_fm() noexcept {
        const float m = sine(phase2_, base_ * ratio2_) * index_ * aux_env_;
        phase_ += base_ / rate_;
        phase_ -= std::floor(phase_);
        const float y = std::sin(kTwoPi * phase_ + m) * env_;
        env_ *= env_coef_; aux_env_ *= aux_coef_;
        return y;
    }

    // --- Metal: an inharmonic six-square bank through a resonant band-pass (gong/bell plate).
    void start_metal(const Hit &h, float tone, float decay) {
        const float b = 400.f * semitones(h.tune);
        for (uint32_t i = 0; i < 6; ++i) {
            bank_[i].inc = std::min(b * kBankMetal[i] / rate_, 0.45f);
            bank_[i].phase = float((h.seed >> (i * 5)) & 31u) / 32.f;
        }
        noise_mix_ = 0.3f * clamp01(h.sweep);
        f1_.set(1500.f * std::exp2(tone * 2.6f), 2.f, rate_);
        f2_.set(300.f, 0.7f, rate_);
        env_ = 1.f; env_coef_ = t60_coef(decay, rate_);
        attack_ = 0.f; attack_inc_ = 1.f / (0.0008f * rate_);
    }
    float tick_metal() noexcept {
        const float x = bank() + noise_mix_ * noise_.next();
        attack_ = std::min(1.f, attack_ + attack_inc_);
        const float y = f2_.hp(f1_.bp(x)) * env_ * attack_;
        env_ *= env_coef_;
        return soft(y * 2.5f);
    }

    float rate_ = 48000.f;
    Kind kind_ = Kind::Kick;
    bool active_ = false;
    uint32_t age_ = 0;
    float gain_ = 1, choke_ = 1, choke_coef_ = 1;
    float last_ = 0, tail_ = 0, tail_step_ = 0, dc_x_ = 0, dc_y_ = 0;
    // oscillators and envelopes
    float base_ = 50, phase_ = 0, phase2_ = 0, ratio2_ = 1.5f, mode2_ = 0, index_ = 0;
    float sweep_ratio_ = 0, sweep_env_ = 0, sweep_coef_ = 0;
    float env_ = 0, env_coef_ = 0, env2_ = 0, env2_coef_ = 0, x_ = 0, dx_ = 0;
    float aux_env_ = 0, aux_coef_ = 0, click_ = 0, attack_ = 1, attack_inc_ = 1;
    float shape_ = 1, shape_norm_ = 1, body_gain_ = 1, noise_gain_ = 1, noise_mix_ = 0;
    uint32_t burst_at_[4] = {}, burst_ = 0;
    std::array<BlepSquare, 6> bank_{};
    Svf f1_, f2_, f3_;
    Noise noise_;
};

}  // namespace drum

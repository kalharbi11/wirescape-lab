// SPDX-License-Identifier: GPL-3.0-only
// FM Voice kernel: one channel (one played voice) of essentials.fm_voice, in plain C++17 with no SDK, so it moves
// to Core 2 as it is. A channel owns two FM voices and alternates between them at each note-on, so the previous
// note's release rings on while the next one starts (as Plaits' six-op engine does). The adapter (dsp.h) turns
// pitch, gate and velocity CV into note_on/note_off and the knobs into Controls.
#pragma once
#include "fm/engine.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace fm_voice {

// The player controls in plain units. Every one is neutral at its default, so each patch plays as written.
struct Controls {
    float brightness = 0.0f; // -1..1: modulator levels, about +-18 dB
    float attack = 0.0f;     // -1..1: faster / slower attack (stage 1); above 0 also a minimum attack time
    float decay = 0.0f;      // -1..1: faster / slower decay (stages 2 and 3)
    float release = 0.0f;    // -1..1: shorter / longer release; above 0 also a minimum release time
    float detune = 0.0f;     // 0..1: extra spread between the operators, up to about 14 cents
    float feedback = 0.0f;   // -1..1: offset of the patch's feedback, up to 4 steps either way
    float velocity = 1.0f;   // 0..2: scales every operator's velocity sensitivity
    float vibrato = 0.0f;    // 0..1: added vibrato depth (like a mod wheel)
    float level_db = 0.0f;   // output level
};

constexpr float kVibratoHz = 5.4f;
constexpr float kMaxAttackFloorSeconds = 3.0f;
constexpr float kMaxReleaseFloorSeconds = 6.0f;

// Controls to the engine's per-render parameters (everything except gate, note and velocity).
inline void apply_controls(const Controls &c, float sample_rate, fm::Voice::Parameters &p) {
    p.brightness = std::clamp(c.brightness, -1.0f, 1.0f) * 24.0f;
    p.velocity_scale = std::clamp(c.velocity, 0.0f, 2.0f);
    p.feedback = std::clamp(c.feedback, -1.0f, 1.0f) * 4.0f;
    const float detune = std::clamp(c.detune, 0.0f, 1.0f);
    p.detune_cents = 14.0f * detune * detune;
    const float attack = std::clamp(c.attack, -1.0f, 1.0f);
    const float decay = std::clamp(c.decay, -1.0f, 1.0f);
    const float release = std::clamp(c.release, -1.0f, 1.0f);
    // Envelope increments are per 44.1 kHz sample scaled to the real rate; the cap is a whole stage's phase
    // per output sample, so 1 / (seconds * rate).
    p.shape.scale[0] = std::exp2(-3.0f * attack);
    p.shape.scale[1] = p.shape.scale[2] = std::exp2(-3.0f * decay);
    p.shape.scale[3] = std::exp2(-3.0f * release);
    p.shape.cap[0] = attack > 0.0f ? 1.0f / (kMaxAttackFloorSeconds * attack * attack * sample_rate) : 1e9f;
    p.shape.cap[1] = p.shape.cap[2] = 1e9f;
    p.shape.cap[3] = release > 0.0f ? 1.0f / (kMaxReleaseFloorSeconds * release * release * sample_rate) : 1e9f;
}

inline float soft_clip(float x) {
    if (x < -3.0f) return -1.0f;
    if (x > 3.0f) return 1.0f;
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

class Channel {
public:
    void init(const fm::Algorithms *algorithms, float sample_rate, uint32_t seed) {
        sample_rate_ = sample_rate;
        for (int v = 0; v < 2; ++v) {
            voice_[v].init(algorithms, sample_rate);
            lfo_[v].init(sample_rate, seed * 2u + uint32_t(v) + 1u);
            note_[v] = 60.0f;
            gain_[v] = 1.0f;
            velocity_[v] = 0.8f;
        }
        active_ = 0;
        gate_ = false;
        vibrato_phase_ = 0.0f;
    }
    // Starts a note. The other voice takes it when this one still sounds, so the old release rings on.
    void note_on(const fm::Patch *patch, float gain, float velocity, float note) {
        if (!voice_[active_].idle()) active_ ^= 1;
        voice_[active_].set_patch(patch);
        lfo_[active_].set(patch->modulations);
        lfo_[active_].reset();
        gain_[active_] = gain;
        velocity_[active_] = std::clamp(velocity, 0.0f, 1.0f);
        note_[active_] = note;
        // A voice that sounded is retriggered from its present level, and with its gate low for one render
        // so the engine sees the new edge.
        force_edge_[active_] = voice_[active_].gate();
        gate_ = true;
        // The voice not taking the note releases.
        // (Its gate goes low on the next render, since only the active voice follows gate_.)
    }
    void note_off() { gate_ = false; }
    bool gate() const { return gate_; }
    bool idle() const { return voice_[0].idle() && voice_[1].idle() && !gate_; }

    // Renders n <= fm::kMaxBlock frames into out (overwritten). note is the active voice's pitch (MIDI).
    void render(const Controls &c, float note, float *out, int n) {
        std::fill(out, out + n, 0.0f);
        if (idle()) return;
        fm::Voice::Parameters p;
        apply_controls(c, sample_rate_, p);
        const float vibrato = std::clamp(c.vibrato, 0.0f, 1.0f);
        vibrato_phase_ += kVibratoHz * float(n) / sample_rate_;
        vibrato_phase_ -= std::floor(vibrato_phase_);
        const float vibrato_octaves = vibrato * vibrato * 0.05f * std::sin(6.2831853f * vibrato_phase_);
        const float level = std::pow(10.0f, c.level_db / 20.0f) * 0.25f;
        note_[active_] = note;
        for (int v = 0; v < 2; ++v) {
            if (voice_[v].idle() && !(v == active_ && gate_)) continue;
            lfo_[v].step(float(n));
            p.note = note_[v];
            p.velocity = velocity_[v];
            p.pitch_mod = lfo_[v].pitch_mod() + vibrato_octaves;
            p.amp_mod = lfo_[v].amp_mod();
            p.gate = v == active_ && gate_ && !force_edge_[v];
            force_edge_[v] = false;
            std::fill(mix_, mix_ + n, 0.0f);
            voice_[v].render(p, mix_, temp_, size_t(n));
            const float g = level * gain_[v];
            for (int i = 0; i < n; ++i) out[i] += mix_[i] * g;
        }
        for (int i = 0; i < n; ++i) out[i] = soft_clip(out[i]);
    }

private:
    fm::Voice voice_[2] = {};
    fm::Lfo lfo_[2] = {};
    float note_[2] = {60.0f, 60.0f}, gain_[2] = {1.0f, 1.0f}, velocity_[2] = {0.8f, 0.8f};
    bool force_edge_[2] = {false, false};
    int active_ = 0;
    bool gate_ = false;
    float sample_rate_ = 48000.0f, vibrato_phase_ = 0.0f;
    float temp_[2 * fm::kMaxBlock] = {}, mix_[fm::kMaxBlock] = {};
};

} // namespace fm_voice

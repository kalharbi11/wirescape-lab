// SPDX-License-Identifier: GPL-3.0-only
// essentials.acid_voice: a monophonic acid bassline voice with no sequencer. This file is the SDK adapter (layer 2
// in core2 terms: it becomes core2's module.cpp); the sound is the kernel in dsp/acid.h, which includes only the
// standard library. The adapter reads pitch, gate, trigger, accent, slide and velocity per channel, finds note
// starts sample-accurately, decides accent and slide for each note, hands the knobs to the kernel and owns the
// memory. DESIGN.md has the rules for accent and slide and why.
#pragma once
#include "wirescape_sdk.h"
#include "dsp/acid.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace acid_voice {
// IDs, order and meaning are permanent once on main.
enum Param : uint32_t { WAVEFORM, CUTOFF, RESONANCE, ENV_MOD, DECAY, ACCENT, SLIDE_TIME, LEVEL, TUNE, TRANSPOSE,
                        ACCENT_DECAY, ATTACK, ACCENT_ATTACK, AMP_DECAY, FB_HIGHPASS, SLIDE_MODE, COUNT };
enum Input : uint32_t { IN_PITCH, IN_GATE, IN_ACCENT, IN_SLIDE, IN_VELOCITY, IN_TRIGGER, IN_COUNT };
enum SlideMode : int { SLIDE_AUTO, SLIDE_LEGATO, SLIDE_THIS_NOTE, kSlideModes };

constexpr float kHigh = .5f, kLow = .25f;            // gate, trigger, accent and slide thresholds (Schmitt)
constexpr float kPitchJump = 1.f / 48.f;             // a single-sample pitch step bigger than 25 cents is a new note
constexpr float kTriggerNoteSeconds = .2f;           // a trigger with no gate cable plays a note this long
constexpr float kSlideWindowSeconds = .03f;          // a slide may bridge a gate that dropped for up to this long
constexpr float kTinyGapSeconds = .002f;             // a gate drop this short does not break legato
constexpr int kSubBlock = 16;                        // knobs and pitch are read every 16 samples
constexpr uint32_t kStateVersion = 1;

struct Lane {
    acid::Voice voice{};
    bool gate_high = false, trig_high = false;
    bool slide_pending = false;                      // the previous note carried the slide flag
    bool pitch_valid = false;
    float last_pitch = 0.f, note_pitch = 0.f;        // pitch of the previous sample; pitch when the sounding note started
    uint32_t trigger_left = 0, gap = 1u << 30;       // gap: samples since the last gate fall
};

struct Shared {
    acid::Tables tables;
    std::array<Lane, WS2_MAX_CHANNELS> staged;       // load_state reads into this, so a bad state changes nothing
};

struct SaveField {
    ws::Writer out;
    bool ok = true;
    void operator()(float x) { ok = ok && out.f32(x); }
    void operator()(double x) {
        uint64_t b;
        std::memcpy(&b, &x, 8);
        ok = ok && out.u32(uint32_t(b)) && out.u32(uint32_t(b >> 32));
    }
    void operator()(uint32_t x) { ok = ok && out.u32(x); }
    void operator()(bool x) { ok = ok && out.u32(x ? 1u : 0u); }
};
struct LoadField {
    ws::Reader in;
    bool ok = true;
    void operator()(float &x) { ok = ok && in.f32(x) && std::isfinite(x); }
    void operator()(double &x) {
        uint32_t lo = 0, hi = 0;
        ok = ok && in.u32(lo) && in.u32(hi);
        const uint64_t b = uint64_t(lo) | uint64_t(hi) << 32;
        std::memcpy(&x, &b, 8);
        ok = ok && std::isfinite(x);
    }
    void operator()(uint32_t &x) { ok = ok && in.u32(x); }
    void operator()(bool &x) {
        uint32_t v = 0;
        ok = ok && in.u32(v) && v <= 1;
        x = v != 0;
    }
};

struct AcidVoice {
    static constexpr ws::Info info{"essentials.acid_voice", "Acid Voice", 1};
    static constexpr std::array inputs{ws::port("pitch", "Pitch", WS2_PITCH),
                                       ws::port("gate", "Gate", WS2_GATE),
                                       ws::port("accent", "Accent", WS2_CV_UNI),
                                       ws::port("slide", "Slide", WS2_CV_UNI),
                                       ws::port("velocity", "Velocity", WS2_CV_UNI),
                                       ws::port("trigger", "Trigger", WS2_TRIGGER)};
    static constexpr std::array outputs{ws::port("out", "Out", WS2_AUDIO)};
    static constexpr uint32_t kKnob = WS2_MODULATABLE | WS2_AUTOMATABLE | WS2_PER_VOICE;
    static constexpr uint32_t kChoice = WS2_STEPPED | WS2_AUTOMATABLE;
    static constexpr std::array params{
        ws::param("waveform", "Wave", 0.f, 1.f, 0.f, "", kKnob, WS2_LINEAR, WAVEFORM),
        ws::param("cutoff", "Cutoff", 200.f, 12000.f, 800.f, "Hz", kKnob, WS2_LOG, CUTOFF),
        ws::param("resonance", "Resonance", 0.f, 100.f, 55.f, "%", kKnob, WS2_LINEAR, RESONANCE),
        ws::param("env_mod", "Env Mod", 0.f, 100.f, 60.f, "%", kKnob, WS2_LINEAR, ENV_MOD),
        ws::param("decay", "Decay", 30.f, 3000.f, 400.f, "ms", kKnob, WS2_LOG, DECAY),
        ws::param("accent", "Accent", 0.f, 100.f, 70.f, "%", kKnob, WS2_LINEAR, ACCENT),
        ws::param("slide_time", "Slide", 5.f, 500.f, 60.f, "ms", kKnob, WS2_LOG, SLIDE_TIME),
        ws::param("level", "Level", -24.f, 12.f, -9.f, "dB", kKnob, WS2_LINEAR, LEVEL),
        ws::param("tune", "Tune", -100.f, 100.f, 0.f, "ct", kKnob, WS2_LINEAR, TUNE),
        ws::param("transpose", "Transpose", -24.f, 24.f, 0.f, "st", kChoice, WS2_LINEAR, TRANSPOSE, 4, 1),
        ws::param("accent_decay", "Accent Decay", 30.f, 3000.f, 200.f, "ms", kKnob, WS2_LOG, ACCENT_DECAY),
        ws::param("attack", "Attack", 0.f, 30.f, 0.f, "ms", kKnob, WS2_LINEAR, ATTACK),
        ws::param("accent_attack", "Accent Attack", 0.f, 30.f, 15.f, "ms", kKnob, WS2_LINEAR, ACCENT_ATTACK),
        ws::param("amp_decay", "Amp Decay", 30.f, 4000.f, 1230.f, "ms", kKnob, WS2_LOG, AMP_DECAY),
        ws::param("fb_highpass", "Feedback HP", 10.f, 400.f, 150.f, "Hz", kKnob, WS2_LOG, FB_HIGHPASS),
        ws::param("slide_mode", "Slide Mode", 0.f, float(kSlideModes - 1), 0.f, "", kChoice, WS2_LINEAR, SLIDE_MODE, 4, 1)};
    static_assert(params.size() == COUNT);
    static_assert(inputs.size() == IN_COUNT);

    static ws2_memory memory_requirements(const ws2_config &) {
        ws2_memory m{};
        m.struct_size = sizeof(m);
        m.alignment = 64;
        m.large_bytes = sizeof(Shared) + 64;
        return m;
    }

    // Control thread: take the table memory from the host and fill it (a few ms).
    bool prepare(const ws::Setup &s) {
        const double rate = s.sample_rate();
        if (!std::isfinite(rate) || rate < 8000. || rate > 384000.) return false;
        rate_ = rate;
        shared_ = static_cast<Shared *>(s.alloc(sizeof(Shared), 64, WS2_LARGE));
        if (!shared_) return false;
        shared_->tables.build();
        trigger_samples_ = uint32_t(kTriggerNoteSeconds * rate_);
        window_samples_ = uint32_t(kSlideWindowSeconds * rate_);
        tiny_samples_ = uint32_t(kTinyGapSeconds * rate_);
        reset();
        return true;
    }
    void reset() {
        for (auto &l : lanes_) {
            l = Lane{};
            l.voice.reset(rate_);
        }
        last_channels_ = 0;
    }

    // State is the running DSP state (oscillator phase, envelopes, filter memory) plus the adapter's note logic, so a
    // rebuild or a crossfade continues. Layout: version, sample rate, n, then n lanes (flags, counters, Voice::visit).
    int save_state(ws::Writer out) const {
        uint32_t n = 0;
        for (uint32_t c = 0; c < WS2_MAX_CHANNELS; ++c)
            if (!lanes_[c].voice.asleep() || lanes_[c].gate_high || lanes_[c].trig_high || lanes_[c].trigger_left) n = c + 1;
        SaveField f{out};
        f.ok = out.u32(kStateVersion);
        f(rate_);
        f.ok = f.ok && out.u32(n);
        for (uint32_t c = 0; c < n && f.ok; ++c) {
            Lane l = lanes_[c]; // visit takes references; a copy keeps this const
            visit(f, l);
        }
        return f.ok ? WS2_OK : WS2_CAPACITY;
    }
    int load_state(ws::Reader in) {
        uint32_t version = 0, n = 0;
        if (!in.u32(version)) return WS2_INVALID;
        if (version != kStateVersion) return WS2_UNSUPPORTED;
        if (!shared_) return WS2_INVALID;
        LoadField f{in};
        double rate = 0.;
        f(rate);
        if (!f.ok || rate != rate_) return WS2_INVALID; // the filter coefficients follow the rate
        if (!in.u32(n) || n > WS2_MAX_CHANNELS) return WS2_INVALID;
        auto &staged = shared_->staged;
        for (uint32_t c = 0; c < WS2_MAX_CHANNELS; ++c) {
            staged[c] = Lane{};
            staged[c].voice.reset(rate_);
            if (c >= n) continue;
            visit(f, staged[c]);
            if (!f.ok || !staged[c].voice.valid() || !std::isfinite(staged[c].note_pitch) ||
                staged[c].trigger_left > trigger_samples_) return WS2_INVALID;
        }
        lanes_ = staged;
        return WS2_OK;
    }

    void process(ws::Block &b) {
        const uint32_t n = std::min<uint32_t>(std::max(1u, b.channels()), WS2_MAX_CHANNELS);
        // Channels that went away get a note-off, so they don't come back holding a note.
        for (uint32_t c = n; c < last_channels_; ++c) release(lanes_[c]);
        last_channels_ = n;
        auto out = b.out(0);
        out.set_channels(n);
        out.mark_constant(false);
        for (uint32_t c = 0; c < n; ++c) {
            float *y = out.ch(c);
            if (!y) { release(lanes_[c]); continue; }
            run(b, c, y);
        }
    }

private:
    // A channel that went away: silence it and forget it, so it cannot come back holding a note or a tail.
    void release(Lane &l) {
        l = Lane{};
        l.voice.reset(rate_);
    }
    template <class F> static void visit(F &f, Lane &l) {
        f(l.gate_high); f(l.trig_high); f(l.slide_pending); f(l.pitch_valid);
        f(l.last_pitch); f(l.note_pitch); f(l.trigger_left); f(l.gap);
        l.voice.visit(f);
    }
    static float finite(float v, float fallback) { return std::isfinite(v) ? v : fallback; }
    static float pitch_at(const ws::Block &b, uint32_t c, uint32_t i) {
        return std::clamp(finite(b.in(IN_PITCH).value(c, i), 0.f), -10.f, 10.f);
    }
    float key_for(const ws::Block &b, uint32_t c, uint32_t i, float pitch) const {
        const float transpose = std::round(std::clamp(finite(b.param(TRANSPOSE).value(c, i), 0.f), -24.f, 24.f));
        const float tune = std::clamp(finite(b.param(TUNE).value(c, i), 0.f), -100.f, 100.f);
        return 60.f + 12.f * pitch + transpose + tune * .01f;
    }
    float param_at(const ws::Block &b, uint32_t slot, uint32_t c, uint32_t i, float fallback) const {
        const ws2_param &d = params[slot];
        return std::clamp(finite(b.param(slot).value(c, i), fallback), d.minimum, d.maximum);
    }
    acid::Controls controls(const ws::Block &b, uint32_t c, uint32_t i) const {
        acid::Controls k;
        k.waveform = param_at(b, WAVEFORM, c, i, 0.f);
        k.cutoff = param_at(b, CUTOFF, c, i, 800.f);
        k.resonance = param_at(b, RESONANCE, c, i, 55.f);
        k.env_mod = param_at(b, ENV_MOD, c, i, 60.f);
        k.decay = param_at(b, DECAY, c, i, 400.f);
        k.accent = param_at(b, ACCENT, c, i, 70.f);
        k.slide_ms = param_at(b, SLIDE_TIME, c, i, 60.f);
        k.level_db = param_at(b, LEVEL, c, i, -9.f);
        k.accent_decay = param_at(b, ACCENT_DECAY, c, i, 200.f);
        k.attack_ms = param_at(b, ATTACK, c, i, 0.f);
        k.accent_attack_ms = param_at(b, ACCENT_ATTACK, c, i, 15.f);
        k.amp_decay_ms = param_at(b, AMP_DECAY, c, i, 1230.f);
        k.fb_highpass = param_at(b, FB_HIGHPASS, c, i, 150.f);
        return k;
    }
    
    void render(const ws::Block &b, Lane &l, uint32_t c, uint32_t from, uint32_t to, float *y) {
        const acid::Controls k = controls(b, c, from);
        if (!l.voice.asleep()) l.voice.follow_pitch(key_for(b, c, from, pitch_at(b, c, from)), 440.);
        l.voice.process(shared_->tables, k, y + from, int(to - from));
    }

    // Decide and start a note at sample i. `held` means the gate was already high, so this is a pitch change under a
    // held gate, not a new gate. Accent and slide are read here and latched (DESIGN.md "Accent and slide").
    void start_note(const ws::Block &b, Lane &l, uint32_t c, uint32_t i, bool held, bool slide_cable, bool vel_cable) {
        const float pitch = pitch_at(b, c, i);
        const float acc_in = finite(b.in(IN_ACCENT).value(c, i), 0.f);
        const float vel = vel_cable ? finite(b.in(IN_VELOCITY).value(c, i), 0.f) : 0.f;
        const bool accent = acc_in > kHigh || (vel_cable && vel >= float(acid::kAccentThresholdVelocity));
        const float slide_in = finite(b.in(IN_SLIDE).value(c, i), 0.f);
        const bool slide_here = slide_in > kHigh;
        const int mode = std::clamp(int(std::lround(finite(b.param(SLIDE_MODE).value(c, i), 0.f))), 0, kSlideModes - 1);
        // Is there a sounding note to glide from? The gate is still up, or it dropped only a moment ago.
        const bool alive = !l.voice.asleep() && (held || l.gap <= window_samples_);
        bool glide;
        if (mode == SLIDE_LEGATO || (mode == SLIDE_AUTO && !slide_cable) || (mode == SLIDE_THIS_NOTE && !slide_cable))
            glide = alive && (held || l.gap <= tiny_samples_);  // legato: a note started while the gate is held glides (a drop of a
                                                    // sample or two, as a mono note stealer makes, still counts as held)
        else if (mode == SLIDE_THIS_NOTE)
            glide = alive && slide_here;              // the flag marks the note that glides in
        else
            glide = alive && l.slide_pending;         // the previous note's flag: slide into this one (the original)
        l.slide_pending = slide_here;                 // latched for the next note
        l.note_pitch = pitch;
        l.gap = 1u << 30;                             // counts again from the next gate fall
        l.voice.note_on(controls(b, c, i), key_for(b, c, i, pitch), 440., accent, glide);
    }

    void run(ws::Block &b, uint32_t c, float *y) {
        Lane &l = lanes_[c];
        const uint32_t frames = b.frames();
        const bool gate_cable = b.in(IN_GATE).connected(), slide_cable = b.in(IN_SLIDE).connected(),
                   vel_cable = b.in(IN_VELOCITY).connected();
        uint32_t start = 0;
        for (uint32_t i = 0; i < frames; ++i) {
            const float g = gate_cable ? b.in(IN_GATE).value(c, i) : 0.f;
            const float t = b.in(IN_TRIGGER).value(c, i);
            const float p = pitch_at(b, c, i);
            const bool was_high = l.gate_high;
            bool gate_rise = false, off = false;
            if (!l.gate_high && g > kHigh) { l.gate_high = true; gate_rise = true; }
            else if (l.gate_high && g < kLow) { l.gate_high = false; off = true; }
            bool trig_rise = false;
            if (!l.trig_high && t > kHigh) { l.trig_high = true; trig_rise = true; }
            else if (l.trig_high && t < kLow) l.trig_high = false;
            if (trig_rise && l.gate_high) l.trigger_left = 0;                      // a gate takes over from a trigger note
            if (l.trigger_left > 0 && --l.trigger_left == 0 && !l.gate_high) off = true;
            const bool held_note = l.gate_high || l.trigger_left > 0;
            const bool jump = held_note && !gate_rise && !trig_rise && l.pitch_valid && std::abs(p - l.last_pitch) > kPitchJump;
            l.last_pitch = p;
            l.pitch_valid = true;
            const bool on = gate_rise || trig_rise || jump;
            if ((on || off) && i > start) { render(b, l, c, start, i, y); start = i; }
            if (off && !l.gate_high && l.trigger_left == 0) { l.voice.note_off(); l.gap = 0; }
            if (on) {
                // held: a gate was already up before this sample, or the note comes from a pitch jump under it
                const bool moved = std::abs(p - l.note_pitch) > kPitchJump; // a retrigger at the same pitch is not a legato note
                start_note(b, l, c, i, (was_high && !gate_rise && moved) || jump, slide_cable, vel_cable);
                if (!l.gate_high && trig_rise) l.trigger_left = trigger_samples_;  // a trigger with no gate plays a short note
            }
            if (!l.gate_high && l.trigger_left == 0 && l.gap < (1u << 30)) ++l.gap;
            if (i + 1 - start == kSubBlock) { render(b, l, c, start, i + 1, y); start = i + 1; }
        }
        if (start < frames) render(b, l, c, start, frames, y);
    }

    double rate_ = 48000.;
    uint32_t trigger_samples_ = 9600, window_samples_ = 1440, tiny_samples_ = 96, last_channels_ = 0;
    Shared *shared_ = nullptr;
    std::array<Lane, WS2_MAX_CHANNELS> lanes_{};
};
} // namespace acid_voice

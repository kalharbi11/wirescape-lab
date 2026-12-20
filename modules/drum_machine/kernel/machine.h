// SPDX-License-Identifier: GPL-3.0-only
// Drum Machine kernel: the pattern data, the step sequencer and the track mixer. Plain C++17, no
// SDK dependency (core2-ready). The host adapter supplies the beat position (from the shared beat
// clock), parameter values, input samples and output buffers through a small `Io` template
// interface (see Machine::process). Original code.
#pragma once
#include "params.h"
#include "voices.h"
#include <cstring>

namespace drum {

// ---------------------------------------------------------------------------------------------
// Pattern data (data slot `pattern`). Plain POD; the adapter describes it to the host field by
// field. Unused bytes are padding the host never writes.
enum Condition : uint32_t { kAlways, k1of2, k2of2, k1of4, k2of4, k3of4, k4of4, kFirst, kNotFirst, kConditionCount };
inline constexpr const char *kConditionOptions[] = {"always", "1:2", "2:2", "1:4", "2:4", "3:4", "4:4", "first", "not_first"};
enum Speed : uint32_t { kSpeed8, kSpeed16, kSpeed32, kSpeed16T, kSpeedCount };
inline constexpr const char *kSpeedOptions[] = {"1/8", "1/16", "1/32", "1/16T"};
inline constexpr double kStepsPerBeat[kSpeedCount] = {2, 4, 8, 6};
constexpr uint32_t kMaxSteps = 64;

struct Step {
    uint8_t on, accent, probability, ratchet;  // probability 0..100 %, ratchet 1..4
    uint32_t condition;                       // Condition
    int32_t nudge;                            // -50..+50 % of a step
    uint8_t lock_mask, reserved[3];           // bit n: locks[n] replaces lock slot n
    float locks[kLockSlots];                  // real parameter values (not 0..1)
};
static_assert(sizeof(Step) == 48, "Step layout is part of the data slot");
struct TrackPattern {
    uint32_t length;   // 1..64
    uint32_t speed;    // Speed
    uint32_t count;    // rows present in `steps` (host-generated); rows past it are empty
    Step steps[kMaxSteps];
};
struct Pattern {
    TrackPattern tracks[kTracks];
};
static_assert(sizeof(Pattern) <= 65536, "fits one data slot");

inline const Step &empty_step() noexcept {
    static constexpr Step s{};
    return s;
}

// Condition logic on the track's loop count since reset (Elektron-style A:B: play on loop A of
// every B; First: only the first loop; Not First: every loop but the first).
inline bool condition_passes(uint32_t c, uint64_t loop) noexcept {
    switch (c) {
        case k1of2: return loop % 2 == 0;
        case k2of2: return loop % 2 == 1;
        case k1of4: return loop % 4 == 0;
        case k2of4: return loop % 4 == 1;
        case k3of4: return loop % 4 == 2;
        case k4of4: return loop % 4 == 3;
        case kFirst: return loop == 0;
        case kNotFirst: return loop != 0;
        default: return true;
    }
}

// ---------------------------------------------------------------------------------------------
// Per-track sequencer: fires the steps whose time has come. Times are in the track's own steps
// (beat x steps-per-beat); step j plays at j + swing offset (odd steps) + nudge.
struct TrackSeq {
    int64_t next = 0;          // absolute step index (since reset) waiting to play
    double last_pos = 0;
    uint32_t speed = kSpeed16;
    bool started = false;
    // ratchet repeats of the last played step
    uint32_t ratchet_left = 0, ratchet_count = 0, ratchet_index = 0;
    double ratchet_time = 0, ratchet_interval = 0;
    int64_t ratchet_step = 0;
};

struct TrackView {
    uint32_t length = 16, speed = kSpeed16, count = 0;
    const Step *steps = nullptr;
    const Step &at(uint32_t i) const noexcept { return steps && i < count ? steps[i] : empty_step(); }
};
inline TrackView track_view(const Pattern *p, uint32_t t) noexcept {
    TrackView v;
    if (!p) return v;
    const auto &tp = p->tracks[t];
    v.length = std::clamp<uint32_t>(tp.length, 1, kMaxSteps);
    v.speed = tp.speed < kSpeedCount ? tp.speed : kSpeed16;
    v.count = std::min<uint32_t>(tp.count, kMaxSteps);
    v.steps = tp.steps;
    return v;
}

// The time (in track steps) at which absolute step j plays.
inline double step_time(const TrackView &v, int64_t j, float swing) noexcept {
    const Step &s = v.at(uint32_t(uint64_t(j) % v.length));
    double t = double(j);
    if (j & 1) t += 0.5 * double(std::clamp(swing, 0.f, 1.f));  // swing 0..1 = 50 %..75 %
    t += double(std::clamp(s.nudge, -50, 50)) * 0.01;
    return t;
}

// ---------------------------------------------------------------------------------------------
// One played hit, before the voice turns it into sound.
struct Event {
    int64_t step = -1;       // absolute step index (-1 = from the Trigs input)
    uint32_t ratchet = 0;    // repeat index within the step
    bool accent = false;
    const Step *locks = nullptr;
};

class Machine {
public:
    void prepare(double rate, uint64_t instance_seed) noexcept {
        rate_ = rate;
        instance_seed_ = instance_seed;
        trig_len_ = uint32_t(std::ceil(0.001 * rate)) + 1;
        ramp_step_ = float(1.0 / (0.005 * rate));  // 5 ms fades for Mute and Mix changes
        for (auto &v : voices_) v.prepare(float(rate));
        reset();
    }
    void reset() noexcept {
        for (auto &s : seq_) s = TrackSeq{};
        for (auto &v : voices_) v.clear();
        for (uint32_t t = 0; t < kTracks; ++t) {
            trig_left_[t] = 0; trig_gap_[t] = false; accent_hold_[t] = 0;
            lock_active_[t] = 0; mute_gain_[t] = 1; mix_gain_[t] = -1; in_[t] = Schmitt{}; hit_count_[t] = 0;
        }
    }
    // Restart the pattern from step 0 (a Reset edge). Voices keep ringing.
    void restart() noexcept {
        for (auto &s : seq_) s = TrackSeq{};
    }

    // Io interface (all calls are inline and allocation-free):
    //   float param(uint32_t index, uint32_t frame)   plain parameter value at a frame
    //   double beat(uint32_t frame)                   beat position after this frame (beat clock)
    //   bool reset(uint32_t frame)                    rising Reset edge at this frame
    //   const Pattern *pattern()                      current pattern, or nullptr (empty)
    //   bool trig_override(uint32_t track)            Trigs input channel `track` is patched
    //   float trig_in(uint32_t track, uint32_t frame)
    //   bool out_connected(uint32_t track)            the track's own output has a cable
    //   float *track_out(uint32_t track)              nullptr = not wanted
    //   float *mix_l(), *mix_r(), *full_l(), *full_r()
    //   float *trig_out(uint32_t track), *accent_out(uint32_t track)   nullptr when no channel
    template<class Io> void process(Io &io, uint32_t frames) noexcept {
        const Pattern *pattern = io.pattern();
        TrackView views[kTracks];
        uint32_t mix_mode[kTracks], lfo_rate[kTracks], lfo_dest[kTracks];
        bool muted[kTracks], override_in[kTracks], in_mix[kTracks];
        for (uint32_t t = 0; t < kTracks; ++t) {
            views[t] = track_view(pattern, t);
            const uint32_t b = kTrackBase[t];
            mix_mode[t] = index(io.param(b + cMix, 0), 2);
            lfo_rate[t] = index(io.param(b + cLfoRate, 0), 11);
            lfo_dest[t] = index(io.param(b + cLfoDest, 0), 5);
            muted[t] = io.param(b + cMute, 0) >= 0.5f;
            override_in[t] = io.trig_override(t);
            in_mix[t] = mix_mode[t] == kMixOn || (mix_mode[t] == kMixAuto && !io.out_connected(t));
            if (mix_gain_[t] < 0) mix_gain_[t] = in_mix[t] ? 1.f : 0.f;
        }
        float *mix_l = io.mix_l(), *mix_r = io.mix_r(), *full_l = io.full_l(), *full_r = io.full_r();
        for (uint32_t i = 0; i < frames; ++i) {
            const double beat = io.beat(i);
            if (io.reset(i)) restart();
            float ml = 0, mr = 0, fl = 0, fr = 0;
            for (uint32_t t = 0; t < kTracks; ++t) {
                const uint32_t b = kTrackBase[t];
                const float depth = std::clamp(finite_or(io.param(b + cLfoDepth, i), 0.f), -1.f, 1.f);
                const float lfo = depth != 0.f ? lfo_value(beat, lfo_rate[t]) * depth : 0.f;
                // --- hits
                if (override_in[t]) {
                    if (in_[t].rise(io.trig_in(t, i)) && !muted[t]) play(io, t, i, Event{}, views[t], lfo, lfo_dest[t]);
                    advance(io, t, i, beat, views[t], static_cast<Io *>(nullptr), lfo, lfo_dest[t]);
                } else {
                    advance(io, t, i, beat, views[t], muted[t] ? static_cast<Io *>(nullptr) : &io, lfo, lfo_dest[t]);
                }
                // --- sound
                float x = voices_[t].tick();
                float gain = clamp01(lock_or(t, 0, io.param(b + cLevel, i)));
                if (lfo_dest[t] == dLevel && lfo != 0.f) gain *= 1.f - 0.5f * (std::fabs(depth) - lfo);  // tremolo below the knob
                float dr = lock_or(t, 2, io.param(b + cDrive, i));
                if (lfo_dest[t] == dDrive) dr += 0.5f * lfo;
                x = drive(x, clamp01(dr));
                const float mt = muted[t] ? 0.f : 1.f;
                mute_gain_[t] += std::clamp(mt - mute_gain_[t], -ramp_step_, ramp_step_);
                const float y = x * gain * mute_gain_[t];
                if (float *o = io.track_out(t)) o[i] = y;
                float pan = lock_or(t, 1, io.param(b + cPan, i));
                if (lfo_dest[t] == dPan) pan += lfo;
                pan = std::isfinite(pan) ? std::clamp(pan, -1.f, 1.f) : 0.f;
                const float gl = std::sqrt(0.5f * (1.f - pan)), gr = std::sqrt(0.5f * (1.f + pan));
                const float l = y * gl, r = y * gr;
                fl += l; fr += r;
                mix_gain_[t] += std::clamp((in_mix[t] ? 1.f : 0.f) - mix_gain_[t], -ramp_step_, ramp_step_);
                ml += l * mix_gain_[t]; mr += r * mix_gain_[t];
                // --- trigger and accent outputs
                if (float *o = io.trig_out(t)) {
                    float v = 0.f;
                    if (trig_gap_[t]) trig_gap_[t] = false;
                    else if (trig_left_[t]) { v = 1.f; --trig_left_[t]; }
                    o[i] = v;
                } else if (trig_left_[t]) { trig_gap_[t] = false; --trig_left_[t]; }
                if (float *o = io.accent_out(t)) o[i] = accent_hold_[t];
            }
            const float master = clamp01(io.param(pLevel, i));
            if (mix_l) mix_l[i] = ml * master;
            if (mix_r) mix_r[i] = mr * master;
            if (full_l) full_l[i] = fl * master;
            if (full_r) full_r[i] = fr * master;
        }
    }

    const Voice &voice(uint32_t t) const noexcept { return voices_[t]; }
    // Inspection for tests and tools: the last hit a track played and how many it has played.
    const Hit &last_hit(uint32_t t) const noexcept { return last_hit_[t]; }
    uint64_t played(uint32_t t) const noexcept { return played_[t]; }
    const TrackSeq &seq(uint32_t t) const noexcept { return seq_[t]; }
    TrackSeq &seq(uint32_t t) noexcept { return seq_[t]; }
    uint64_t seed(float param) const noexcept {
        const uint32_t s = index(param, 65535);
        return s ? s : instance_seed_;
    }

    static uint32_t index(float v, uint32_t hi) noexcept {
        if (!std::isfinite(v)) return 0;
        return uint32_t(std::lround(std::clamp(v, 0.f, float(hi))));
    }
    static float finite_or(float v, float fallback) noexcept { return std::isfinite(v) ? v : fallback; }
    // Triangle LFO locked to the beat: 0 at the bar line (and at reset), +1 a quarter period in.
    static float lfo_value(double beat, uint32_t rate) noexcept {
        double p = beat / kLfoBeats[rate];
        p -= std::floor(p);
        const float x = float(p);
        return x < 0.25f ? 4.f * x : x < 0.75f ? 2.f - 4.f * x : 4.f * x - 4.f;
    }

private:
    float lock_or(uint32_t t, uint32_t slot, float knob) const noexcept {
        return (lock_active_[t] >> slot) & 1u ? lock_value_[t][slot] : finite_or(knob, 0.f);
    }

    // Moves track t's step pointer to `beat` and plays what came due. `io` null = play nothing
    // (muted or overridden by the Trigs input), but keep the position.
    template<class Io> void advance(Io &src, uint32_t t, uint32_t frame, double beat, const TrackView &v,
                                    Io *io, float lfo, uint32_t dest) noexcept {
        TrackSeq &s = seq_[t];
        if (!std::isfinite(beat)) return;
        const double pos = beat * kStepsPerBeat[v.speed];
        const float swing = clamp01(src.param(kTrackBase[t] + cSwing, frame));
        // First call (or after Reset), a speed change, a backwards jump or a big forward jump: resync
        // without playing the steps in between. A fresh start inside the first half step still plays
        // step 0 (the free-running clock is already a sample past beat 0).
        const bool fresh = !s.started;
        if (fresh || v.speed != s.speed || pos < s.last_pos - 1e-9 || pos > s.last_pos + 4.0) {
            s.started = true;
            s.speed = v.speed;
            s.ratchet_left = 0;
            int64_t j = int64_t(std::ceil(std::max(pos, 0.0) - 1e-9));
            for (int back = 0; back < 2 && j > 0 && step_time(v, j - 1, swing) >= pos - 1e-9; ++back) --j;
            if (fresh && pos < 0.5) j = 0;
            s.next = j;
        }
        s.last_pos = pos;
        // Ratchet repeats of the step that played last.
        if (s.ratchet_left && pos + 1e-9 >= s.ratchet_time) {
            --s.ratchet_left;
            ++s.ratchet_index;
            s.ratchet_time += s.ratchet_interval;
            if (io) {
                const Step &st = v.at(uint32_t(uint64_t(s.ratchet_step) % v.length));
                play(*io, t, frame, Event{s.ratchet_step, s.ratchet_index, st.accent != 0, &st}, v, lfo, dest);
            }
        }
        for (int guard = 0; guard < 4; ++guard) {
            const int64_t j = s.next;
            if (pos + 1e-9 < step_time(v, j, swing)) break;
            ++s.next;
            const uint32_t local = uint32_t(uint64_t(j) % v.length);
            const Step &st = v.at(local);
            if (!st.on) continue;
            const uint64_t loop = uint64_t(j) / v.length;
            if (!condition_passes(st.condition, loop)) continue;
            const uint64_t key = seed(src.param(pSeed, frame));
            if (st.probability < 100 && hash01(key, t, uint64_t(j), 0) * 100.f >= float(st.probability)) continue;
            const uint32_t r = std::clamp<uint32_t>(st.ratchet, 1, 4);
            s.ratchet_left = r - 1;
            s.ratchet_count = r;
            s.ratchet_index = 0;
            s.ratchet_interval = 1.0 / r;
            s.ratchet_time = step_time(v, j, swing) + s.ratchet_interval;
            s.ratchet_step = j;
            if (io) play(*io, t, frame, Event{j, 0, st.accent != 0, &st}, v, lfo, dest);
        }
    }

    // Turns an event into a voice hit: reads the knobs (or the step's locks), applies the LFO,
    // per-hit random variation and accent, chokes the open hat, and starts the trigger pulse.
    template<class Io> void play(Io &io, uint32_t t, uint32_t frame, const Event &e, const TrackView &,
                                 float lfo, uint32_t dest) noexcept {
        const uint32_t b = kTrackBase[t];
        // Locks: Level/Pan/Drive stay locked until the track's next hit; sound slots apply now.
        uint32_t mask = 0;
        if (e.locks) mask = e.locks->lock_mask & ((1u << lock_slot_count(t)) - 1u);
        lock_active_[t] = uint8_t(mask & 7u);
        for (uint32_t slot = 0; slot < 3; ++slot)
            if (mask >> slot & 1u) lock_value_[t][slot] = clamp_param(lock_param(t, slot), e.locks->locks[slot]);
        auto value = [&](uint8_t kind) -> float {
            const uint32_t p = sound_param(t, kind);
            if (p == UINT32_MAX) return kParams[0].initial;
            const uint32_t slot = 3 + (p - b - kCommon);
            if (mask >> slot & 1u) return clamp_param(p, e.locks->locks[slot]);
            return clamp_param(p, io.param(p, frame));
        };
        const uint64_t key = seed(io.param(pSeed, frame));
        const uint64_t counter = e.step >= 0 ? (uint64_t(e.step) << 2 | e.ratchet) : (UINT64_C(1) << 62) + hit_count_[t];
        ++hit_count_[t];
        const float rnd = clamp01(io.param(b + cRandom, frame));
        const float r1 = hash01(key, t, counter, 1), r2 = hash01(key, t, counter, 2), r3 = hash01(key, t, counter, 3);
        Hit h;
        const uint32_t tune_p = sound_param(t, sTune), decay_p = sound_param(t, sDecay);
        h.tune = tune_p == UINT32_MAX ? 0.f : value(sTune);
        h.decay = value(sDecay);
        h.tone = sound_param(t, sTone) == UINT32_MAX ? 0.5f : value(sTone);
        h.attack = sound_param(t, sAttack) == UINT32_MAX ? 0.4f : value(sAttack);
        h.sweep = sound_param(t, sSweep) == UINT32_MAX ? 0.5f : value(sSweep);
        h.snappy = sound_param(t, sSnappy) == UINT32_MAX ? 0.6f : value(sSnappy);
        // LFO on sound parameters is sampled at the hit.
        if (dest == dTune) h.tune += 12.f * lfo;
        if (dest == dDecay) h.decay *= std::exp2(2.f * lfo);
        if (dest == dTone) h.tone = clamp01(h.tone + 0.5f * lfo);
        // Per-hit variation: always a hint (+-3 cents, +-0.3 dB), more with Random.
        h.tune += (r2 - 0.5f) * (0.06f + 0.3f * rnd);
        h.decay *= 1.f + (r3 - 0.5f) * 0.2f * rnd;
        h.tone = clamp01(h.tone + (r3 - 0.5f) * 0.1f * rnd);
        if (decay_p != UINT32_MAX)
            h.decay = std::clamp(h.decay, kParams[decay_p].minimum * 0.25f, kParams[decay_p].maximum * 2.f);
        const float accent_amount = e.accent ? clamp01(io.param(pAccent, frame)) : 0.f;
        h.accent = accent_amount;
        const float level_db = -12.f * rnd * r1 + (r1 - 0.5f) * 0.6f;
        h.gain = std::exp2(level_db * (1.f / 6.0206f)) * (1.f + 0.6f * accent_amount);
        h.seed = hash32(key, t, counter, 4) | 1u;
        Kind kind = Kind(t);
        if (t == kModel1 || t == kModel2) kind = model_kind(uint32_t(std::lround(value(sModel))));
        if (t == kClosedHat) voices_[kOpenHat].choke();
        voices_[t].trigger(kind, h);
        last_hit_[t] = h;
        ++played_[t];
        // Trigger output: restart the pulse (one low sample first when it is still high).
        trig_gap_[t] = trig_left_[t] > 0;
        trig_left_[t] = trig_len_;
        accent_hold_[t] = e.accent ? 1.f : 0.f;
    }

    static float clamp_param(uint32_t p, float v) noexcept {
        const auto &s = kParams[p];
        if (!std::isfinite(v)) return s.initial;
        return std::clamp(v, s.minimum, s.maximum);
    }

    double rate_ = 48000;
    uint64_t instance_seed_ = 0;
    uint32_t trig_len_ = 49;
    float ramp_step_ = 1.f / 240.f;
    std::array<Voice, kTracks> voices_{};
    std::array<TrackSeq, kTracks> seq_{};
    uint32_t trig_left_[kTracks] = {};
    bool trig_gap_[kTracks] = {};
    float accent_hold_[kTracks] = {};
    uint8_t lock_active_[kTracks] = {};
    float lock_value_[kTracks][3] = {};
    float mute_gain_[kTracks] = {};
    float mix_gain_[kTracks] = {};
    uint64_t hit_count_[kTracks] = {};
    uint64_t played_[kTracks] = {};
    Hit last_hit_[kTracks] = {};
    Schmitt in_[kTracks];
};

}  // namespace drum

// SPDX-License-Identifier: GPL-3.0-only
// Sequencer kernel: a four-track melodic step sequencer. Original code (workshop item `sequencer`).
// Plain C++17 and the standard library only: no SDK, no allocation, no I/O. The adapter (../dsp.h) owns
// the clock and hands the kernel one beat position per frame plus the pattern and the controls.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace seqk {

inline constexpr uint32_t kTracks = 4, kSteps = 64, kKeys = 5, kFormat = 1;

// ----------------------------------------------------------------------------------- pattern (the data slot)
enum Kind : uint32_t { kRest = 0, kNote = 1, kTie = 2 };
enum Condition : uint32_t { kAlways = 0, kAOfB = 1, kFirst = 2, kNotFirst = 3 };
enum Speed : uint32_t { k32 = 0, k16, k8, k4, k2, k16T, k8T, kSpeedCount };
inline constexpr double kStepsPerBeat[kSpeedCount] = {8, 4, 2, 1, .5, 6, 3};
inline constexpr const char *kKindOptions[] = {"rest", "note", "tie"};
inline constexpr const char *kConditionOptions[] = {"always", "a_of_b", "first", "not_first"};
inline constexpr const char *kSpeedOptions[] = {"1/32", "1/16", "1/8", "1/4", "1/2", "1/16T", "1/8T"};

// One step. Standard layout, trivially copyable: the slot's record row.
struct Step {
    uint32_t kind;        // Kind
    uint32_t condition;   // Condition
    int32_t keys[kKeys];  // MIDI keys, root first; key 60 = C4 = 0 V
    float velocity;       // 0..1
    float mod1, mod2;     // 0..1
    uint8_t key_count;    // 1..5 (0 reads as 1)
    uint8_t gate;         // 1..100 % of the step (0 reads as 100)
    uint8_t chance;       // 0..100 %
    uint8_t cond_a;       // A of A:B, 1..8
    uint8_t cond_b;       // B of A:B, 1..8
    uint8_t pad[3];
};
struct Track {
    uint32_t length;  // 1..64 steps (0 reads as 16)
    uint32_t speed;   // Speed
    uint32_t count;   // rows stored in steps[]; rows past it read as rests
    Step steps[kSteps];
};
struct Pattern {
    uint32_t format;  // kFormat
    Track tracks[kTracks];
};

// A note step with the defaults the editor writes.
inline Step note_step(int32_t key, float velocity = .8f, uint8_t gate = 50) {
    Step s{};
    s.kind = kNote; s.key_count = 1; s.gate = gate; s.chance = 100; s.velocity = velocity;
    s.cond_a = 1; s.cond_b = 1;
    for (auto &k : s.keys) k = key;
    return s;
}

// ----------------------------------------------------------------------------------- per-block controls
struct Controls {
    bool run = true;        // Run param and Run input combined
    bool advancing = true;  // clock cable patched, or the host transport is playing
    float swing = 50;       // 50..75 %
    std::array<float, kTracks> swing_offset{};  // added per track (Pattern In's kSwing), result clamped to 50..75
    std::array<bool, kTracks> on{true, true, true, true};
    std::array<bool, kTracks> mute{};
};

// Where the kernel writes one block. Poly rows are [track][channel]; null rows are skipped.
struct Outputs {
    float *pitch[kTracks][kKeys]{};
    float *gate[kTracks][kKeys]{};
    float *velocity[kTracks][kKeys]{};
    float *mod1[kTracks]{};
    float *mod2[kTracks]{};
    uint32_t channels[kTracks]{1, 1, 1, 1};  // set by the kernel: the track's biggest chord
    float step[kTracks]{-1, -1, -1, -1};     // readouts: row index last reached, -1 none
};

// What the adapter saves (portable state, besides the beat clock).
struct TrackPointer {
    int64_t next = 0;      // absolute step index waiting to play
    double last_pos = 0;   // last position in steps
    uint32_t speed = k16;
    bool started = false, on = true;
};

class Sequencer {
public:
    void prepare(double rate, uint64_t seed) noexcept {
        rate_ = rate > 0 && std::isfinite(rate) ? rate : 48000;
        seed_ = seed;
        retrig_frames_ = std::max<uint32_t>(1, uint32_t(rate_ * 0.001));
        reset();
    }
    void reset() noexcept {
        for (auto &t : tr_) t = TrackRun{};
        last_bar_ = 0;
        was_advancing_ = false;
    }
    TrackPointer pointer(uint32_t t) const noexcept {
        const auto &r = tr_[t];
        return {r.next, r.last_pos, r.speed, r.started, r.on};
    }
    void set_pointer(uint32_t t, const TrackPointer &p) noexcept {
        auto &r = tr_[t];
        r = TrackRun{};
        r.next = p.next; r.last_pos = p.last_pos; r.speed = p.speed < kSpeedCount ? p.speed : k16;
        r.started = p.started; r.on = p.on;
    }

    // beats[i]: the beat position after frame i. reset_frame: frame of a reset edge (or >= n).
    void process(const Pattern *pattern, const Controls &c, const double *beats, uint32_t reset_frame, uint32_t n,
                 Outputs &o) noexcept {
        const float knob = std::isfinite(c.swing) ? c.swing : 50.f;
        double delays[kTracks];
        for (uint32_t t = 0; t < kTracks; ++t) {
            const float off = std::isfinite(c.swing_offset[t]) ? c.swing_offset[t] : 0.f;
            delays[t] = (double(std::clamp(knob + off, 50.f, 75.f)) - 50.) / 50.;
        }
        for (uint32_t t = 0; t < kTracks; ++t) {
            o.channels[t] = std::min<uint32_t>(kKeys, chord_size(pattern, t));
        }
        for (uint32_t i = 0; i < n; ++i) {
            if (i == reset_frame) {
                for (uint32_t t = 0; t < kTracks; ++t) {
                    release(t);
                    tr_[t].started = false;
                }
                last_bar_ = 0;
            }
            const double beat = beats[i];
            const bool advancing = c.advancing && std::isfinite(beat);
            if (!advancing) {
                // Stopped clock: everything releases, the playhead holds, pending on/off switches apply now.
                for (uint32_t t = 0; t < kTracks; ++t) { release(t); tr_[t].on = c.on[t]; }
            } else {
                const int64_t bar = int64_t(std::floor(beat / 4. + 1e-9));
                const bool new_bar = bar != last_bar_ || !was_advancing_;
                last_bar_ = bar;
                for (uint32_t t = 0; t < kTracks; ++t) {
                    if (new_bar && tr_[t].on != c.on[t]) tr_[t].on = c.on[t];
                    const bool audible = c.run && tr_[t].on && !c.mute[t];
                    if (!audible) release(t);
                    advance(pattern, t, beat, delays[t], audible);
                }
            }
            was_advancing_ = advancing;
            for (uint32_t t = 0; t < kTracks; ++t) write(o, t, i);
        }
        for (uint32_t t = 0; t < kTracks; ++t) o.step[t] = tr_[t].on && tr_[t].started ? float(tr_[t].shown) : -1.f;
    }

    // Helpers the tests and the adapter share.
    static uint32_t length_of(const Pattern *p, uint32_t t) noexcept {
        if (!p) return 16;
        const uint32_t l = p->tracks[t].length;
        return l == 0 ? 16 : std::min(l, kSteps);
    }
    static uint32_t speed_of(const Pattern *p, uint32_t t) noexcept {
        return p && p->tracks[t].speed < kSpeedCount ? p->tracks[t].speed : k16;
    }
    static const Step &row(const Pattern *p, uint32_t t, uint32_t i) noexcept {
        static constexpr Step kEmpty{};
        if (!p || i >= std::min(p->tracks[t].count, kSteps)) return kEmpty;
        return p->tracks[t].steps[i];
    }
    static uint32_t chord_size(const Pattern *p, uint32_t t) noexcept {
        uint32_t n = 1;
        const uint32_t len = length_of(p, t);
        for (uint32_t i = 0; i < len; ++i) {
            const Step &s = row(p, t, i);
            if (s.kind == kNote) n = std::max<uint32_t>(n, std::clamp<uint32_t>(s.key_count, 1, kKeys));
        }
        return n;
    }
    static float key_to_volts(int32_t key) noexcept { return float(std::clamp(key, 0, 127) - 60) / 12.f; }
    // Repeatable chance: a hash of (seed, track, absolute step) in [0, 1).
    static double hash01(uint64_t seed, uint32_t t, int64_t j) noexcept {
        uint64_t x = seed ^ (UINT64_C(0x9e3779b97f4a7c15) * (t + 1)) ^ (UINT64_C(0xd1b54a32d192ed03) * uint64_t(j));
        x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
        x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
        x ^= x >> 31;
        return double(x >> 11) * (1. / 9007199254740992.);
    }
    static bool condition_passes(const Step &s, uint64_t loop) noexcept {
        switch (s.condition) {
            case kAOfB: {
                const uint32_t b = std::clamp<uint32_t>(s.cond_b, 1, 8), a = std::clamp<uint32_t>(s.cond_a, 1, b);
                return loop % b == a - 1;
            }
            case kFirst: return loop == 0;
            case kNotFirst: return loop != 0;
            default: return true;
        }
    }

private:
    struct TrackRun {
        int64_t next = 0;
        double last_pos = 0;
        uint32_t speed = k16;
        bool started = false, on = true;
        // Voice
        bool sounding = false, skipped = false, gate_high = false;
        double gate_end = 0;  // in steps; infinity = held by a following tie
        uint32_t voices = 1, retrig = 0;
        float pitch[kKeys]{}, velocity[kKeys]{};
        float mod1 = 0, mod2 = 0;
        int32_t shown = -1;
    };

    static double step_time(int64_t j, double delay) noexcept {
        return double(j) + ((j & 1) ? delay : 0.);
    }
    void release(uint32_t t) noexcept {
        tr_[t].sounding = false;
        tr_[t].retrig = 0;
    }
    // When the note that step j started (or extended) releases, in steps.
    double gate_end(const Pattern *p, uint32_t t, int64_t j, double delay) const noexcept {
        const uint32_t len = length_of(p, t);
        const Step &s = row(p, t, uint32_t(uint64_t(j) % len));
        if (len > 1 && row(p, t, uint32_t(uint64_t(j + 1) % len)).kind == kTie)
            return std::numeric_limits<double>::infinity();
        const double g = s.gate == 0 ? 1. : std::clamp<double>(s.gate, 1, 100) / 100.;
        const double a = step_time(j, delay), b = step_time(j + 1, delay);
        return a + g * (b - a);
    }

    void advance(const Pattern *p, uint32_t t, double beat, double delay, bool audible) noexcept {
        TrackRun &r = tr_[t];
        const uint32_t speed = speed_of(p, t);
        const double pos = beat * kStepsPerBeat[speed];
        // First call, after a reset, a speed change, a backwards jump or a big forward jump: resync to the
        // next step without playing the ones in between. A fresh start inside the first half step plays step 0.
        const bool fresh = !r.started;
        if (fresh || speed != r.speed || pos < r.last_pos - 1e-9 || pos > r.last_pos + 4.0) {
            release(t);
            r.started = true;
            r.speed = speed;
            int64_t j = int64_t(std::ceil(std::max(pos, 0.0) - 1e-9));
            for (int back = 0; back < 2 && j > 0 && step_time(j - 1, delay) >= pos - 1e-9; ++back) --j;
            if (fresh && pos < 0.5) j = 0;
            r.next = j;
        }
        r.last_pos = pos;
        for (int guard = 0; guard < 4 && pos + 1e-9 >= step_time(r.next, delay); ++guard) {
            play(p, t, r.next, delay, audible);
            ++r.next;
        }
        if (r.sounding && pos + 1e-9 >= r.gate_end) release(t);
    }

    void play(const Pattern *p, uint32_t t, int64_t j, double delay, bool audible) noexcept {
        TrackRun &r = tr_[t];
        const uint32_t len = length_of(p, t);
        const uint32_t local = uint32_t(uint64_t(j) % len);
        const uint64_t loop = uint64_t(j) / len;
        const Step &s = row(p, t, local);
        r.shown = int32_t(local);
        if (!audible) return;  // run off, track off or muted: only the playhead moves, mods hold
        if (s.kind == kRest) {
            release(t);
            r.skipped = false;
            return;
        }
        r.mod1 = clamp01(s.mod1);
        r.mod2 = clamp01(s.mod2);
        if (s.kind == kTie) {
            if (r.sounding && !r.skipped) r.gate_end = gate_end(p, t, j, delay);
            return;
        }
        // A note.
        const bool passes = condition_passes(s, loop) &&
                            (s.chance >= 100 || hash01(seed_, t, j) * 100. < double(s.chance));
        if (!passes) {
            release(t);
            r.skipped = true;
            return;
        }
        r.skipped = false;
        if (r.gate_high) r.retrig = retrig_frames_;  // legato: drop the gate briefly so envelopes retrigger
        r.sounding = true;
        r.voices = std::clamp<uint32_t>(s.key_count, 1, kKeys);
        const float vel = clamp01(s.velocity);
        for (uint32_t c = 0; c < r.voices; ++c) {
            r.pitch[c] = key_to_volts(s.keys[c]);
            r.velocity[c] = vel;
        }
        r.gate_end = gate_end(p, t, j, delay);
    }

    void write(Outputs &o, uint32_t t, uint32_t i) noexcept {
        TrackRun &r = tr_[t];
        bool any = false;
        for (uint32_t c = 0; c < o.channels[t]; ++c) {
            const bool on = r.sounding && c < r.voices && r.retrig == 0;
            any |= on;
            if (o.pitch[t][c]) o.pitch[t][c][i] = r.pitch[c];
            if (o.gate[t][c]) o.gate[t][c][i] = on ? 1.f : 0.f;
            if (o.velocity[t][c]) o.velocity[t][c][i] = r.velocity[c];
        }
        if (o.mod1[t]) o.mod1[t][i] = r.mod1;
        if (o.mod2[t]) o.mod2[t][i] = r.mod2;
        r.gate_high = any;
        if (r.retrig) --r.retrig;
    }
    static float clamp01(float x) noexcept { return std::isfinite(x) ? std::clamp(x, 0.f, 1.f) : 0.f; }

    std::array<TrackRun, kTracks> tr_{};
    double rate_ = 48000;
    uint64_t seed_ = 0;
    uint32_t retrig_frames_ = 48;
    int64_t last_bar_ = 0;
    bool was_advancing_ = false;
};

}  // namespace seqk

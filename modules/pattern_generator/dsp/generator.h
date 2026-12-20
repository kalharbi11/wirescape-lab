// SPDX-License-Identifier: GPL-3.0-only
// Pattern Generator kernel: builds a whole Sequencer pattern from a curated style (styles.h), with density, mutate,
// fills, key/scale, and an evolving set of dice. Original code (workshop item `sequence-generator`).
// Ideas credited in DESIGN.md: Euclidean rhythms (Toussaint, Bjorklund), density thresholds over weighted steps (the
// idea behind Mutable Instruments Grids, none of its tables), lock/re-roll evolution (the Music Thing Turing Machine
// and Marbles "deja vu" concept, no code), SplitMix64-style hashing (public domain).
// Plain C++17 and the standard library only: no SDK, no allocation, no I/O. `build` is pure: same settings + same
// dice = same pattern.
#pragma once
#include "../../sequencer/dsp/sequencer.h"
#include "styles.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace pgk {

inline constexpr uint32_t kLanes = 4, kMaxSteps = 64, kMaxSeed = 9999;
inline constexpr const char *kKeyOptions[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
inline constexpr const char *kEveryOptions[] = {"1", "2", "4", "8", "16"};
inline constexpr uint32_t kEveryBars[] = {1, 2, 4, 8, 16};
inline constexpr const char *kLane4Options[] = {"bass", "chords"};
inline constexpr const char *kLengthOptions[] = {"style", "1", "2", "4"};
inline constexpr int32_t kDrumBase[3] = {36, 60, 60};  // T1 adds the key: a tuned kick stays in key
inline constexpr int32_t kAltOffset = 7;               // alternate sound (open hat, rim): +7 semitones
inline constexpr int32_t kChordBase = 48;              // chord roots from C3 + key

struct Settings {
    uint32_t style = 0, variant = 1;  // variant 1..3
    float density = .5f, mutate = 0, evolve = 0, fills = .5f, shuffle = 1;  // 0..1, shuffle 0..2
    uint32_t key = 9, scale = kScaleStyle, octave = 2, lane4 = 0, length = 0;
    bool operator==(const Settings &o) const noexcept {
        return style == o.style && variant == o.variant && density == o.density && mutate == o.mutate &&
               evolve == o.evolve && fills == o.fills && shuffle == o.shuffle && key == o.key && scale == o.scale &&
               octave == o.octave && lane4 == o.lane4 && length == o.length;
    }
    bool operator!=(const Settings &o) const noexcept { return !(*this == o); }
    // Clamp everything into range (garbage in -> a valid pattern out).
    Settings sane() const noexcept {
        Settings s = *this;
        auto u = [](float x, float hi) { return std::isfinite(x) ? std::clamp(x, 0.f, hi) : 0.f; };
        s.style = std::min(style, kStyleCount - 1);
        s.variant = std::clamp<uint32_t>(variant, 1, 3);
        s.density = std::isfinite(density) ? std::clamp(density, 0.f, 1.f) : .5f;
        s.mutate = u(mutate, 1); s.evolve = u(evolve, 1); s.fills = u(fills, 1);
        s.shuffle = std::isfinite(shuffle) ? std::clamp(shuffle, 0.f, 2.f) : 1.f;
        s.key = key % 12; s.scale = std::min(scale, kScaleCount - 1);
        s.octave = std::clamp<uint32_t>(octave, 1, 4); s.lane4 = std::min<uint32_t>(lane4, 1);
        s.length = std::min<uint32_t>(length, 3);
        return s;
    }
};

// ------------------------------------------------------------------------------------------------- hashing
inline uint64_t mix64(uint64_t x) noexcept {
    x += UINT64_C(0x9e3779b97f4a7c15);
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}
inline uint32_t hash4(uint64_t a, uint64_t b, uint64_t c, uint64_t d) noexcept {
    return uint32_t(mix64(mix64(mix64(mix64(a) ^ b) ^ c) ^ d) >> 32);
}
inline float unit(uint32_t h) noexcept { return float(h >> 8) * (1.f / 16777216.f); }  // [0, 1)

// ------------------------------------------------------------------------------------------------- helpers
inline const Style &style_of(const Settings &s) noexcept { return kStyles[std::min(s.style, kStyleCount - 1)]; }
inline const Variant &variant_of(const Style &st, uint32_t variant) noexcept {
    return st.v[(std::max<uint32_t>(variant, 1) - 1) % std::max<uint32_t>(st.variants, 1)];
}
inline uint32_t slen(const char *s) noexcept {
    uint32_t n = 0;
    while (s && s[n] && n < 64) ++n;
    return n;
}
inline uint32_t weight_of(char c) noexcept {
    if (c >= '1' && c <= '9') return uint32_t(c - '0');
    if (c >= 'a' && c <= 'i') return uint32_t(c - 'a' + 1);
    return 0;
}
inline bool alt_of(char c) noexcept { return c >= 'a' && c <= 'i'; }
inline uint32_t bars_of(const Style &st, const Settings &s) noexcept {
    static constexpr uint32_t k[] = {0, 1, 2, 4};
    return s.length == 0 ? std::max<uint32_t>(st.bars, 1) : k[std::min<uint32_t>(s.length, 3)];
}
// A lane's length: its natural cycle repeated to fill the bars, never shorter than the cycle, at most 64 steps.
inline uint32_t lane_length(uint32_t natural, uint32_t target) noexcept {
    natural = std::clamp<uint32_t>(natural, 1, kMaxSteps);
    const uint32_t reps = std::max<uint32_t>(1, std::min(target, kMaxSteps) / natural);
    return natural * reps;
}
inline const int8_t *scale_semis(const Style &st, const Settings &s) noexcept {
    const uint32_t sc = s.scale == kScaleStyle ? st.scale : s.scale;
    return kScaleSemis[std::min<uint32_t>(sc, kScaleCount - 1)];
}
// Semitones above the root for a scale degree (1-based, any octave; 0 or below wraps down).
inline int32_t degree_semis(const int8_t *sc, int32_t degree) noexcept {
    const int32_t d = degree - 1;
    const int32_t oct = d >= 0 ? d / 7 : -((6 - d) / 7);
    return sc[d - oct * 7] + 12 * oct;
}
// Note code -> semitones; '?' and others return INT32_MIN (pick from the palette).
inline int32_t code_semis(const int8_t *sc, char c) noexcept {
    if (c >= '1' && c <= '7') return degree_semis(sc, c - '0');
    if (c == '8') return 12;
    if (c == '9') return 12 + sc[1];
    if (c == '0') return sc[6] - 12;
    return INT32_MIN;
}
// Metric weight of a free step for an added ornament, per role (0 low, 1 mid, 2 top, 3 bass). bar_steps 16 or 12.
inline float ornament_weight(uint32_t role, uint32_t step, uint32_t bar_steps) noexcept {
    if (bar_steps == 12) {
        static constexpr float t[4][3] = {{.3f, .2f, .5f}, {.2f, .5f, .7f}, {.7f, .5f, .8f}, {.3f, .3f, .6f}};
        return t[std::min<uint32_t>(role, 3)][step % 3];
    }
    static constexpr float t[4][4] = {{.3f, .25f, .5f, .7f}, {.2f, .5f, .6f, .8f}, {.7f, .6f, 1.f, .6f},
                                      {.3f, .4f, .7f, .5f}};
    return t[std::min<uint32_t>(role, 3)][step % 4];
}
inline float velocity_of(uint32_t w) noexcept { return std::min(1.f, .30f + .07f * float(w)); }
inline uint8_t chance_of(uint32_t w) noexcept { return w <= 3 ? uint8_t(45 + 13 * w) : 100; }

// Euclid k of n, rotated by r: step i is a hit when ((i + r) * k) mod n < k.
inline bool euclid(uint32_t i, uint32_t k, uint32_t n, uint32_t r) noexcept {
    return n && k && (((i + r) * k) % n) < k;
}

// ------------------------------------------------------------------------------------------------- generator
class Generator {
public:
    // Dice for generation 0 of a seed.
    void reset(uint32_t seed) noexcept {
        seed_ = seed;
        gen_ = 0;
        for (uint32_t l = 0; l < kLanes; ++l)
            for (uint32_t i = 0; i < kMaxSteps; ++i) dice_[l][i] = hash4(seed, l, i, 0);
    }
    // One evolve step: each die is re-rolled with probability `amount` (0 = nothing changes).
    void evolve(float amount) noexcept {
        ++gen_;
        const float a = std::isfinite(amount) ? std::clamp(amount, 0.f, 1.f) : 0.f;
        for (uint32_t l = 0; l < kLanes; ++l)
            for (uint32_t i = 0; i < kMaxSteps; ++i)
                if (unit(hash4(seed_ ^ 0xe5e5u, l, i, gen_)) < a) dice_[l][i] = hash4(seed_, l, i, gen_);
    }
    uint32_t generation() const noexcept { return gen_; }
    uint32_t seed() const noexcept { return seed_; }
    const uint32_t (&dice() const noexcept)[kLanes][kMaxSteps] { return dice_; }
    // State restore. Returns false on nonsense.
    bool restore(uint32_t seed, uint32_t gen, const uint32_t (&d)[kLanes][kMaxSteps]) noexcept {
        if (seed > kMaxSeed) return false;
        seed_ = seed; gen_ = gen;
        std::memcpy(dice_, d, sizeof(dice_));
        return true;
    }

    // The whole pattern for these settings and the current dice; swing[t] = 50..75 per track.
    void build(const Settings &raw, seqk::Pattern &out, uint8_t (&swing)[kLanes]) const noexcept {
        const Settings s = raw.sane();
        const Style &st = style_of(s);
        const Variant &v = variant_of(st, s.variant), &v0 = st.v[0];
        std::memset(&out, 0, sizeof(out));
        out.format = seqk::kFormat;
        const float mutate = std::max(s.mutate, .35f * s.evolve);
        const uint32_t target = bars_of(st, s) * st.bar_steps;
        for (uint32_t l = 0; l < kLanes; ++l) {
            const float sw = 50.f + (float(st.swing[l]) - 50.f) * s.shuffle;
            swing[l] = uint8_t(std::lround(std::clamp(sw, 50.f, 75.f)));
            auto &tr = out.tracks[l];
            tr.speed = st.speed;
            tr.count = kMaxSteps;
            for (auto &step : tr.steps) step = rest();
        }
        char buf[3][kMaxSteps + 1];
        const char *lanes[3] = {v.low ? v.low : v0.low, v.mid ? v.mid : v0.mid, v.top ? v.top : v0.top};
        if (s.style == kEuclid) {
            // Density sets k, mutate rotates; anchors on the first hit.
            const uint32_t k[3] = {2 + uint32_t(std::lround(s.density * 6)), 2 + uint32_t(std::lround(s.density * 6)),
                                   5 + uint32_t(std::lround(s.density * 10))};
            for (uint32_t l = 0; l < 3; ++l) {
                const uint32_t rot = l == 1 ? 4 + uint32_t(unit(dice_[l][0]) * 16.f * mutate)
                                            : uint32_t(unit(dice_[l][0]) * 16.f * mutate);
                for (uint32_t i = 0; i < 16; ++i)
                    buf[l][i] = euclid(i, std::min<uint32_t>(k[l], 16), 16, rot) ? (i % 4 == 0 ? '8' : '6') : '.';
                buf[l][16] = 0;
                lanes[l] = buf[l];
            }
        }
        for (uint32_t l = 0; l < 3; ++l) drum_lane(s, st, l, lanes[l], target, mutate, out.tracks[l]);
        if (s.lane4 == 1) chord_lane(s, st, v, v0, target, mutate, out.tracks[3]);
        else bass_lane(s, st, v, v0, target, mutate, out.tracks[3]);
    }

    // Preview cell for the pane (see the Contract): 3 bits level | 6 bits pitch offset << 3.
    static uint32_t preview(const seqk::Pattern &p, const Settings &raw, uint32_t lane, uint32_t row) noexcept {
        const Settings s = raw.sane();
        if (lane >= kLanes || row >= kMaxSteps) return 0;
        const auto &tr = p.tracks[lane];
        if (row >= seqk::Sequencer::length_of(&p, lane)) return 0;
        const seqk::Step &st = tr.steps[row];
        if (st.kind == seqk::kTie) return 1;
        if (st.kind != seqk::kNote) return 0;
        uint32_t level = st.velocity < .5f ? 2 : st.velocity < .8f ? 3 : 4;
        if (st.chance < 100 || st.condition != seqk::kAlways) level += 3;
        int32_t off = 0;
        if (lane < 3) off = st.keys[0] != base_key(s, lane) ? 1 : 0;
        else if (s.lane4 == 0) off = st.keys[0] - (bass_root(s) - 12);
        else off = st.keys[0] - (kChordBase + int32_t(s.key) - 12);
        return level | uint32_t(std::clamp(off, 0, 63)) << 3;
    }
    static int32_t base_key(const Settings &s, uint32_t lane) noexcept {
        return lane == 0 ? kDrumBase[0] + int32_t(s.key % 12) : kDrumBase[std::min<uint32_t>(lane, 2)];
    }
    static int32_t bass_root(const Settings &s) noexcept {
        return 12 * (int32_t(std::clamp<uint32_t>(s.octave, 1, 4)) + 1) + int32_t(s.key % 12);
    }

private:
    static seqk::Step rest() noexcept {
        seqk::Step r{};
        r.kind = seqk::kRest; r.key_count = 1; r.gate = 50; r.chance = 100; r.cond_a = 1; r.cond_b = 1;
        r.velocity = .8f;
        for (auto &k : r.keys) k = 60;
        return r;
    }
    float u(uint32_t lane, uint32_t i, uint32_t salt) const noexcept {
        return unit(hash4(dice_[lane][i % kMaxSteps], salt, lane, i));
    }
    static bool keeps(uint32_t w, float density) noexcept {
        if (density >= .5f) return true;
        return float(w) >= 1.f + (.5f - density) * 2.f * 8.f - 1e-4f;
    }
    // Fill condition for the last bar of a 4-bar phrase, or false when the lane can't carry one.
    static bool fill_cond(uint32_t len, uint32_t bar_steps, uint8_t &b) noexcept {
        if (bar_steps == 0 || len % bar_steps) return false;
        const uint32_t bars = len / bar_steps;
        if (bars == 0 || bars > 4 || 4 % bars) return false;
        b = uint8_t(4 / bars);
        return true;
    }

    void drum_lane(const Settings &s, const Style &st, uint32_t l, const char *str, uint32_t target, float mutate,
                   seqk::Track &tr) const noexcept {
        const uint32_t n = std::max<uint32_t>(1, slen(str));
        const uint32_t len = lane_length(n, target);
        tr.length = len;
        uint8_t w[kMaxSteps]{};
        bool alt[kMaxSteps]{};
        for (uint32_t i = 0; i < len; ++i) {
            const char c = str ? str[i % n] : '.';
            w[i] = uint8_t(weight_of(c));
            alt[i] = alt_of(c);
        }
        // Density down: drop low weights. Mutate: drop, then move ornaments (anchors only above 80 %).
        for (uint32_t i = 0; i < len; ++i) {
            if (!w[i]) continue;
            const bool movable = w[i] < 9 || mutate > .8f;
            if (!keeps(w[i], s.density) || (movable && u(l, i, 1) < mutate * .3f)) { w[i] = 0; continue; }
            if (movable && u(l, i, 2) < mutate * .35f) {
                const uint32_t j = (i + (u(l, i, 3) < .5f ? len - 1 : 1)) % len;
                if (!w[j] && j > i) {  // moves forward only once per pass, so a hit is not moved twice
                    w[j] = w[i]; alt[j] = alt[i]; w[i] = 0;
                    ++i;
                } else if (!w[j]) {
                    w[j] = w[i]; alt[j] = alt[i]; w[i] = 0;
                }
            }
        }
        // Density up and mutate: ghosts on metrically weighted free steps.
        for (uint32_t i = 0; i < len; ++i) {
            if (w[i]) continue;
            const float orn = ornament_weight(l, i % st.bar_steps, st.bar_steps);
            const float p = std::max(0.f, s.density - .5f) * 2.f * orn * .9f + mutate * .12f * orn;
            if (u(l, i, 4) < p) w[i] = 2;
        }
        const int32_t base = base_key(s, l);
        for (uint32_t i = 0; i < len; ++i) {
            if (!w[i]) continue;
            tr.steps[i] = drum_step(base + (alt[i] ? kAltOffset : 0), w[i], alt[i] ? std::max<uint8_t>(st.gates[l], 80)
                                                                                     : st.gates[l],
                                    l, i, mutate);
        }
        // Fills: only free steps of the last bar, on the phrase's last bar via A:B.
        uint8_t b = 1;
        if (s.fills > 0 && fill_cond(len, st.bar_steps, b)) {
            const uint32_t bar0 = len - st.bar_steps;
            for (uint32_t k = 0; k < st.bar_steps; ++k) {
                const uint32_t i = bar0 + k;
                if (tr.steps[i].kind != seqk::kRest) continue;
                const uint32_t from_end = st.bar_steps - k;  // 1 = last step
                float p = 0;
                uint32_t fw = 0;
                bool fill_alt = false;
                if (l == 1 && from_end <= 4) { p = 1.f - .15f * float(from_end - 1); fw = 4 + (4 - from_end); }
                else if (l == 0 && from_end == 2) { p = .8f; fw = 5; }
                else if (l == 2 && (from_end == 2 || from_end == 1)) { p = .9f; fw = 6; fill_alt = from_end == 2; }
                if (fw && u(l, i, 6) < p * s.fills) {
                    seqk::Step f = drum_step(base + (fill_alt ? kAltOffset : 0), fw, fill_alt ? 80 : st.gates[l], l, i, 0);
                    f.chance = 100;
                    if (b > 1) { f.condition = seqk::kAOfB; f.cond_a = b; f.cond_b = b; }
                    tr.steps[i] = f;
                }
            }
        }
    }
    seqk::Step drum_step(int32_t key, uint32_t w, uint8_t gate, uint32_t l, uint32_t i, float mutate) const noexcept {
        seqk::Step x = seqk::note_step(std::clamp(key, 0, 127), velocity_of(w), std::clamp<uint8_t>(gate, 1, 100));
        x.velocity = std::clamp(x.velocity + (u(l, i, 7) - .5f) * .08f * mutate, .05f, 1.f);
        x.chance = chance_of(w);
        return x;
    }

    void bass_lane(const Settings &s, const Style &st, const Variant &v, const Variant &v0, uint32_t target,
                   float mutate, seqk::Track &tr) const noexcept {
        const Bass &b = v.bass.rhythm || s.style == kEuclid ? v.bass : v0.bass;
        char ebuf[17];
        const char *rhythm = b.rhythm;
        if (s.style == kEuclid) {
            const uint32_t k = 3 + uint32_t(std::lround(s.density * 4));
            const uint32_t rot = 3 + uint32_t(unit(dice_[3][0]) * 16.f * mutate);
            for (uint32_t i = 0; i < 16; ++i) ebuf[i] = euclid(i, k, 16, rot) ? (i == 0 ? '9' : '7') : '.';
            ebuf[16] = 0;
            rhythm = ebuf;
        }
        const uint32_t n = std::max<uint32_t>(1, slen(rhythm));
        const uint32_t len = lane_length(n, target);
        tr.length = len;
        const char *notes = b.notes && slen(b.notes) == n ? b.notes : nullptr;
        const char *pal = b.palette && *b.palette ? b.palette : "1";
        const uint32_t np = slen(pal);
        const int8_t *sc = scale_semis(st, s);
        const int32_t root = bass_root(s);
        bool sounding = false;  // a kept note precedes (ties only follow a kept note)
        for (uint32_t i = 0; i < len; ++i) {
            const char c = rhythm ? rhythm[i % n] : '.';
            if (c == '-') {
                if (sounding) { tr.steps[i] = tie_step(b.gate); }
                continue;
            }
            uint32_t w = weight_of(c);
            if (w && (!keeps(w, s.density) || (w < 9 && u(3, i, 1) < mutate * .2f))) w = 0;
            if (!w) {
                const float orn = ornament_weight(3, i % st.bar_steps, st.bar_steps);
                const float p = std::max(0.f, s.density - .5f) * 2.f * orn * .5f;
                const bool tie_next = rhythm && rhythm[(i + 1) % n] == '-';
                if (c == '.' && !tie_next && u(3, i, 4) < p) w = 3;
            }
            if (!w) { sounding = false; continue; }
            // Pitch: the written degree, or a palette pick (strong steps mostly take the first entry).
            int32_t semis = notes ? code_semis(sc, notes[i % n]) : INT32_MIN;
            if (semis != INT32_MIN && u(3, i, 8) < mutate * .45f) semis = INT32_MIN;
            if (semis == INT32_MIN) {
                uint32_t idx = 0;
                if (!(w >= 8 && u(3, i, 9) >= mutate)) {
                    const float r = u(3, i, 10);
                    idx = std::min<uint32_t>(np - 1, uint32_t(r * r * float(np)));
                }
                semis = code_semis(sc, pal[idx]);
                if (semis == INT32_MIN) semis = 0;
            }
            seqk::Step x = seqk::note_step(std::clamp(root + semis, 0, 127), velocity_of(w), b.gate);
            x.chance = w <= 3 ? uint8_t(60 + 10 * w) : 100;
            tr.steps[i] = x;
            sounding = true;
        }
    }
    static seqk::Step tie_step(uint8_t gate) noexcept {
        seqk::Step t = rest();
        t.kind = seqk::kTie;
        t.gate = std::clamp<uint8_t>(gate, 1, 100);
        return t;
    }

    void chord_lane(const Settings &s, const Style &st, const Variant &v, const Variant &v0, uint32_t target,
                    float mutate, seqk::Track &tr) const noexcept {
        const char *rhythm = v.stabs ? v.stabs : v0.stabs ? v0.stabs : kDefaultStabs;
        const char *prog = v.prog ? v.prog : v0.prog ? v0.prog : "1";
        const uint32_t n = std::max<uint32_t>(1, slen(rhythm)), np = std::max<uint32_t>(1, slen(prog));
        const uint32_t len = lane_length(n, std::max(target, np * st.bar_steps));
        tr.length = len;
        const int8_t *sc = scale_semis(st, s);
        const int32_t base = kChordBase + int32_t(s.key);
        for (uint32_t i = 0; i < len; ++i) {
            uint32_t w = weight_of(rhythm[i % n]);
            if (w && (!keeps(w, s.density) || (w < 9 && u(3, i, 1) < mutate * .3f))) w = 0;
            if (!w) {
                const float orn = ornament_weight(3, i % st.bar_steps, st.bar_steps);
                if (u(3, i, 4) < std::max(0.f, s.density - .5f) * 2.f * orn * .3f) w = 3;
            }
            if (!w) continue;
            const char pc = prog[(i / st.bar_steps) % np];
            const int32_t deg = pc >= '1' && pc <= '7' ? pc - '0' : 1;
            seqk::Step x = seqk::note_step(60, velocity_of(w), 35);
            x.key_count = 4;
            for (uint32_t k = 0; k < 4; ++k) x.keys[k] = std::clamp(base + degree_semis(sc, deg + 2 * int32_t(k)), 0, 127);
            x.keys[4] = x.keys[0];
            x.chance = chance_of(w);
            tr.steps[i] = x;
        }
    }

    uint32_t dice_[kLanes][kMaxSteps]{};
    uint32_t seed_ = 0, gen_ = 0;
};

}  // namespace pgk

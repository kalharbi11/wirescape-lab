// SPDX-License-Identifier: GPL-3.0-only
// Lush Reverb kernel: a port of CloudSeedCore (GhostNoteAudio/CloudSeedCore, commit
// deb21ded9eb7dad9b3ff94ce1ba96a963716594e), MIT, copyright (c) 2024 Ghost Note Audio. The MIT notice is in
// LICENSE-MIT.txt; DESIGN.md maps every part to its upstream file and lists what is ours.
//
// Plain C++17 without the SDK, so another module can reuse it. The caller owns the memory. After prepare() nothing
// allocates, locks or does I/O. With settled settings the wet output is upstream's: the float and double mixes in the
// formulas below are upstream's and must stay as they are. Everything that moves (delay changes, stage counts,
// freeze, bloom) is ours, because upstream jumps there.
//
// Use: set() when a setting changed, tick() every kTick samples counted from reset(), process() for up to the rest of
// the tick. The output doesn't depend on how the caller splits a tick.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace lush {
constexpr double kPi = 3.14159265358979323846; // upstream's M_PI
constexpr int kLines = 12, kEarlyStages = 12, kLateStages = 8, kMaxTaps = 256, kBloomTaps = 64;
constexpr int kTick = 32;
constexpr int kModGroup = 8;      // upstream ModulationUpdateRate
constexpr float kLoopLimit = 4.f; // loop governor (ours): what a line feeds back never exceeds this; transparent below
constexpr float kTiny = 1e-20f;   // the engine doesn't flush denormals to zero, and the web can't

// Exact for anything above about 1e-12, zero for anything that could become a denormal, and no branch.
inline float flush(float v) { return (v + kTiny) - kTiny; }
inline float db_to_gain(float db) { return powf(10, db * 0.05f); } // Utils::DB2Gainf
inline float unit_clamp(float v) { return std::min(1.f, std::max(0.f, v)); }
inline void approach(float &v, float target, float step) {
    if (v != target) v = v < target ? std::min(target, v + step) : std::max(target, v - step);
}

// What the engine is asked to do, in upstream's scaled units (ScaleParam in its Parameters.h).
struct Settings {
    float input_mix = 0.f;
    bool low_cut_on = false, high_cut_on = false;
    double low_cut = 20., high_cut = 20000.;
    float early_gain = 0.f, late_gain = 1.f; // linear
    double predelay_ms = 0.;
    bool taps_on = false;
    int tap_count = 1;
    double tap_decay = 1., tap_length_ms = 1000.;
    double early_stages = 0.; // 0 = off; whole stages, rounded (a half-mixed allpass inside the loop would eat the tail)
    double early_delay_ms = 20., early_mod_ms = 0., early_rate = 0., early_feedback = .7;
    bool tap_post = true; // LateMode: take the output after the diffuser and the filters
    int line_count = 12;
    double late_stages = 4.; // 0 = off
    double line_size_ms = 100., line_mod_ms = 0., line_decay_s = 2., line_rate = 0.;
    double late_delay_ms = 30., late_mod_ms = 0., late_rate = 0., late_feedback = .7;
    bool late_interpolation = true;
    bool low_shelf_on = false, high_shelf_on = false, lowpass_on = false;
    double low_freq = 100., high_freq = 5000., cutoff = 20000., low_gain_db = 0., high_gain_db = 0.;
    double cross_seed = 0.;
    int seed_tap = 0, seed_diffusion = 0, seed_delay = 0, seed_post = 0;
    // Ours. At these defaults they change nothing.
    float bloom = 0.f; // 0..1
    bool freeze = false;
    float loop_limit = kLoopLimit;
    bool upstream_silence = false; // proof only: see OnePole
};

// LcgRandom + RandomBuffer, without the vectors.
struct Series {
    uint64_t a, b;
    float cross;
    Series(int seed, float cross_seed) : a(uint64_t(int64_t(seed))), b(~uint64_t(int64_t(seed))), cross(cross_seed) {}
    static float step(uint64_t &x) {
        x = (UINT64_C(22695477) * x + 1) & 0xFFFFFFFFu;
        return float(uint32_t(x)) / float(UINT32_MAX);
    }
    float next() {
        const float va = step(a), vb = step(b);
        return va * (1 - cross) + vb * cross;
    }
};

// Upstream takes its LFO start phases from std::rand() without seeding it. This is the Microsoft runtime's rand()
// from its default seed, so every platform starts the way upstream does on Windows.
struct StartPhases {
    uint32_t state = 1;
    int next() {
        state = state * 214013u + 2531011u;
        return int((state >> 16) & 0x7fff);
    }
    float delay() { return float(0.01 + 0.98 * (float(next()) / 32767.f)); }
    float allpass() { return float(0.01 + 0.98 * next() / 32767.f); }
};

struct Ring {
    float *data = nullptr;
    int size = 0, write = 0, filled = 0; // anything older than `filled` reads as silence, so clearing costs nothing
    void attach(float *p, int n) { data = p; size = n; clear(); }
    void clear() { write = 0; filled = 0; }
    bool warm() const { return filled >= size; }
    int index(int delay) const { // 1 is the newest sample
        const int i = write - delay;
        return i < 0 ? i + size : i;
    }
    float at(int delay) const { return delay > filled ? 0.f : data[index(delay)]; }
    float lerp(int delay, float fraction) const { return at(delay) * (1 - fraction) + at(delay + 1) * fraction; }
    void push(float v) {
        data[write] = v;
        if (++write >= size) write = 0;
        if (filled < size) ++filled;
    }
};

// Upstream's stepped LFO on a delay length. A new length crossfades between two taps instead of jumping.
struct Tap {
    float phase = 0.f, start_phase = 0.f;
    int cur = 100, next = 100, want = 100, fade = 0;
    int a0 = 100, a1 = 100;   // whole samples of the current and the next tap
    float g0 = 0.f, g1 = 0.f; // and their fractions
    void restart() {
        phase = start_phase;
        cur = next = want = a0 = a1 = 100; // upstream constructs with 100 and first updates after one group
        fade = 0;
        g0 = g1 = 0.f;
    }
    void snap() { cur = next = want; fade = 0; }
    bool fading() const { return next != cur; }
    void finish_fade() { cur = next; a0 = a1; g0 = g1; fade = 0; }
    static void split(int length, float amount, float mod, bool allpass, int &whole, float &fraction) {
        if (allpass && amount >= float(length)) amount = float(length - 1);
        float total = float(length) + amount * mod;
        if (allpass && total < 1.f) total = 1.f; // upstream only catches <= 0, and delay 0 reads the oldest sample
        if (total < 0.f) total = 0.f; // ours; only a crossfade at extreme Motion gets here
        whole = int(total);
        fraction = total - float(whole);
    }
    void update(float amount, float rate, bool allpass) { // once per group of 8 samples
        phase += rate * kModGroup;
        if (phase > 1) phase = float(std::fmod(phase, 1.0));
        const float mod = sinf(float(phase * 2 * kPi));
        if (!fading() && want != cur) next = want;
        split(cur, amount, mod, allpass, a0, g0);
        if (fading()) split(next, amount, mod, allpass, a1, g1);
    }
};

struct Speeds { // per-sample steps of our fades
    int fade_length = 1;
    float fade_step = 1.f, weight_step = 1.f;
};

// ModulatedDelay.h
struct DelayLine {
    Ring ring;
    Tap tap;
    int counter = 0;
    void restart() { ring.clear(); tap.restart(); counter = 0; }
    void process(float *io, int n, float amount, float rate, const Speeds &speeds) {
        for (int i = 0; i < n;) {
            if (counter >= kModGroup) { tap.update(amount, rate, false); counter = 0; }
            const int end = std::min(n, i + kModGroup - counter);
            counter += end - i;
            if (ring.warm() && !tap.fading()) {
                int w = ring.write, a = ring.index(tap.a0), b = a - 1;
                const int size = ring.size;
                if (b < 0) b += size;
                const float ga = 1 - tap.g0, gb = tap.g0;
                float *d = ring.data;
                if (end - i == kModGroup && tap.a0 >= kModGroup && std::max(w, std::max(a, b)) + kModGroup <= size) {
                    float v[kModGroup], *x = io + i;
                    for (int j = 0; j < kModGroup; ++j) v[j] = d[a + j] * ga + d[b + j] * gb;
                    for (int j = 0; j < kModGroup; ++j) d[w + j] = x[j];
                    for (int j = 0; j < kModGroup; ++j) x[j] = v[j];
                    w += kModGroup;
                    ring.write = w == size ? 0 : w;
                    i = end;
                    continue;
                }
                for (; i < end; ++i) {
                    d[w] = io[i];
                    io[i] = d[a] * ga + d[b] * gb;
                    if (++w >= size) w = 0;
                    if (++a >= size) a = 0;
                    if (++b >= size) b = 0;
                }
                ring.write = w;
                continue;
            }
            for (; i < end; ++i) {
                ring.push(io[i]);
                float v = ring.lerp(tap.a0 + 1, tap.g0);
                if (tap.fading()) {
                    v += (ring.lerp(tap.a1 + 1, tap.g1) - v) * (float(tap.fade) * speeds.fade_step);
                    if (++tap.fade >= speeds.fade_length) tap.finish_fade();
                }
                io[i] = v;
            }
        }
    }
};

// ModulatedAllpass.h. `weight` fades the whole stage in or out; 1 is upstream.
struct Allpass {
    Ring ring;
    Tap tap;
    int counter = 0;
    float weight = 0.f, amount = 0.f, rate = 0.f;
    bool active = false;
    void retire(float target) { // on the tick, so that block sizes can't move it
        const bool was = active;
        active = weight != 0.f || target != 0.f;
        if (was && !active) { ring.clear(); tap.snap(); }
    }
    void restart() { ring.clear(); tap.restart(); counter = 0; }
    void process(float *io, int n, float feedback, bool interpolate, float target, const Speeds &speeds) {
        if (!active) return;
        for (int i = 0; i < n;) {
            if (counter >= kModGroup) { tap.update(amount, rate, true); counter = 0; }
            const int end = std::min(n, i + kModGroup - counter);
            counter += end - i;
            if (interpolate && ring.warm() && !tap.fading() && weight == 1.f && target == 1.f) {
                // Settled: the same arithmetic as below with the bookkeeping pulled out.
                int w = ring.write, a = ring.index(tap.a0), b = a - 1;
                const int size = ring.size;
                if (b < 0) b += size;
                const float ga = 1 - tap.g0, gb = tap.g0;
                float *d = ring.data;
                if (end - i == kModGroup && tap.a0 >= kModGroup && std::max(w, std::max(a, b)) + kModGroup <= size) {
                    // A whole group without overlap or wrap-around: plain loops the compiler can vectorise.
                    float delayed[kModGroup], v[kModGroup], *x = io + i;
                    for (int j = 0; j < kModGroup; ++j) delayed[j] = d[a + j] * ga + d[b + j] * gb;
                    for (int j = 0; j < kModGroup; ++j) v[j] = flush(x[j] + delayed[j] * feedback);
                    for (int j = 0; j < kModGroup; ++j) x[j] = delayed[j] - v[j] * feedback;
                    for (int j = 0; j < kModGroup; ++j) d[w + j] = v[j];
                    w += kModGroup;
                    ring.write = w == size ? 0 : w;
                    i = end;
                    continue;
                }
                for (; i < end; ++i) {
                    const float delayed = d[a] * ga + d[b] * gb;
                    const float v = flush(io[i] + delayed * feedback);
                    d[w] = v;
                    io[i] = delayed - v * feedback;
                    if (++w >= size) w = 0;
                    if (++a >= size) a = 0;
                    if (++b >= size) b = 0;
                }
                ring.write = w;
                continue;
            }
            for (; i < end; ++i) {
                float delayed = interpolate ? ring.lerp(tap.a0, tap.g0) : ring.at(tap.a0);
                if (tap.fading()) {
                    const float other = interpolate ? ring.lerp(tap.a1, tap.g1) : ring.at(tap.a1);
                    delayed += (other - delayed) * (float(tap.fade) * speeds.fade_step);
                    if (++tap.fade >= speeds.fade_length) tap.finish_fade();
                }
                const float x = io[i];
                const float v = flush(x + delayed * feedback);
                ring.push(v);
                const float y = delayed - v * feedback;
                approach(weight, target, speeds.weight_step);
                io[i] = weight == 1.f ? y : x + weight * (y - x);
            }
        }
    }
};

// Hp1.h / Lp1.h. Upstream's silence test forgets the sign: on exact zeros any negative state counts as silent, so the
// highpass stores it and lets it out as a step with the next sound. We compare the size; `signed_test` is for the proof.
struct OnePole {
    float b0 = 1.f, a1 = 0.f, low = 0.f, on = 0.f;
    bool signed_test = false;
    bool below(float limit) const { return (signed_test ? low : fabsf(low)) < limit; }
    void set(double hz, float fs) {
        float cutoff = float(hz);
        if (cutoff >= fs * 0.5f) cutoff = fs * 0.499f;
        const double x = 2.0f * kPi * cutoff / fs;
        const float nn = (2.0f - cosf(float(x)));
        const float alpha = nn - sqrtf(nn * nn - 1);
        a1 = alpha;
        b0 = 1 - alpha;
    }
    float highpass(float x) {
        if (x == 0 && below(0.000001f)) return 0.f;
        low = flush(b0 * x + a1 * low);
        return x - low;
    }
    float lowpass(float x) {
        if (x == 0 && below(0.0000001f)) low = 0.f;
        else low = flush(b0 * x + a1 * low);
        return low;
    }
    // Our switch: fades between the dry and the filtered signal, exact at both ends.
    float blend(float x, float filtered, float target, float step) {
        approach(on, target, step);
        return on == 1.f ? filtered : on == 0.f ? x : x + on * (filtered - x);
    }
};

// Biquad.cpp, the two shelves. One set of coefficients serves all lines of a channel.
struct Shelf {
    float b0 = 1.f, b1 = 0.f, b2 = 0.f, a1 = 0.f, a2 = 0.f;
    void set(double hz, double gain, float fs, bool high) {
        const float fs_inverse = 1.0f / fs, fc = std::min(float(hz), .49f * fs); // above half the rate it would be unstable
        const float gain_db = std::min(60.f, std::max(-60.f, float(gain)));
        const float V = powf(10, fabsf(gain_db) / 20.0f);
        const float K = tanf(float(kPi * fc * fs_inverse));
        double norm = 1.0;
        if (!high) {
            if (gain_db >= 0) {
                norm = 1 / (1 + sqrtf(2) * K + K * K);
                b0 = float((1 + sqrtf(2 * V) * K + V * K * K) * norm);
                b1 = float(2 * (V * K * K - 1) * norm);
                b2 = float((1 - sqrtf(2 * V) * K + V * K * K) * norm);
                a1 = float(2 * (K * K - 1) * norm);
                a2 = float((1 - sqrtf(2) * K + K * K) * norm);
            } else {
                norm = 1 / (1 + sqrtf(2 * V) * K + V * K * K);
                b0 = float((1 + sqrtf(2) * K + K * K) * norm);
                b1 = float(2 * (K * K - 1) * norm);
                b2 = float((1 - sqrtf(2) * K + K * K) * norm);
                a1 = float(2 * (V * K * K - 1) * norm);
                a2 = float((1 - sqrtf(2 * V) * K + V * K * K) * norm);
            }
        } else {
            if (gain_db >= 0) {
                norm = 1 / (1 + sqrtf(2) * K + K * K);
                b0 = float((V + sqrtf(2 * V) * K + K * K) * norm);
                b1 = float(2 * (K * K - V) * norm);
                b2 = float((V - sqrtf(2 * V) * K + K * K) * norm);
                a1 = float(2 * (K * K - 1) * norm);
                a2 = float((1 - sqrtf(2) * K + K * K) * norm);
            } else {
                norm = 1 / (V + sqrtf(2 * V) * K + K * K);
                b0 = float((1 + sqrtf(2) * K + K * K) * norm);
                b1 = float(2 * (K * K - 1) * norm);
                b2 = float((1 - sqrtf(2) * K + K * K) * norm);
                a1 = float(2 * (K * K - V) * norm);
                a2 = float((V - sqrtf(2 * V) * K + K * K) * norm);
            }
        }
    }
};
struct ShelfState {
    float x1 = 0.f, x2 = 0.f, y1 = 0.f, y2 = 0.f;
    float process(const Shelf &c, float x) {
        const float y = flush(((c.b0 * x) + (c.b1 * x1) + (c.b2 * x2)) - (c.a1 * y1) - (c.a2 * y2));
        x2 = x1;
        y2 = y1;
        x1 = x;
        y1 = y;
        return y;
    }
    // Off means 0 dB, where the shelf passes its input unchanged: keep the history so switching on is seamless.
    void follow(float x) {
        x2 = x1;
        y2 = y1;
        x1 = y1 = x;
    }
};

// MultitapDelay.h, with the decay worked out up front (upstream calls expf per tap per sample). The three factors stay
// apart because upstream multiplies them in one by one, and a combined gain would round differently.
struct TapTable {
    int count = 0, position[kMaxTaps + kBloomTaps]{};
    float gain[kMaxTaps + kBloomTaps]{}, faded[kMaxTaps + kBloomTaps]{}, total[kMaxTaps + kBloomTaps]{};
};

struct Line {
    DelayLine delay;
    Allpass stages[kLateStages];
    Ring feedback; // upstream feeds back one process buffer late; here that buffer is always 512 samples at 48 kHz
    ShelfState low_shelf, high_shelf;
    OnePole lowpass;
    float envelope = 0.f, weight = 0.f;
    bool active = false;
    float gain_from = 0.f, gain = 0.f, gain_target = 0.f;
    float mod_amount = 0.f, mod_target = 0.f, mod_rate = 0.f, held_mod = 0.f, held_mod_want = 0.f, held_from = 0.f, held_to = 0.f;
    float stage_mod_target[kLateStages]{};
    float seed_delay = 0.f, seed_amount = 0.f, seed_rate = 0.f;
    float stage_seed_amount[kLateStages]{}, stage_seed_rate[kLateStages]{};
    double stage_length[kLateStages]{};
    void silence() {
        delay.ring.clear();
        for (auto &s : stages) s.ring.clear();
        feedback.clear();
        low_shelf = high_shelf = ShelfState{};
        lowpass.low = 0.f;
        envelope = 0.f;
    }
};

class Channel {
public:
    static constexpr double kPreSeconds = 1., kTapSeconds = 3.2;
    static int capacity(double seconds, double sr) { return int(seconds * sr) + 16; }
    static int feedback_delay(double sr) { return int(sr * 512. / 48000. + .5); }
    // The longest line is 1.5 x 1000 ms, the deepest modulation 4 x 2.5 ms; both with margin.
    static int line_capacity(double sr) { return capacity(1.53, sr); }
    static int stage_capacity(double sr) { return capacity(.115, sr); }
    static size_t floats(double sr) {
        return size_t(capacity(kPreSeconds, sr)) + size_t(capacity(kTapSeconds, sr)) +
               size_t(kEarlyStages) * size_t(stage_capacity(sr)) +
               size_t(kLines) * (size_t(line_capacity(sr)) + size_t(kLateStages) * size_t(stage_capacity(sr)) +
                                 size_t(feedback_delay(sr)));
    }
    float *prepare(double sr, bool right, StartPhases &phases, float *memory) {
        rate_ = float(sr);
        samplerate_ = int(sr);
        right_ = right;
        speeds_.fade_length = std::max(8, int(sr * .05));
        speeds_.fade_step = 1.f / float(speeds_.fade_length);
        speeds_.weight_step = float(1. / (sr * .08));
        mod_glide_ = float(std::min(1., kTick / (sr * .1)));
        envelope_release_ = float(std::exp(-1. / (.2 * sr)));
        const auto take = [&memory](Ring &ring, int n) {
            ring.attach(memory, n);
            memory += n;
        };
        take(pre_.ring, capacity(kPreSeconds, sr));
        take(tap_ring_, capacity(kTapSeconds, sr));
        for (auto &s : early_) take(s.ring, stage_capacity(sr));
        for (auto &l : lines_) {
            take(l.delay.ring, line_capacity(sr));
            for (auto &s : l.stages) take(s.ring, stage_capacity(sr));
            take(l.feedback, feedback_delay(sr));
        }
        // Upstream's construction order. Its line diffusers have 12 stages, of which 8 can be reached.
        pre_.tap.start_phase = phases.delay();
        for (auto &s : early_) s.tap.start_phase = phases.allpass();
        for (auto &l : lines_) {
            l.delay.tap.start_phase = phases.delay();
            for (int k = 0; k < 12; ++k) {
                const float p = phases.allpass();
                if (k < kLateStages) l.stages[k].tap.start_phase = p;
            }
        }
        return memory;
    }
    void reset() {
        pre_.restart();
        tap_ring_.clear();
        for (auto &s : early_) s.restart();
        for (auto &l : lines_) {
            l.silence();
            l.delay.restart();
            for (auto &s : l.stages) s.restart();
        }
        high_pass_.low = low_pass_.low = 0.f;
        table_fade_ = -1;
        fresh_ = true;
        tick_at_ = 0;
    }

    // The first call after reset() jumps to the settings; later ones glide.
    void set(const Settings &s) {
        // A held tail keeps its structure: any crossfade inside the loop would cost it level. Changes wait for release.
        const bool keep = s.freeze && !fresh_;
        if (!keep) {
            if (fresh_ || s.cross_seed != now_.cross_seed || s.seed_diffusion != now_.seed_diffusion ||
                s.seed_delay != now_.seed_delay || s.seed_post != now_.seed_post)
                update_seeds(s);
            now_ = s;
            late_gain_target_ = s.late_gain;
            update_lines(s);
        }
        low_cut_target_ = s.low_cut_on ? 1.f : 0.f;
        high_cut_target_ = s.high_cut_on ? 1.f : 0.f;
        high_pass_.set(s.low_cut, rate_);
        low_pass_.set(s.high_cut, rate_);
        pre_.tap.want = std::min(samples(s.predelay_ms), pre_.ring.size - 3);
        early_gain_target_ = s.early_gain;
        tap_want_ = s;
        loop_limit_ = s.loop_limit;
        high_pass_.signed_test = low_pass_.signed_test = s.upstream_silence;

        const int early_delay = samples(s.early_delay_ms);
        const float early_amount = ms_to_samples(float(s.early_mod_ms));
        early_feedback_target_ = float(s.early_feedback);
        for (int i = 0; i < kEarlyStages; ++i) {
            early_[i].tap.want = std::max(1, int(early_delay * early_length_[i]));
            early_mod_target_[i] = float(early_amount * (0.85 + 0.3 * early_seed_amount_[i]));
            early_[i].rate = float(float(s.early_rate) * (0.85 + 0.3 * early_seed_rate_[i]) / samplerate_);
            early_weight_[i] = s.early_stages - i >= .5 ? 1.f : 0.f;
        }

        freeze_target_ = s.freeze ? 1.f : 0.f;
        if (s.freeze) {
            for (auto &l : lines_) {
                l.gain_target = 1.f;
                l.mod_target = 0.f; // whole-sample delays: the loop passes everything, forever
                for (float &m : l.stage_mod_target) m = 0.f;
            }
        }
        if (fresh_) snap();
    }

    // Advances everything that glides. Call every kTick samples, after set() if the settings changed.
    void tick() {
        tick_at_ = 0;
        update_taps();
        const float step = float(kTick) * speeds_.weight_step;
        approach(early_feedback_, early_feedback_target_, .1f * step); // slow: a step in here is a click in every stage
        approach(late_feedback_, late_feedback_target_, .1f * step);
        freeze_from_ = freeze_;
        approach(freeze_, freeze_target_, step);
        const bool holding = freeze_ != 0.f || freeze_from_ != 0.f;
        for (int i = 0; i < kEarlyStages; ++i) {
            glide(early_[i].amount, early_mod_target_[i]);
            early_[i].retire(early_weight_[i]);
        }
        for (int i = 0; i < kLines; ++i) {
            Line &l = lines_[i];
            const bool was = l.active;
            l.active = l.weight != 0.f || i < line_count_;
            if (was && !l.active) l.silence();
            for (int k = 0; k < kLateStages; ++k) l.stages[k].retire(late_weight_[k]);
            l.gain_from = l.gain;
            l.gain = l.gain_target;
            glide(l.mod_amount, l.mod_target);
            for (int k = 0; k < kLateStages; ++k) glide(l.stages[k].amount, l.stage_mod_target[k]);
            l.held_from = l.held_to;
            if (!holding) l.held_mod = l.held_mod_want; // a jump here would be heard while the held tap is open
            l.held_to = 48.f + l.held_mod * (1.f + sinf(float(l.delay.tap.phase * 2 * kPi)));
        }
    }

    void process(const float *in, float *out, int n) {
        float signal[kTick], early[kTick], sum[kTick], line_out[kTick], before[kTick], ramp[kTick];
        const bool held = freeze_ != 0.f || freeze_from_ != 0.f;
        constexpr float per_tick = 1.f / float(kTick);
        for (int i = 0; i < n; ++i) ramp[i] = float(tick_at_ + i + 1) * per_tick; // reaches exactly 1

        for (int i = 0; i < n; ++i) {
            float x = in[i];
            x = high_pass_.blend(x, high_pass_.highpass(x), low_cut_target_, speeds_.weight_step);
            x = low_pass_.blend(x, low_pass_.lowpass(x), high_cut_target_, speeds_.weight_step);
            signal[i] = x * x < 0.000000001 ? 0.f : x;
        }
        if (held) // here for what is played while held (it would wait in the pre-delay and taps), below for what is in them
            for (int i = 0; i < n; ++i) signal[i] *= 1.f - frozen(ramp[i]);
        pre_.process(signal, n, 0.f, 0.f, speeds_);
        process_taps(signal, n);
        for (int k = 0; k < kEarlyStages; ++k)
            early_[k].process(signal, n, early_feedback_, true, early_weight_[k], speeds_);
        for (int i = 0; i < n; ++i) early[i] = signal[i];
        if (held)
            for (int i = 0; i < n; ++i) early[i] = signal[i] *= 1.f - frozen(ramp[i]);

        for (int i = 0; i < n; ++i) sum[i] = 0.f;
        const bool split_output = post_ != 1.f || post_target_ != 1.f;
        for (int index = 0; index < kLines; ++index) {
            Line &l = lines_[index];
            const float weight_target = index < line_count_ ? 1.f : 0.f;
            if (!l.active) continue;
            for (int i = 0; i < n; ++i) {
                const float gain = l.gain == l.gain_from ? l.gain : l.gain_from + (l.gain - l.gain_from) * ramp[i];
                float fed = flush(l.feedback.at(l.feedback.size - i) * gain);
                l.envelope = std::max(fabsf(fed), flush(l.envelope * envelope_release_));
                if (l.envelope > loop_limit_) fed *= loop_limit_ / l.envelope;
                line_out[i] = signal[i] + fed;
            }
            l.delay.process(line_out, n, l.mod_amount, l.mod_rate, speeds_);
            if (split_output)
                for (int i = 0; i < n; ++i) before[i] = line_out[i];
            for (int k = 0; k < kLateStages; ++k)
                l.stages[k].process(line_out, n, late_feedback_, interpolate_, late_weight_[k], speeds_);
            for (int i = 0; i < n; ++i) {
                const float x = line_out[i];
                float y = x;
                if (low_shelf_on_) y = l.low_shelf.process(low_shelf_, y);
                else l.low_shelf.follow(y);
                if (high_shelf_on_) y = l.high_shelf.process(high_shelf_, y);
                else l.high_shelf.follow(y);
                if (lowpass_on_) y = l.lowpass.lowpass(y);
                else l.lowpass.low = y;
                if (held) {
                    const float f = frozen(ramp[i]);
                    y = f == 1.f ? x : y + f * (x - y); // a held loop runs without its filters
                }
                line_out[i] = y;
                l.feedback.push(flush(y));
            }
            if (split_output) {
                float p = post_;
                for (int i = 0; i < n; ++i) {
                    approach(p, post_target_, speeds_.weight_step);
                    if (p != 1.f) line_out[i] = before[i] + p * (line_out[i] - before[i]);
                }
            }
            if (held) {
                // The held loop stands still, so the movement comes from an extra tap outside it: what the loop wrote
                // a moment ago, read back with the line's own LFO. The ring already holds this whole chunk.
                for (int i = 0; i < n; ++i) {
                    const float d = l.held_from + (l.held_to - l.held_from) * ramp[i];
                    const int whole = int(d);
                    line_out[i] += frozen(ramp[i]) * (l.delay.ring.lerp(whole + n - i, d - float(whole)) - line_out[i]);
                }
            }
            if (l.weight == 1.f && weight_target == 1.f) {
                for (int i = 0; i < n; ++i) sum[i] += line_out[i];
            } else {
                for (int i = 0; i < n; ++i) {
                    approach(l.weight, weight_target, speeds_.weight_step);
                    sum[i] += l.weight * line_out[i];
                }
            }
        }
        if (split_output)
            for (int i = 0; i < n; ++i) approach(post_, post_target_, speeds_.weight_step);
        for (int i = 0; i < n; ++i) {
            approach(line_gain_, line_gain_target_, speeds_.weight_step);
            approach(early_gain_, early_gain_target_, speeds_.weight_step);
            approach(late_gain_, late_gain_target_, speeds_.weight_step);
            out[i] = early_gain_ * early[i] + late_gain_ * (sum[i] * line_gain_);
        }
        tick_at_ += n;
    }

private:
    float frozen(float ramp) const { return ramp == 1.f ? freeze_ : freeze_from_ + (freeze_ - freeze_from_) * ramp; }
    void glide(float &v, float target) const { // modulation depths, over about 100 ms, landing exactly
        if (v == target) return;
        v += (target - v) * mod_glide_;
        if (fabsf(v - target) < 1e-3f) v = target;
    }
    float ms_to_samples(float ms) const { return ms / 1000.0f * samplerate_; } // Ms2Samples
    int samples(double ms) const { return int(ms_to_samples(float(ms))); }
    float channel_seed(const Settings &s) const {
        return float(right_ ? 0.5 * s.cross_seed : 1 - 0.5 * s.cross_seed);
    }

    // AllpassDiffuser.h: one row each for length, depth and rate, 12 stages per row.
    static void diffuser_seeds(int seed, float cross, int count, double *length, float *amount, float *rate) {
        Series series(seed, cross);
        float rows[3][12];
        for (auto &row : rows)
            for (float &v : row) v = series.next();
        for (int i = 0; i < count; ++i) {
            length[i] = std::pow(10, rows[0][i]) * 0.1;
            amount[i] = rows[1][i];
            rate[i] = rows[2][i];
        }
    }
    void update_seeds(const Settings &s) {
        const float cross = channel_seed(s);
        diffuser_seeds(s.seed_diffusion, cross, kEarlyStages, early_length_, early_seed_amount_, early_seed_rate_);
        Series delays(s.seed_delay, cross);
        for (auto &l : lines_) l.seed_amount = delays.next();
        for (auto &l : lines_) l.seed_rate = delays.next();
        for (auto &l : lines_) l.seed_delay = delays.next();
        for (int i = 0; i < kLines; ++i) {
            Line &l = lines_[i];
            diffuser_seeds(s.seed_post * (i + 1), cross, kLateStages, l.stage_length, l.stage_seed_amount, l.stage_seed_rate);
        }
    }

    // ReverbChannel::UpdateLines and the late part of its SetParameter.
    void update_lines(const Settings &s) {
        const int line_delay = samples(s.line_size_ms);
        const double decay_ms = s.line_decay_s * 1000;
        const float decay_samples = ms_to_samples(float(decay_ms));
        const float mod = ms_to_samples(float(s.line_mod_ms));
        const float late_mod = ms_to_samples(float(s.late_mod_ms));
        const int late_delay = samples(s.late_delay_ms);
        line_count_ = std::min(kLines, std::max(1, s.line_count));
        line_gain_target_ = float(1.0 / std::sqrt(double(line_count_)));
        late_feedback_target_ = float(s.late_feedback);
        interpolate_ = s.late_interpolation;
        post_target_ = s.tap_post ? 1.f : 0.f;
        low_shelf_on_ = s.low_shelf_on;
        high_shelf_on_ = s.high_shelf_on;
        lowpass_on_ = s.lowpass_on;
        low_shelf_.set(s.low_freq, s.low_gain_db, rate_, false);
        high_shelf_.set(s.high_freq, s.high_gain_db, rate_, true);
        OnePole lowpass;
        lowpass.set(s.cutoff, rate_);
        for (int k = 0; k < kLateStages; ++k) late_weight_[k] = s.late_stages - k >= .5 ? 1.f : 0.f;
        for (auto &l : lines_) {
            const double amount = mod * (0.7 + 0.3 * l.seed_amount);
            const double rate = s.line_rate * (0.7 + 0.3 * l.seed_rate) / samplerate_;
            double delay = (0.5 + 1.0 * l.seed_delay) * line_delay;
            if (delay < amount + 2) delay = amount + 2;
            const double db = delay / decay_samples * (-60);
            l.delay.tap.want = std::min(int(delay), l.delay.ring.size - int(amount) - 4);
            l.gain_target = db_to_gain(float(db));
            l.mod_target = l.held_mod_want = float(amount);
            l.lowpass.signed_test = s.upstream_silence;
            l.mod_rate = float(rate);
            l.lowpass.b0 = lowpass.b0;
            l.lowpass.a1 = lowpass.a1;
            for (int k = 0; k < kLateStages; ++k) {
                l.stages[k].tap.want = std::max(1, int(late_delay * l.stage_length[k]));
                l.stages[k].rate = float(float(s.late_rate) * (0.85 + 0.3 * l.stage_seed_rate[k]) / samplerate_);
                l.stage_mod_target[k] = float(late_mod * (0.85 + 0.3 * l.stage_seed_amount[k]));
            }
        }
    }

    void update_taps() {
        const Settings &s = tap_want_, &t = tap_now_;
        if (table_fade_ >= 0) return; // picked up when the running fade ends
        if (s.taps_on == t.taps_on && s.tap_count == t.tap_count && s.tap_decay == t.tap_decay &&
            s.tap_length_ms == t.tap_length_ms && s.seed_tap == t.seed_tap && s.cross_seed == t.cross_seed && s.bloom == t.bloom)
            return;
        build_taps(s, tables_[1 - table_]);
        table_fade_ = 0;
        tap_now_ = s;
    }
    void build_taps(const Settings &s, TapTable &t) const {
        const float cross = channel_seed(s), bloom = unit_clamp(s.bloom);
        // Over the first 30 % the build-up replaces the direct feed; past that it only gets longer.
        const float share = std::min(1.f, bloom / .3f);
        const float direct = share >= 1.f ? 0.f : cosf(share * float(kPi * .5));
        const float swell = share >= 1.f ? 1.f : sinf(share * float(kPi * .5));
        t.count = 0;
        const auto add = [&t, this](int position, float gain, float faded, float total) {
            t.position[t.count] = std::min(position, tap_ring_.size - kTick - 1);
            t.gain[t.count] = gain;
            t.faded[t.count] = faded;
            t.total[t.count++] = total;
        };
        if (direct > 0.f && !s.taps_on) add(0, direct, 1.f, 1.f);
        if (direct > 0.f && s.taps_on) {
            const int count = std::min(kMaxTaps, std::max(1, s.tap_count));
            const float length = float(std::max(10, samples(s.tap_length_ms)));
            const float decay = float(s.tap_decay);
            const float scaler = length / (float)count;
            float total = float(3.0 / sqrtf(float(1 + count)));
            total *= (1 + decay * 2);
            Series series(s.seed_tap, cross);
            for (int i = 0; i < count; ++i) {
                const float sign = series.next() < 0.5 ? 1.f : -1.f;
                const float gain = db_to_gain(-20 + series.next() * 20) * sign;
                const float position = float(i) + series.next();
                const float offset = position * scaler;
                const float faded = expf(float(-offset / length * 3.3)) * decay + (1 - decay);
                add(int(offset), direct * gain, faded, total);
            }
        }
        if (swell > 0.f) {
            const float length = .25f * powf(12.f, bloom) * rate_; // 0.25 to 3 s
            Series series(s.seed_tap + 7919, cross);
            float energy = 0.f;
            const int begin = t.count;
            for (int i = 0; i < kBloomTaps; ++i) {
                const float at = (float(i) + series.next()) / float(kBloomTaps);
                const float sign = series.next() < 0.5 ? 1.f : -1.f;
                const float shape = at < .75f ? at / .75f : (1.f - at) / .25f; // rises for three quarters, then lets go
                const float gain = shape * shape * (3.f - 2.f * shape);
                energy += gain * gain;
                add(int(at * length), sign * gain, 1.f, 1.f);
            }
            const float norm = swell / sqrtf(energy); // the energy of the direct feed it replaces
            for (int i = begin; i < t.count; ++i) t.gain[i] *= norm;
        }
    }
    void process_taps(float *io, int n) {
        for (int i = 0; i < n; ++i) tap_ring_.push(io[i]);
        run_table(tables_[table_], io, n);
        if (table_fade_ < 0) return;
        float other[kTick];
        for (int i = 0; i < n; ++i) other[i] = io[i];
        run_table(tables_[1 - table_], other, n);
        for (int i = 0; i < n; ++i) {
            const float t = float(table_fade_) * speeds_.fade_step;
            io[i] = table_fade_ >= speeds_.fade_length ? other[i] : io[i] + (other[i] - io[i]) * t;
            ++table_fade_;
        }
        if (table_fade_ >= speeds_.fade_length) {
            table_fade_ = -1;
            table_ = 1 - table_;
        }
    }
    void run_table(const TapTable &t, float *out, int n) const {
        for (int i = 0; i < n; ++i) out[i] = 0.f;
        for (int j = 0; j < t.count; ++j)
            for (int i = 0; i < n; ++i) out[i] += tap_ring_.at(t.position[j] + n - i) * t.gain[j] * t.faded[j] * t.total[j];
    }

    void snap() {
        fresh_ = false;
        build_taps(tap_want_, tables_[table_]);
        tap_now_ = tap_want_;
        high_pass_.on = low_cut_target_;
        low_pass_.on = high_cut_target_;
        pre_.tap.snap();
        early_gain_ = early_gain_target_;
        late_gain_ = late_gain_target_;
        line_gain_ = line_gain_target_;
        early_feedback_ = early_feedback_target_;
        late_feedback_ = late_feedback_target_;
        post_ = post_target_;
        freeze_ = freeze_from_ = freeze_target_;
        for (int i = 0; i < kEarlyStages; ++i) {
            early_[i].tap.snap();
            early_[i].weight = early_weight_[i];
            early_[i].amount = early_mod_target_[i];
        }
        for (int i = 0; i < kLines; ++i) {
            Line &l = lines_[i];
            l.weight = i < line_count_ ? 1.f : 0.f;
            l.gain = l.gain_from = l.gain_target;
            l.mod_amount = l.mod_target;
            l.held_mod = l.held_mod_want;
            l.held_from = l.held_to = 48.f + l.held_mod * (1.f + sinf(float(l.delay.tap.phase * 2 * kPi)));
            l.delay.tap.snap();
            for (int k = 0; k < kLateStages; ++k) {
                l.stages[k].tap.snap();
                l.stages[k].weight = late_weight_[k];
                l.stages[k].amount = l.stage_mod_target[k];
            }
        }
    }

    float rate_ = 48000.f, mod_glide_ = 1.f, envelope_release_ = 0.f;
    float loop_limit_ = kLoopLimit;
    int samplerate_ = 48000, tick_at_ = 0;
    bool right_ = false, fresh_ = true;
    Speeds speeds_;
    Settings now_, tap_now_, tap_want_;
    OnePole high_pass_, low_pass_;
    float low_cut_target_ = 0.f, high_cut_target_ = 0.f;
    DelayLine pre_;
    Ring tap_ring_;
    TapTable tables_[2];
    int table_ = 0, table_fade_ = -1;
    Allpass early_[kEarlyStages];
    double early_length_[kEarlyStages]{};
    float early_seed_amount_[kEarlyStages]{}, early_seed_rate_[kEarlyStages]{};
    float early_mod_target_[kEarlyStages]{}, early_weight_[kEarlyStages]{};
    float early_feedback_ = 0.f, early_feedback_target_ = 0.f;
    Line lines_[kLines];
    int line_count_ = kLines;
    bool interpolate_ = true, low_shelf_on_ = false, high_shelf_on_ = false, lowpass_on_ = false;
    Shelf low_shelf_, high_shelf_;
    float late_weight_[kLateStages]{};
    float late_feedback_ = 0.f, late_feedback_target_ = 0.f, post_ = 1.f, post_target_ = 1.f;
    float freeze_ = 0.f, freeze_from_ = 0.f, freeze_target_ = 0.f;
    float early_gain_ = 0.f, early_gain_target_ = 0.f, late_gain_ = 0.f, late_gain_target_ = 0.f;
    float line_gain_ = 0.f, line_gain_target_ = 0.f;
};

// ReverbController.h: two channels and the input cross-mix. The output is wet only.
class Kernel {
public:
    static size_t floats(double sr) { return 2 * Channel::floats(sr); }
    void prepare(double sr, float *memory) {
        StartPhases phases;
        memory = left_.prepare(sr, false, phases, memory);
        right_.prepare(sr, true, phases, memory);
        reset();
    }
    void reset() {
        left_.reset();
        right_.reset();
        fresh_ = true;
    }
    void set(const Settings &s) {
        input_mix_target_ = s.input_mix;
        if (fresh_) input_mix_ = input_mix_target_;
        fresh_ = false;
        left_.set(s);
        right_.set(s);
    }
    void tick() {
        approach(input_mix_, input_mix_target_, .001f);
        left_.tick();
        right_.tick();
    }
    void process(const float *in_l, const float *in_r, float *out_l, float *out_r, int n) { // n <= rest of the tick
        float l[kTick], r[kTick];
        const float cm = float(input_mix_ * 0.5);
        const float cmi = (1 - cm);
        for (int i = 0; i < n; ++i) {
            l[i] = in_l[i] * cmi + in_r[i] * cm;
            r[i] = in_r[i] * cmi + in_l[i] * cm;
        }
        left_.process(l, out_l, n);
        right_.process(r, out_r, n);
    }

private:
    Channel left_, right_;
    float input_mix_ = 0.f, input_mix_target_ = 0.f;
    bool fresh_ = true;
};
} // namespace lush

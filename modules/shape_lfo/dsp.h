// SPDX-License-Identifier: GPL-3.0-only
// essentials.shape_lfo (workshop brief H): an LFO with seven shapes, a phase offset, rates synced to the
// beat as musical divisions (bars, notes, dotted, triplets) or free in Hz, and controlled random steps (a
// 16-slot pattern that loops, changes by chance per step entry, and snaps to levels). `slow` stretches any rate. Clocking, seeds and
// state follow essentials.random: wsbeat::BeatClock, ws::Random, Schmitt reset, validate-then-commit.
#pragma once
#include "wirescape_sdk.h"
#include <wirescape/beat_clock.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace wsmod {

namespace shape_lfo {

// Division table, slowest first (turning right is faster). Bars are 4 beats, as beat_clock.h.
inline constexpr int kDivisions = 21;
inline constexpr double kDivisionBeats[kDivisions] = {
    64, 32, 16, 12, 8, 4, 3, 2, 1.5, 4. / 3, 1, .75, 2. / 3, .5, .375, 1. / 3, .25, 1. / 6, .125, 1. / 12, .0625};
// The labels the presentation and the Studio pane show (apps/studio .../shapeLfo.ts mirrors them).
inline constexpr const char *kDivisionLabels[kDivisions] = {
    "16", "8", "4", "3", "2", "1", "1/2.", "1/2", "1/4.", "1/2T", "1/4",
    "1/8.", "1/4T", "1/8", "1/16.", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "1/64"};

// `slow`: the cycle gets 2^slow times longer, synced or free (0 = as the rate says, 5 = 32 times).
inline constexpr int kSlowest = 5;

enum Shape : int { Sine, Triangle, RampUp, RampDown, Square, RandomSteps, SmoothRandom, kShapes };
inline constexpr int kSlots = 16;

inline float finite_or(float v, float fallback) noexcept { return std::isfinite(v) ? v : fallback; }
inline int stepped(float v, int lo, int hi, int fallback) noexcept {
    return std::isfinite(v) ? static_cast<int>(std::lround(std::clamp(v, float(lo), float(hi)))) : fallback;
}
inline double division_beats(float index) noexcept { return kDivisionBeats[stepped(index, 0, kDivisions - 1, 5)]; }

// The deterministic shapes 0-4 of the cycle phase p in [0, 1), all in -1..1. Shapes 5-6 depend on the
// pattern (pattern_value below); here they return 0. The Studio pane mirrors this function.
inline float shape_value(int shape, double p, float skew) noexcept {
    constexpr double tau = 6.283185307179586476925286766559;
    switch (shape) {
    case Sine: return static_cast<float>(std::sin(tau * p));
    case Triangle: {  // rises -1 -> 1 over [0, skew), falls over [skew, 1); 0 or 1 is a pure ramp
        const double s = std::clamp(static_cast<double>(skew), 0., 1.);
        if (p < s) return static_cast<float>(-1. + 2. * p / s);
        return static_cast<float>(1. - 2. * (p - s) / (1. - s));
    }
    case RampUp: return static_cast<float>(2. * p - 1.);
    case RampDown: return static_cast<float>(1. - 2. * p);
    case Square: return p < std::clamp(static_cast<double>(skew), .01, .99) ? 1.f : -1.f;
    default: return 0.f;
    }
}
// levels n >= 2 snaps to n even levels across -1..1; 1 is continuous.
inline float snap(float v, int levels) noexcept {
    if (levels < 2) return v;
    const float n1 = static_cast<float>(levels - 1);
    return std::round((v + 1.f) * .5f * n1) / n1 * 2.f - 1.f;
}
// Shapes 5-6 at step k of `steps`, `u` in [0, 1) across the step.
inline float pattern_value(int shape, const std::array<float, kSlots> &pattern, int k, int steps, float u,
                           int levels) noexcept {
    const float a = snap(pattern[static_cast<size_t>(k)], levels);
    if (shape != SmoothRandom) return a;
    const float b = snap(pattern[static_cast<size_t>((k + 1) % steps)], levels);
    return a + (b - a) * (u * u * (3.f - 2.f * u));
}
// 6-bit readout code of a snapped value: lround((v + 1) / 2 * 63).
inline uint32_t pack6(float v) noexcept {
    return static_cast<uint32_t>(std::lround((std::clamp(v, -1.f, 1.f) + 1.f) * .5f * 63.f));
}

}  // namespace shape_lfo

struct ShapeLfo {
    static constexpr ws::Info info{"essentials.shape_lfo", "Shape LFO", 1};

    // Mono in v1: the first channel of each input is used; one output channel.
    static constexpr std::array inputs{
        ws::port("clock", "Clock", WS2_GATE, WS2_FIRST),
        ws::port("reset", "Reset", WS2_TRIGGER, WS2_FIRST)};
    static constexpr std::array outputs{
        ws::port("out", "Out", WS2_CV_BI),
        ws::port("phase", "Phase", WS2_CV_UNI),
        ws::port("step", "Step", WS2_TRIGGER)};

    // Parameter IDs and slot order are API (brief H). sync and seed and clock_ppq are not modulatable.
    static constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;
    static constexpr uint32_t kStep = WS2_STEPPED | WS2_AUTOMATABLE;
    static constexpr std::array params{
        ws::param("shape", "Shape", 0, 6, 0, "", WS2_STEPPED | kMod, WS2_LINEAR, 0, 4, 1),
        ws::param("sync", "Sync", 0, 1, 1, "", kStep, WS2_LINEAR, 1, 4, 1),
        ws::param("division", "Rate", 0, 20, 5, "", WS2_STEPPED | kMod, WS2_LINEAR, 2, 4, 1),
        ws::param("rate", "Rate", .01f, 40, 1, "Hz", kMod, WS2_LOG, 3),
        ws::param("depth", "Depth", 0, 1, 1, "", kMod, WS2_LINEAR, 4),
        ws::param("offset", "Offset", -1, 1, 0, "", kMod, WS2_LINEAR, 5),
        ws::param("phase", "Phase", 0, 360, 0, "°", kMod, WS2_LINEAR, 6),
        ws::param("skew", "Skew", 0, 1, .5f, "", kMod, WS2_LINEAR, 7),
        ws::param("steps", "Steps", 1, 16, 8, "", WS2_STEPPED | kMod, WS2_LINEAR, 8, 4, 1),
        ws::param("change", "Change", 0, 1, 0, "", kMod, WS2_LINEAR, 9),
        ws::param("levels", "Levels", 1, 16, 1, "", WS2_STEPPED | kMod, WS2_LINEAR, 10, 4, 1),
        ws::param("seed", "Seed", 0, 65535, 0, "", kStep, WS2_LINEAR, 11, 4, 1),
        ws::param("clock_ppq", "Clock PPQ", 1, 24, 1, "", kStep, WS2_LINEAR, 12, 4, 1),
        ws::param("slow", "Slower", 0, shape_lfo::kSlowest, 0, "", kStep, WS2_LINEAR, 13, 4, 1)};

    static constexpr float kLongest = 20000;  // seconds, for the cycle readout
    // Display data only (the Studio pane); nothing depends on them.
    static constexpr std::array readouts{
        ws::readout("phase", "Phase", 0, 1, "", 0, 3),
        ws::readout("value", "Value", -1, 1, "", 0, 3),
        ws::readout("pos", "Step", 0, 15, "", 0, 0),
        ws::readout("cycle_s", "Cycle", 0, kLongest, "s", 0, 3),
        ws::readout("pat0", "P0", 0, 16777215, "", 0, 0),
        ws::readout("pat1", "P1", 0, 16777215, "", 0, 0),
        ws::readout("pat2", "P2", 0, 16777215, "", 0, 0),
        ws::readout("pat3", "P3", 0, 16777215, "", 0, 0)};

    enum Mode : uint32_t { kModeUnknown = 0, kModeFree = 1, kModeSync = 2 };

    wsbeat::BeatClock beat;
    ws::Random rng;
    ws::Schmitt reset_in;
    std::array<float, shape_lfo::kSlots> pattern{};  // continuous values in [-1, 1); levels snap at the output
    double acc = 0;              // free accumulator, cycles in [0, 1) without the phase offset
    double last_p = 0;           // the cycle phase of the previous sample (wrap detection, readout)
    int32_t last_k = -1;         // step index of the previous sample (-1: none since a reset)
    int32_t last_n = 0;          // steps per cycle of the previous sample (1 for shapes 0-4)
    uint32_t trig_left = 0;
    uint32_t seed_used = 0;
    uint32_t mode = kModeUnknown;
    bool reset_high = false;
    bool started = false;        // false until the first sample after a module reset
    float last_out = 0;
    uint64_t instance_seed = 0;
    double rate = 48000;

    void prepare(const ws::Setup &s) {
        instance_seed = s.config.seed;
        rate = s.sample_rate();
        reset();
    }
    // Seed 0 uses the engine's per-instance seed; 1..65535 fixes the pattern. 16 draws, slot 0 first.
    void reseed(uint32_t seed) noexcept {
        seed_used = seed;
        rng.seed(seed ? static_cast<uint64_t>(seed) : instance_seed, 0);
        for (auto &v : pattern) v = rng.bipolar();
    }
    void reset() {
        beat.reset();
        reset_in = ws::Schmitt{};
        reset_high = false;
        started = false;
        acc = last_p = 0;
        last_k = -1;
        last_n = 0;
        trig_left = 0;
        mode = kModeUnknown;
        last_out = 0;
        reseed(seed_used);
    }
    static uint32_t seed_of(float v) noexcept {
        return std::isfinite(v) ? static_cast<uint32_t>(std::lround(std::clamp(v, 0.f, 65535.f))) : 0u;
    }
    // A uniform draw in [0, 1) from the top 24 bits (one generator step, like bipolar()).
    float unit() noexcept { return static_cast<float>(rng.next() >> 8) * (1.f / 16777216.f); }

    void process(ws::Block &b) {
        using namespace shape_lfo;
        for (uint32_t p = 0; p < 3; ++p) {
            b.out(p).set_channels(1);
            b.out(p).mark_constant(false);
        }
        float *out = b.out(0).ch(0), *phase_out = b.out(1).ch(0), *step = b.out(2).ch(0);
        const ws2_transport *t = b.transport();
        const bool connected = b.in(0).connected();
        const uint32_t trig_samples = std::max<uint32_t>(1, static_cast<uint32_t>(std::ceil(rate / 1000.)));
        int shape = Sine, n = 1, k = 0, levels = 1;
        double length = 4;
        bool synced = true;
        float hz = 1;
        for (uint32_t i = 0; i < b.frames(); ++i) {
            const uint32_t seed = seed_of(b.param(11).value(0, i));
            if (seed != seed_used) reseed(seed);  // a new seed restarts the pattern at once
            const bool r = reset_in.process(b.in(1).value(0, i));
            const bool reset_edge = r && !reset_high;
            reset_high = r;
            if (reset_edge) {  // sync: beat 0 now (BeatClock); free: phase 0; both: pattern from its seed
                reseed(seed);
                acc = 0;
                last_k = -1;
            }
            // The beat clock runs in both modes, so switching to Sync lands on the grid at once.
            const double now = beat.step(connected, b.in(0).value(0, i), reset_edge, b.param(12).value(0, i),
                                         t, i, rate);
            synced = b.param(1).value(0, i) >= .5f;
            const int longer = 1 << stepped(b.param(13).value(0, i), 0, kSlowest, 0);
            length = division_beats(b.param(2).value(0, i)) * longer;
            hz = std::clamp(finite_or(b.param(3).value(0, i), 1.f), .01f, 40.f) / float(longer);
            const double offset_cycles = std::clamp(finite_or(b.param(6).value(0, i), 0.f), 0.f, 360.f) / 360.;
            if (!synced && mode == kModeSync) {  // Sync -> Hz continues from the synced phase
                const double c = now / length;
                acc = c - std::floor(c);
                if (!(acc >= 0 && acc < 1)) acc = 0;  // also a non-finite beat (e.g. an infinite transport BPM)
            }
            mode = synced ? kModeSync : kModeFree;
            const double x = (synced ? now / length : acc) + offset_cycles;
            double p = x - std::floor(x + 1e-9);
            if (p < 0 && p > -1e-6) p = 0;
            if (!(p >= 0 && p < 1)) p = 0;  // NaN (a non-finite beat) never reaches an index

            shape = stepped(b.param(0).value(0, i), 0, kShapes - 1, Sine);
            const bool random = shape >= RandomSteps;
            const int steps = stepped(b.param(8).value(0, i), 1, kSlots, 8);
            levels = stepped(b.param(10).value(0, i), 1, 16, 1);
            n = random ? steps : 1;
            k = std::min(n - 1, static_cast<int>(std::floor(p * n + 1e-9)));
            const bool wrapped = last_p - p > .5;  // the cycle start (forward motion through 1 -> 0)
            if (last_k < 0) {                      // the first sample after a reset is no entry
                if (started) trig_left = trig_samples;  // a reset input pulses; power-on does not
            } else if (n != last_n && !wrapped) {
                // steps or the shape family changed: re-index, draw nothing (a cycle start still enters)
            } else if (k != last_k || wrapped) {  // the playhead enters step k
                if (random) {
                    const float change = std::clamp(finite_or(b.param(9).value(0, i), 0.f), 0.f, 1.f);
                    if (unit() < change) pattern[static_cast<size_t>(k)] = rng.bipolar();  // u first, then value
                }
                trig_left = trig_samples;
            }
            started = true;
            last_k = k;
            last_n = n;
            last_p = p;

            float v;
            if (random) {
                const float u = std::clamp(static_cast<float>(p * n - k), 0.f, 1.f);
                v = pattern_value(shape, pattern, k, n, u, levels);
            } else {
                v = shape_value(shape, p, finite_or(b.param(7).value(0, i), .5f));
            }
            const float depth = std::clamp(finite_or(b.param(4).value(0, i), 1.f), 0.f, 1.f);
            const float offset = std::clamp(finite_or(b.param(5).value(0, i), 0.f), -1.f, 1.f);
            const float y = std::clamp(v * depth + offset, -1.f, 1.f);
            out[i] = y;
            last_out = y;
            phase_out[i] = std::min(static_cast<float>(p), 0x1.fffffep-1f);
            step[i] = trig_left ? 1.f : 0.f;
            if (trig_left) --trig_left;
            if (!synced) {  // output at acc, then advance (as LFO)
                acc += hz / rate;
                if (acc >= 1) acc -= std::floor(acc);
            }
        }
        if (b.frames()) publish(b, shape >= RandomSteps ? k : 0, levels, synced ? length * beat.samples_per_beat() / rate : 1. / hz);
    }

    void publish(ws::Block &b, int pos, int levels, double cycle_s) const noexcept {
        auto live = b.readouts();
        live.set(0, std::min(static_cast<float>(last_p), 0x1.fffffep-1f));
        live.set(1, last_out);
        live.set(2, static_cast<float>(pos));
        live.set(3, std::isfinite(cycle_s) ? static_cast<float>(std::clamp(cycle_s, 0., double(kLongest))) : 0.f);
        for (uint32_t j = 0; j < 4; ++j) {
            uint32_t word = 0;
            for (uint32_t s = 0; s < 4; ++s) word |= shape_lfo::pack6(shape_lfo::snap(pattern[4 * j + s], levels)) << (6 * s);
            live.set(4 + j, static_cast<float>(word));
        }
    }

    // State v1, little-endian: beat clock fields, Random state, then the module fields.
    static bool put64(ws::Writer w, uint64_t v) { return w.u32(uint32_t(v)) && w.u32(uint32_t(v >> 32)); }
    static bool get64(ws::Reader r, uint64_t &v) {
        uint32_t lo, hi;
        if (!r.u32(lo) || !r.u32(hi)) return false;
        v = uint64_t(lo) | (uint64_t(hi) << 32);
        return true;
    }
    static bool putd(ws::Writer w, double d) { uint64_t v; std::memcpy(&v, &d, 8); return put64(w, v); }
    static bool getd(ws::Reader r, double &d) { uint64_t v; if (!get64(r, v)) return false; std::memcpy(&d, &v, 8); return true; }
    int save_state(ws::Writer w) {
        const auto c = beat.save();
        const auto s = rng.save();
        bool ok = w.u32(1) && putd(w, c.base) && putd(w, c.beat) && putd(w, c.origin) && putd(w, c.held_fraction) &&
                  putd(w, c.samples_per_beat) && put64(w, c.since) && put64(w, c.period) && put64(w, c.edges) &&
                  w.u32(c.flags) && put64(w, s.state) && put64(w, s.sequence) && putd(w, acc) && putd(w, last_p);
        for (float v : pattern) ok = ok && w.f32(v);
        ok = ok && w.u32(uint32_t(last_k)) && w.u32(uint32_t(last_n)) && w.u32(trig_left) && w.u32(seed_used) &&
             w.u32(mode) && w.f32(last_out) && w.u32(started ? 1u : 0u) && w.u32(reset_high ? 1u : 0u);
        return ok ? WS2_OK : WS2_CAPACITY;
    }
    int load_state(ws::Reader r) {
        uint32_t version = 0;
        if (!r.u32(version)) return WS2_INVALID;
        if (version != 1) return WS2_UNSUPPORTED;
        wsbeat::BeatClock::State c{};
        ws::Random::State s{};
        double a = 0, lp = 0;
        std::array<float, shape_lfo::kSlots> pat{};
        uint32_t k, n, trig, seed, m, began, high;
        float lo;
        if (!getd(r, c.base) || !getd(r, c.beat) || !getd(r, c.origin) || !getd(r, c.held_fraction) ||
            !getd(r, c.samples_per_beat) || !get64(r, c.since) || !get64(r, c.period) || !get64(r, c.edges) ||
            !r.u32(c.flags) || !get64(r, s.state) || !get64(r, s.sequence) || !getd(r, a) || !getd(r, lp))
            return WS2_INVALID;
        for (auto &v : pat)
            if (!r.f32(v)) return WS2_INVALID;
        if (!r.u32(k) || !r.u32(n) || !r.u32(trig) || !r.u32(seed) || !r.u32(m) || !r.f32(lo) || !r.u32(began) ||
            !r.u32(high))
            return WS2_INVALID;
        const auto bounded = [](float x) { return std::isfinite(x) && std::abs(x) <= 1.f; };
        for (float v : pat)
            if (!bounded(v)) return WS2_INVALID;
        const int32_t ki = int32_t(k);
        if (!std::isfinite(a) || a < 0 || a >= 1 || !std::isfinite(lp) || lp < 0 || lp > 1 || ki < -1 ||
            ki >= shape_lfo::kSlots || n > uint32_t(shape_lfo::kSlots) || trig > 384 || seed > 65535 ||
            m > kModeSync || !bounded(lo) || began > 1 || high > 1 || (s.sequence & 1) != 1)
            return WS2_INVALID;
        wsbeat::BeatClock clock;
        if (!clock.restore(c)) return WS2_INVALID;
        beat = clock;
        rng.restore(s);
        acc = a;
        last_p = lp;
        pattern = pat;
        last_k = ki;
        last_n = int32_t(n);
        trig_left = trig;
        seed_used = seed;
        mode = m;
        last_out = lo;
        started = began != 0;
        reset_high = high != 0;
        reset_in = ws::Schmitt{};
        if (reset_high) reset_in.process(1.f);
        return WS2_OK;
    }
};

}  // namespace wsmod

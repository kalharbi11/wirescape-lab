// SPDX-License-Identifier: GPL-3.0-only
// essentials.ensemble tests: descriptor, dry path, silence, hostile input, block-size and reset independence,
// mono normalling, pitch sway against the measured settings, bass, mono sum, level, low aliasing, smooth mode
// switches and parameter moves, loop stability, per-instance drift, no allocation in process.
// All checks run through the ABI descriptor, the way a host runs the module.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

namespace {
using Mod = ensemble::Ensemble;
using namespace ensemble;
constexpr uint32_t IN = 2, OUT = 2, PARAMS = P_COUNT;
constexpr double kPiD = 3.14159265358979323846;
constexpr double kRates[4] = {44100., 48000., 96000., 192000.};
using Vec = std::vector<float>;
using Params = std::array<float, PARAMS>;

Params defaults() {
    Params p{};
    for (int i = 0; i < int(PARAMS); ++i) p[i] = kRange[i].init;
    return p;
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.ensemble") == 0 && std::strcmp(d->name, "Ensemble") == 0 && d->version == 1);
    REQUIRE(d->input_count == IN && d->output_count == OUT && d->param_count == PARAMS);
    const char *io[2] = {"left", "right"};
    for (uint32_t i = 0; i < 2; ++i) {
        REQUIRE(std::strcmp(d->inputs[i].id, io[i]) == 0 && std::strcmp(d->outputs[i].id, io[i]) == 0);
        REQUIRE(d->inputs[i].hint == WS2_AUDIO && d->inputs[i].poly == WS2_SUM && d->outputs[i].hint == WS2_AUDIO);
        REQUIRE(std::strcmp(d->inputs[i].stereo_pair, "stereo") == 0 && std::strcmp(d->outputs[i].stereo_pair, "stereo") == 0);
    }
    // IDs, order and legacy indices are permanent; the engine's range table must agree with the descriptor.
    const char *ids[PARAMS] = {"mode", "depth", "speed", "shimmer", "drift", "size", "warmth", "bloom", "width", "mix"};
    for (uint32_t i = 0; i < PARAMS; ++i) {
        const auto &p = d->params[i];
        REQUIRE(std::strcmp(p.id, ids[i]) == 0 && p.legacy_index == i);
        REQUIRE(p.minimum == kRange[i].lo && p.maximum == kRange[i].hi && p.initial == kRange[i].init);
        REQUIRE((p.flags & WS2_AUTOMATABLE) && (p.flags & WS2_MODULATABLE));
        REQUIRE(bool(p.flags & WS2_STEPPED) == (i == P_MODE));
    }
    REQUIRE(d->params[P_SPEED].taper == WS2_LOG && d->params[P_SIZE].taper == WS2_LOG);
}

// ---- Harness: one instance, any block size, constant or per-sample parameters. ----
struct Arena {
    std::vector<unsigned char> bytes = std::vector<unsigned char>(1 << 18);
    size_t used = 0;
    static void *WS2_CALL alloc(void *ctx, size_t n, size_t align, uint32_t) {
        auto &a = *static_cast<Arena *>(ctx);
        const uintptr_t base = reinterpret_cast<uintptr_t>(a.bytes.data());
        const uintptr_t next = (base + a.used + align - 1) & ~(uintptr_t(align) - 1);
        if (next - base + n > a.bytes.size()) return nullptr;
        a.used = next - base + n;
        return a.bytes.data() + (next - base);
    }
};
struct Stream {
    const Vec *left = nullptr, *right = nullptr; // right == nullptr: unpatched
    const Vec *sweep[PARAMS] = {};
    Params base = defaults();
};
struct Out { Vec l, r; };
struct Inst {
    Arena arena;
    ws2_host host{sizeof(host), &arena, Arena::alloc};
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    double rate;
    uint64_t position = 0;
    explicit Inst(double r, uint64_t seed = 123) : rate(r) {
        const ws2_config cfg{sizeof(cfg), r, 4096, 1, seed, nullptr, 0};
        state = d->create(&host);
        REQUIRE(state && d->prepare(state, &cfg, &host) == WS2_OK);
    }
    ~Inst() { d->destroy(state); }
    void run(const Stream &s, size_t from, uint32_t frames, Out &o) {
        const float *rows[IN] = {s.left->data() + from, s.right ? s.right->data() + from : nullptr};
        float zero = 0.f;
        const float *zero_row = &zero;
        ws2_signal inputs[IN]{};
        inputs[0] = {sizeof(ws2_signal), &rows[0], 1, uint32_t(WS2_CONNECTED)};
        inputs[1] = s.right ? ws2_signal{sizeof(ws2_signal), &rows[1], 1, uint32_t(WS2_CONNECTED)}
                            : ws2_signal{sizeof(ws2_signal), &zero_row, 1, uint32_t(WS2_CONSTANT)};
        static float buf[OUT][4096];
        float *out_rows[OUT] = {buf[0], buf[1]};
        ws2_signal_out outputs[OUT]{};
        for (uint32_t p = 0; p < OUT; ++p) outputs[p] = {sizeof(ws2_signal_out), &out_rows[p], 1, 0, 1};
        float values[PARAMS];
        const float *prow[PARAMS];
        ws2_signal params[PARAMS]{};
        for (uint32_t p = 0; p < PARAMS; ++p) {
            if (s.sweep[p]) {
                prow[p] = s.sweep[p]->data() + from;
                params[p] = {sizeof(ws2_signal), &prow[p], 1, 0};
            } else {
                values[p] = s.base[p];
                prow[p] = &values[p];
                params[p] = {sizeof(ws2_signal), &prow[p], 1, WS2_CONSTANT};
            }
        }
        ws2_process ctx{};
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = rate;
        ctx.channels = 1;
        ctx.input_count = IN;
        ctx.output_count = OUT;
        ctx.param_count = PARAMS;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
        ctx.frames = frames;
        ctx.frame_position = position;
        int code = WS2_INVALID;
        {
            allocation_watch::Scope no_alloc;
            code = d->process(state, &ctx);
            REQUIRE(no_alloc.allocations() == 0);
        }
        REQUIRE(code == WS2_OK);
        for (auto &op : outputs) REQUIRE(op.channels == 1 && !(op.flags & WS2_CONSTANT));
        position += frames;
        o.l.insert(o.l.end(), buf[0], buf[0] + frames);
        o.r.insert(o.r.end(), buf[1], buf[1] + frames);
    }
    void render(const Stream &s, uint32_t chunk, Out &o) {
        const size_t n = s.left->size();
        for (size_t at = 0; at < n; at += chunk) run(s, at, uint32_t(std::min<size_t>(chunk, n - at)), o);
    }
};
Out render(double rate, const Stream &s, uint32_t chunk = 256) {
    Inst inst(rate);
    Out o;
    inst.render(s, chunk, o);
    return o;
}
bool bit_equal(const Vec &a, const Vec &b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0);
}
Vec sine(size_t n, double f, double rate, double amp, double phase = 0.) {
    Vec v(n);
    for (size_t i = 0; i < n; ++i) v[i] = float(amp * std::sin(2 * kPiD * f * double(i) / rate + phase));
    return v;
}
Vec noise(size_t n, double amp, uint32_t seed = 1) {
    Vec v(n);
    for (auto &x : v) {
        seed = seed * 1664525u + 1013904223u;
        x = float(amp * (double(seed >> 8) / double(1u << 24) * 2.0 - 1.0));
    }
    return v;
}
bool all_finite(const Vec &v, float bound) {
    for (float x : v) if (!std::isfinite(x) || std::fabs(x) > bound) return false;
    return true;
}
double rms(const Vec &v, size_t from, size_t to) {
    double s = 0;
    for (size_t i = from; i < to; ++i) s += double(v[i]) * v[i];
    return std::sqrt(s / double(to - from));
}


double max_d2(const Vec &v, size_t from, size_t to) { // a click shows as a jump in the second difference
    double m = 0;
    for (size_t i = std::max<size_t>(from, 2); i < to; ++i) m = std::max(m, std::fabs(double(v[i]) - 2.0 * v[i - 1] + v[i - 2]));
    return m;
}
double db(double v) { return 20 * std::log10(v + 1e-12); }
// Amplitude of one frequency by correlation over [from, from + n).
double tone(const Vec &v, double f, double rate, size_t from, size_t n) {
    double a = 0, b = 0, w = 0;
    for (size_t i = 0; i < n; ++i) {
        const double h = .5 - .5 * std::cos(2 * kPiD * double(i) / double(n)), p = 2 * kPiD * f * double(i) / rate;
        a += h * v[from + i] * std::cos(p); b += h * v[from + i] * std::sin(p); w += h;
    }
    return 2 * std::sqrt(a * a + b * b) / w;
}
void still(Stream &s) { s.base[P_DEPTH] = s.base[P_SHIMMER] = s.base[P_DRIFT] = 0.f; }

void test_dry_is_untouched() {
    const Vec x = noise(9600, .5, 2), y = noise(9600, .5, 9);
    for (double rate : kRates)
        for (int m = 0; m < kModes; ++m) {
            Stream s;
            s.left = &x; s.right = &y;
            s.base[P_MIX] = 0.f; s.base[P_MODE] = float(m); s.base[P_BLOOM] = 1.f;
            const Out o = render(rate, s);
            REQUIRE(bit_equal(o.l, x) && bit_equal(o.r, y));
        }
    Inst inst(48000);
    REQUIRE(inst.d->latency_frames(inst.state) == 0);
}

void test_silence_is_silence() {
    const Vec z(9600, 0.f);
    for (int m = 0; m < kModes; ++m) {
        Stream s;
        s.left = s.right = &z;
        s.base = {float(m), 1.f, 6.f, 1.f, 1.f, 4.f, 1.f, 1.f, 2.f, 1.f};
        const Out o = render(48000, s);
        for (size_t i = 0; i < z.size(); ++i) REQUIRE(o.l[i] == 0.f && o.r[i] == 0.f);
    }
}

// Every extreme, hostile signals, all rates: finite, bounded, and quiet again once the input stops.
void test_extremes_are_safe() {
    for (double rate : kRates) {
        const size_t n = size_t(rate), stop = n / 2;
        Vec dc(n, 1.f), hot = noise(n, 8., 4), bad = noise(n, .5);
        for (size_t i = 100; i < n; i += 997) bad[i] = std::numeric_limits<float>::quiet_NaN();
        for (size_t i = 300; i < n; i += 1999) bad[i] = std::numeric_limits<float>::infinity();
        for (Vec *v : {&dc, &hot, &bad}) for (size_t i = stop; i < n; ++i) (*v)[i] = 0.f;
        for (const Vec *x : {&dc, &hot, &bad})
            for (int m = 0; m < kModes; ++m)
                for (float size : {.5f, 4.f})
                    for (float warm : {0.f, 1.f}) {
                        Stream s;
                        s.left = s.right = x;
                        s.base = {float(m), 1.f, 6.f, 1.f, 1.f, size, warm, 1.f, 2.f, 1.f};
                        const Out o = render(rate, s, 512);
                        REQUIRE(all_finite(o.l, 64.f) && all_finite(o.r, 64.f));
                        const double early = rms(o.l, stop - n / 10, stop), late = rms(o.l, n - n / 20, n);
                        REQUIRE(late < .3 * early + 1e-3); // bloom decays, it never runs away
                    }
    }
}

void test_block_size_and_reset() {
    const size_t n = 24000;
    const Vec x = noise(n, .3, 7), y = sine(n, 220., 48000, .4);
    Vec mode(n), size(n), depth(n);
    for (size_t i = 0; i < n; ++i) {
        mode[i] = float((i / 5000) % 5);
        size[i] = float(1.5 + std::sin(double(i) * .0007));
        depth[i] = float(.5 + .5 * std::sin(double(i) * .001));
    }
    Stream s;
    s.left = &x; s.right = &y;
    s.sweep[P_MODE] = &mode; s.sweep[P_SIZE] = &size; s.sweep[P_DEPTH] = &depth;
    s.base[P_BLOOM] = .6f;
    const Out whole = render(48000, s, 4096);
    for (uint32_t chunk : {1u, 3u, 64u, 255u, 1000u}) {
        const Out o = render(48000, s, chunk);
        REQUIRE(bit_equal(o.l, whole.l) && bit_equal(o.r, whole.r));
    }
    Inst inst(48000);
    Out first, second;
    inst.render(s, 256, first);
    inst.d->reset(inst.state);
    inst.render(s, 256, second);
    REQUIRE(bit_equal(first.l, second.l) && bit_equal(first.r, second.r));
    Out none;
    inst.run(s, 0, 0, none);
    REQUIRE(none.l.empty());
}

void test_mono_normalling() {
    const Vec x = noise(9600, .4, 3);
    for (int m = 0; m < kModes; ++m) {
        Stream mono, both;
        mono.left = &x;
        both.left = both.right = &x;
        mono.base[P_MODE] = both.base[P_MODE] = float(m);
        const Out a = render(48000, mono), b = render(48000, both);
        REQUIRE(bit_equal(a.l, b.l) && bit_equal(a.r, b.r));
        REQUIRE(!bit_equal(a.l, a.r)); // a mono source comes out stereo
    }
}

// Chorus I / II: the measured rate and swing give a known pitch sway (4 * rate * swing for a triangle).
void test_two_phase_sway() {
    for (double rate : {44100., 48000., 96000.})
        for (int m : {0, 1}) {
            const double hz = kMode[m].line[0].rate, expect = 4 * hz * kMode[m].line[0].swing * .001;
            const size_t n = size_t(rate * 5);
            const Vec x = sine(n, 1000., rate, .05);
            Stream s;
            s.left = &x;
            s.base[P_MODE] = float(m); s.base[P_MIX] = 1.f;
            s.base[P_SHIMMER] = s.base[P_DRIFT] = s.base[P_WARMTH] = 0.f;
            const Out o = render(rate, s);
            // Frequency from zero-crossing times, averaged over 20 periods.
            std::vector<double> at;
            for (size_t i = size_t(rate); i + 1 < n; ++i)
                if (o.l[i] < 0.f && o.l[i + 1] >= 0.f) at.push_back(double(i) + o.l[i] / double(o.l[i] - o.l[i + 1]));
            double lo = 9, hi = -9;
            for (size_t k = 20; k < at.size(); ++k) {
                const double dev = 20. * rate / (at[k] - at[k - 20]) / 1000. - 1.;
                lo = std::min(lo, dev); hi = std::max(hi, dev);
            }
            REQUIRE(hi > .75 * expect && hi < 1.5 * expect && -lo > .75 * expect && -lo < 1.5 * expect);
        }
}

void test_bass_stays_solid() {
    const double rate = 48000;
    const size_t n = size_t(rate * 8);
    const Vec x = sine(n, 55., rate, .3);
    const double in = rms(x, 0, n);
    for (int m = 0; m < kModes; ++m)
        for (float mix : {.5f, 1.f}) {
            Stream s;
            s.left = &x;
            s.base[P_MODE] = float(m); s.base[P_MIX] = mix;
            const Out o = render(rate, s);
            for (size_t at = size_t(rate); at + 9600 <= n; at += 4800) {
                const double d = db(rms(o.l, at, at + 9600) / in);
                REQUIRE(d > -5. && d < 4.);
            }
        }
}

// The bass crossover must not cut a hole above itself (review finding): averaged over the sway, no low note loses
// much. Chorus I+II barely moves its delay, so at equal mix it keeps the fixed comb notch of the real effect; it
// is checked wet, where there is no dry signal to cancel against.
void test_low_mids_keep_their_level() {
    const double rate = 48000;
    const size_t n = size_t(rate * 8), from = size_t(rate);
    for (int m = 0; m < kModes; ++m)
        for (float mix : {.5f, .75f, 1.f}) {
            if (m == 2 && mix < 1.f) continue;
            for (double f = 80.; f < 400.; f *= 1.12) {
                const Vec x = sine(n, f, rate, .25);
                Stream s;
                s.left = &x;
                s.base[P_MODE] = float(m); s.base[P_MIX] = mix;
                const Out o = render(rate, s);
                const double l = rms(o.l, from, n), r = rms(o.r, from, n), level = db(std::sqrt(.5 * (l * l + r * r)) / rms(x, from, n));
                if (level < -6.) std::fprintf(stderr, "mode %d mix %.2f %.0f Hz: %.1f dB\n", m, mix, f, level);
                REQUIRE(level > -6. && level < 4.5);
            }
        }
}

// Two instances wander differently; the same seed repeats exactly.
void test_drift_is_per_instance() {
    const Vec x = noise(24000, .3, 5);
    Stream s;
    s.left = &x;
    Out a, b, c;
    Inst(48000, 1).render(s, 256, a);
    Inst(48000, 1).render(s, 256, b);
    Inst(48000, 2).render(s, 256, c);
    REQUIRE(bit_equal(a.l, b.l) && !bit_equal(a.l, c.l));
}

// The wet sound matches the dry level, sums to mono without collapsing, and Width leaves the mono sum alone.
void test_level_and_mono() {
    const double rate = 48000;
    const size_t n = size_t(rate * 6);
    Vec x(n, 0.f); // a plain saw chord, harmonics up to 6 kHz
    for (double f : {110., 220., 261.63, 329.63, 493.88})
        for (int k = 1; k * f < 6000.; ++k)
            for (size_t i = 0; i < n; ++i) x[i] += float(.06 / k * std::sin(2 * kPiD * f * k * double(i) / rate + k * k));
    const double in = rms(x, size_t(rate), n);
    for (int m = 0; m < kModes; ++m)
        for (float mix : {.5f, 1.f}) {
            Vec mono[3];
            int at = 0;
            for (float width : {0.f, 1.f, 2.f}) {
                Stream s;
                s.left = &x;
                s.base[P_MODE] = float(m); s.base[P_MIX] = mix; s.base[P_WIDTH] = width;
                const Out o = render(rate, s);
                Vec &v = mono[at++];
                v.resize(n);
                double p = 0;
                for (size_t i = 0; i < n; ++i) v[i] = .5f * (o.l[i] + o.r[i]);
                for (size_t i = size_t(rate); i < n; ++i) p += .5 * (double(o.l[i]) * o.l[i] + double(o.r[i]) * o.r[i]);
                const double level = db(std::sqrt(p / double(n - size_t(rate))) / in), sum = db(rms(v, size_t(rate), n) / in);
                if (width == 1.f) REQUIRE(std::fabs(level) < 2.);
                REQUIRE(sum > -4.);
            }
            for (size_t i = 0; i < n; ++i) REQUIRE(std::fabs(mono[0][i] - mono[2][i]) < 1e-5f);
        }
}

// A pure tone through still lines leaves nothing but its harmonics.
void test_low_aliasing() {
    const double rate = 48000, f = 5003.;
    const size_t n = size_t(rate * 2);
    const Vec x = sine(n, f, rate, .5);
    for (int m : {0, 3, 4}) {
        Stream s;
        s.left = &x;
        s.base[P_MODE] = float(m); s.base[P_MIX] = 1.f;
        still(s);
        const Out o = render(rate, s);
        for (double g = 137.; g < 20000.; g += 211.)
            if (std::fabs(g - f) > 60. && std::fabs(g - 2 * f) > 60. && std::fabs(g - 3 * f) > 60.)
                REQUIRE(db(tone(o.l, g, rate, n / 2, n / 2)) < -80.);
    }
    // At the largest size the chip runs near 19 kHz: whatever isn't the tone stays well under it.
    for (double hz : {5003., 7001., 9001.}) {
        const Vec y = sine(n, hz, rate, .25);
        Stream s;
        s.left = &y;
        s.base[P_MODE] = 4.f; s.base[P_SIZE] = 4.f; s.base[P_MIX] = 1.f;
        still(s);
        const Out o = render(rate, s);
        const double all = rms(o.l, n / 2, n), main = tone(o.l, hz, rate, n / 2, n / 2) / std::sqrt(2.);
        const double rest = std::sqrt(std::max(0., all * all - main * main));
        REQUIRE(db(rest / rms(y, n / 2, n)) < -40.);
    }
}

void test_moves_are_smooth() {
    const double rate = 48000;
    const size_t seg = 19200, n = seg * 6;
    const Vec x = sine(n, 220., rate, .3);
    bool ok = true;
    // Steps on every control, and mode changes (the last one is reversed 5 ms later, mid-change).
    for (int p = 0; p < int(PARAMS); ++p) {
        Vec v(n);
        for (size_t i = 0; i < n; ++i) v[i] = (i / seg) % 2 ? kRange[p].hi : kRange[p].lo;
        if (p == P_MODE) {
            for (size_t i = 0; i < n; ++i) v[i] = float((i / seg) % 5);
            for (size_t i = 5 * seg + 240; i < n; ++i) v[i] = 4.f;
        }
        Stream s;
        s.left = &x;
        s.base[P_MIX] = .7f;
        s.sweep[p] = &v;
        const Out o = render(rate, s);
        // No step may exceed what steady playback at the settings on either side of it already does.
        double steady = 0;
        for (float to : {kRange[p].lo, kRange[p].hi, 1.f, 2.f, 3.f}) {
            if (p != P_MODE && to != kRange[p].lo && to != kRange[p].hi) continue;
            Stream ref;
            ref.left = &x;
            ref.base[P_MIX] = .7f;
            ref.base[p] = to;
            const Out r = render(rate, ref);
            steady = std::max({steady, max_d2(r.l, 9600, n), max_d2(r.r, 9600, n)});
        }
        const double limit = 1.5 * steady + 2e-4;
        const double got = std::max(max_d2(o.l, 4800, n), max_d2(o.r, 4800, n));
        std::printf("  %s: largest move %.5f, steady %.5f\n", ws::Module<Mod>::descriptor()->params[p].id, got, steady);
        if (got > limit) std::fprintf(stderr, "param %d: step %.5f, limit %.5f\n", p, got, limit);
        ok = ok && got <= limit;
    }
    REQUIRE(ok);
}

// Audio-rate and full-range modulation of everything at once stays finite and bounded.
void test_wild_modulation() {
    const size_t n = 48000;
    const Vec x = noise(n, .7, 21);
    Vec v[PARAMS];
    Stream s;
    s.left = &x;
    for (uint32_t p = 0; p < PARAMS; ++p) {
        const Vec r = noise(n, 1., 100 + p);
        v[p].resize(n);
        for (size_t i = 0; i < n; ++i) v[p][i] = kRange[p].lo + (kRange[p].hi - kRange[p].lo) * (.5f + .5f * r[i - i % (1 + 37 * p)]);
        s.sweep[p] = &v[p];
    }
    v[P_SIZE][5000] = std::numeric_limits<float>::quiet_NaN();
    v[P_MODE][7000] = -1e9f;
    const Out o = render(48000, s);
    REQUIRE(all_finite(o.l, 16.f) && all_finite(o.r, 16.f));
}
} // namespace

int main() {
#define RUN(t) do { t(); std::printf("%s ok\n", #t); std::fflush(stdout); } while (0)
    RUN(test_descriptor);
    RUN(test_dry_is_untouched);
    RUN(test_silence_is_silence);
    RUN(test_extremes_are_safe);
    RUN(test_block_size_and_reset);
    RUN(test_mono_normalling);
    RUN(test_two_phase_sway);
    RUN(test_bass_stays_solid);
    RUN(test_low_mids_keep_their_level);
    RUN(test_drift_is_per_instance);
    RUN(test_level_and_mono);
    RUN(test_low_aliasing);
    RUN(test_moves_are_smooth);
    RUN(test_wild_modulation);
    std::printf("Ensemble tests PASS (instance %zu bytes)\n", sizeof(Mod));
}

// SPDX-License-Identifier: GPL-3.0-only
// essentials.ember tests: descriptor, latency, silence, finite output on hostile input, block-size and
// reset independence, mix 0 = delayed dry, mono normalling, smooth circuit / filter switches, filter
// stability at maximum resonance, envelope output, auto-gain range, no allocation in process.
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
using Mod = ember::Ember;
constexpr uint32_t IN = 2, OUT = 3, PARAMS = ember::P_COUNT;
constexpr double kPi = 3.14159265358979323846;
constexpr uint32_t kLatency = 37;
constexpr double kRates[4] = {44100., 48000., 96000., 192000.};
using Vec = std::vector<float>;
using Params = std::array<float, PARAMS>;

Params defaults() {
    Params p{};
    for (int i = 0; i < int(PARAMS); ++i) p[i] = ember::kRange[i].init;
    return p;
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.ember") == 0);
    REQUIRE(std::strcmp(d->name, "Ember") == 0);
    REQUIRE(d->version == 1);
    REQUIRE(d->input_count == IN && d->output_count == OUT && d->param_count == PARAMS);
    const char *in_ids[IN] = {"left", "right"};
    for (uint32_t i = 0; i < IN; ++i) {
        REQUIRE(std::strcmp(d->inputs[i].id, in_ids[i]) == 0);
        REQUIRE(d->inputs[i].hint == WS2_AUDIO && d->inputs[i].poly == WS2_SUM);
        REQUIRE(d->inputs[i].stereo_pair && std::strcmp(d->inputs[i].stereo_pair, "stereo") == 0);
    }
    const char *out_ids[OUT] = {"left", "right", "env"};
    for (uint32_t i = 0; i < OUT; ++i) REQUIRE(std::strcmp(d->outputs[i].id, out_ids[i]) == 0);
    REQUIRE(d->outputs[0].hint == WS2_AUDIO && d->outputs[1].hint == WS2_AUDIO && d->outputs[2].hint == WS2_CV_UNI);
    REQUIRE(d->outputs[2].stereo_pair == nullptr);
    // IDs, order and legacy indices are permanent; the engine's range table must agree with the descriptor.
    const char *ids[PARAMS] = {"drive", "circuit", "character", "emphasis", "filter_type", "cutoff", "resonance",
                               "low", "high", "env_attack", "env_release", "env_drive", "env_filter", "auto_gain",
                               "width", "output", "mix"};
    for (uint32_t i = 0; i < PARAMS; ++i) {
        const auto &p = d->params[i];
        REQUIRE(std::strcmp(p.id, ids[i]) == 0);
        REQUIRE(p.legacy_index == i);
        REQUIRE(p.minimum == ember::kRange[i].lo && p.maximum == ember::kRange[i].hi && p.initial == ember::kRange[i].init);
        REQUIRE(p.flags & WS2_AUTOMATABLE);
        const bool stepped = i == ember::P_CIRCUIT || i == ember::P_FILTER_TYPE;
        REQUIRE(bool(p.flags & WS2_STEPPED) == stepped);
        if (stepped) REQUIRE(p.step == 1.f);
    }
    REQUIRE(d->params[ember::P_CUTOFF].taper == WS2_LOG);
    REQUIRE(ember::Engine::latency() == kLatency);
}

// ---- Harness: one instance, any block size, constant or per-sample parameters. ----
struct Arena {
    std::vector<unsigned char> bytes = std::vector<unsigned char>(1 << 20);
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
struct Out { Vec l, r, e; };
struct Inst {
    Arena arena;
    ws2_host host{sizeof(host), &arena, Arena::alloc};
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    double rate;
    uint64_t position = 0;
    explicit Inst(double r) : rate(r) {
        const ws2_config cfg{sizeof(cfg), r, 4096, 1, 123, nullptr, 0};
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
        float *out_rows[OUT] = {buf[0], buf[1], buf[2]};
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
        o.e.insert(o.e.end(), buf[2], buf[2] + frames);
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
    for (size_t i = 0; i < n; ++i) v[i] = float(amp * std::sin(2 * kPi * f * double(i) / rate + phase));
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

void test_latency_reported() {
    for (double rate : kRates) {
        Inst inst(rate);
        REQUIRE(inst.d->latency_frames(inst.state) == kLatency);
        // Mix 0: the output is the dry signal through the same oversampling path, so an impulse peaks
        // kLatency frames later. The exact group delay is 36.625 frames (31 + 5.5 half-band, plus the
        // ADAA half-sample at 4x, which the dry path matches); the host is told the rounded 37. A low
        // two-tone therefore matches the input evaluated 36.625 frames earlier to within 1e-3.
        Vec x(400, 0.f);
        x[10] = .5f;
        Stream s;
        s.left = &x;
        s.base[ember::P_MIX] = 0.f;
        s.base[ember::P_DRIVE] = 40.f;
        const Out o = render(rate, s);
        size_t peak = 0;
        for (size_t i = 0; i < o.l.size(); ++i) if (std::fabs(o.l[i]) > std::fabs(o.l[peak])) peak = i;
        REQUIRE(peak == 10 + kLatency);
        Vec t = sine(4000, 300., rate, .4), u = sine(4000, 1700., rate, .3, .4);
        for (size_t i = 0; i < t.size(); ++i) t[i] += u[i];
        s.left = &t;
        const Out d = render(rate, s);
        double worst = 0;
        for (size_t i = 200; i < t.size(); ++i) {
            const double at = double(i) - 36.625;
            const double ref = .4 * std::sin(2 * kPi * 300. * at / rate) + .3 * std::sin(2 * kPi * 1700. * at / rate + .4);
            worst = std::max(worst, std::fabs(double(d.l[i]) - ref));
        }
        REQUIRE(worst < 1e-3);
    }
}

void test_silence_is_silence() {
    const Vec z(9600, 0.f);
    for (int c = 0; c < 8; ++c)
        for (float ft : {0.f, 1.f, 5.f}) {
            Stream s;
            s.left = &z;
            s.right = &z;
            s.base[ember::P_CIRCUIT] = float(c);
            s.base[ember::P_DRIVE] = 40.f;
            s.base[ember::P_CHARACTER] = 1.f;
            s.base[ember::P_EMPHASIS] = 1.f;
            s.base[ember::P_FILTER_TYPE] = ft;
            s.base[ember::P_RESONANCE] = 1.f;
            s.base[ember::P_LOW] = 12.f;
            s.base[ember::P_HIGH] = 12.f;
            s.base[ember::P_ENV_DRIVE] = 24.f;
            s.base[ember::P_OUTPUT] = 12.f;
            const Out o = render(48000, s);
            for (size_t i = 0; i < z.size(); ++i) REQUIRE(o.l[i] == 0.f && o.r[i] == 0.f && o.e[i] == 0.f);
        }
}

void test_hostile_input_stays_finite() {
    const size_t n = 24000;
    Vec dc(n, 1.f), square(n), huge(n), bad = noise(n, .5);
    for (size_t i = 0; i < n; ++i) {
        square[i] = (i / 37) % 2 ? 1.f : -1.f;
        huge[i] = (i % 3 == 0) ? 1e30f : -1e6f;
    }
    for (size_t i = 100; i < n; i += 997) bad[i] = std::numeric_limits<float>::quiet_NaN();
    for (size_t i = 300; i < n; i += 1999) bad[i] = std::numeric_limits<float>::infinity();
    for (const Vec *x : {&dc, &square, &huge, &bad})
        for (int c = 0; c < 8; ++c)
            for (float res : {0.f, 1.f}) {
                Stream s;
                s.left = x;
                s.right = x;
                s.base[ember::P_CIRCUIT] = float(c);
                s.base[ember::P_DRIVE] = 40.f;
                s.base[ember::P_ENV_DRIVE] = 24.f;
                s.base[ember::P_CHARACTER] = 1.f;
                s.base[ember::P_EMPHASIS] = -1.f;
                s.base[ember::P_FILTER_TYPE] = 5.f;
                s.base[ember::P_RESONANCE] = res;
                s.base[ember::P_LOW] = 12.f;
                s.base[ember::P_HIGH] = 12.f;
                s.base[ember::P_OUTPUT] = 12.f;
                s.base[ember::P_WIDTH] = 2.f;
                const Out o = render(48000, s);
                REQUIRE(all_finite(o.l, 1e4f) && all_finite(o.r, 1e4f) && all_finite(o.e, 1.f));
            }
    // DC is blocked: a held 1.0 input decays to nothing in the wet path.
    Stream s;
    s.left = &dc;
    s.base[ember::P_DRIVE] = 40.f;
    const Out o = render(48000, s);
    REQUIRE(std::fabs(o.l.back()) < 1e-4f);
}

void test_block_size_and_reset() {
    const size_t n = 12000;
    const Vec x = noise(n, .3, 7), y = sine(n, 220., 48000, .4);
    Vec cutoff(n), drive(n), circuit(n);
    for (size_t i = 0; i < n; ++i) {
        cutoff[i] = float(100.0 * std::pow(100.0, double(i) / n));
        drive[i] = float(20.0 + 20.0 * std::sin(double(i) * .001));
        circuit[i] = float((i / 2500) % 8);
    }
    Stream s;
    s.left = &x;
    s.right = &y;
    s.sweep[ember::P_CUTOFF] = &cutoff;
    s.sweep[ember::P_DRIVE] = &drive;
    s.sweep[ember::P_CIRCUIT] = &circuit;
    s.base[ember::P_FILTER_TYPE] = 1.f;
    s.base[ember::P_RESONANCE] = .8f;
    s.base[ember::P_ENV_FILTER] = 2.f;
    s.base[ember::P_EMPHASIS] = .5f;
    const Out whole = render(48000, s, 4096);
    for (uint32_t chunk : {1u, 3u, 64u, 255u, 1000u}) {
        const Out o = render(48000, s, chunk);
        REQUIRE(bit_equal(o.l, whole.l) && bit_equal(o.r, whole.r) && bit_equal(o.e, whole.e));
    }
    // reset() returns the instance to its prepared state.
    Inst inst(48000);
    Out first, second;
    inst.render(s, 256, first);
    inst.d->reset(inst.state);
    inst.render(s, 256, second);
    REQUIRE(bit_equal(first.l, second.l) && bit_equal(first.r, second.r));
    // A zero-frame block is a no-op.
    Out none;
    inst.run(s, 0, 0, none);
    REQUIRE(none.l.empty());
}

void test_mono_normalling() {
    const Vec x = noise(9600, .4, 3);
    for (int c : {0, 3, 6}) {
        Stream mono, stereo;
        mono.left = &x;
        stereo.left = stereo.right = &x;
        mono.base[ember::P_CIRCUIT] = stereo.base[ember::P_CIRCUIT] = float(c);
        const Out m = render(48000, mono), st = render(48000, stereo);
        REQUIRE(bit_equal(m.l, m.r));
        double worst = 0;
        for (size_t i = 0; i < x.size(); ++i) worst = std::max(worst, std::fabs(double(m.l[i]) - st.l[i]));
        REQUIRE(worst < 1e-5);
    }
}

// Switching circuits or filter types mid-note crossfades: the largest sample step around a switch stays
// within a small factor of the largest step in steady playback of the same settings.
double max_step(const Vec &v, size_t from, size_t to) {
    double m = 0;
    for (size_t i = std::max<size_t>(from, 1); i < to; ++i) m = std::max(m, std::fabs(double(v[i]) - v[i - 1]));
    return m;
}
void test_switches_are_smooth() {
    const double rate = 48000;
    const size_t seg = 9600, n = seg * 8;
    const Vec x = sine(n, 110., rate, .25);
    Vec circuit(n), ftype(n);
    for (size_t i = 0; i < n; ++i) {
        circuit[i] = float((i / seg) % 8);
        ftype[i] = float((i / seg) % 6);
    }
    for (int which = 0; which < 2; ++which) {
        Stream s;
        s.left = &x;
        s.base[ember::P_DRIVE] = 18.f;
        s.base[ember::P_CUTOFF] = 900.f;
        s.base[ember::P_FILTER_TYPE] = 1.f;
        if (which == 0) s.sweep[ember::P_CIRCUIT] = &circuit;
        else s.sweep[ember::P_FILTER_TYPE] = &ftype;
        const Out o = render(rate, s);
        REQUIRE(all_finite(o.l, 16.f));
        for (size_t k = 1; k < 8; ++k) {
            const size_t at = k * seg;
            const double around = max_step(o.l, at - 50, at + 2000);
            const double steady = std::max(max_step(o.l, at - seg / 2, at - 50), max_step(o.l, at + 4000, at + seg - 50));
            REQUIRE(around <= 1.6 * steady + 1e-3);
        }
    }
}

void test_filter_stable_at_max_resonance() {
    for (double rate : kRates) {
        const size_t n = size_t(rate);
        const Vec x = noise(n, .5, 11);
        Vec cutoff(n);
        for (size_t i = 0; i < n; ++i) cutoff[i] = float(20.0 * std::pow(1000.0, double(i) / n)); // 20 Hz .. 20 kHz
        for (float ft : {1.f, 2.f, 3.f, 4.f, 5.f}) {
            Stream s;
            s.left = &x;
            s.sweep[ember::P_CUTOFF] = &cutoff;
            s.base[ember::P_FILTER_TYPE] = ft;
            s.base[ember::P_RESONANCE] = 1.f;
            s.base[ember::P_ENV_FILTER] = 6.f;
            s.base[ember::P_DRIVE] = 30.f;
            const Out o = render(rate, s);
            REQUIRE(all_finite(o.l, 64.f));
        }
    }
}

void test_envelope_output() {
    const double rate = 48000;
    Vec x = sine(96000, 200., rate, 1.0);
    for (size_t i = 24000; i < x.size(); ++i) x[i] = 0.f;
    Stream s;
    s.left = &x;
    const Out o = render(rate, s);
    REQUIRE(o.e[20000] > .95f && o.e[20000] <= 1.f);  // a full-scale sine sits at the top of the range
    // The follower releases exponentially (150 ms) and maps -48..0 dBFS to 0..1: half a second after
    // the input stops it reads about .4, and it reaches the floor within 0.85 s.
    REQUIRE(o.e[48000] > .3f && o.e[48000] < .5f);
    REQUIRE(o.e[95999] == 0.f);
    for (float v : o.e) REQUIRE(v >= 0.f && v <= 1.f);
}

// Auto-gain keeps a -18 dBFS noise close to its level across circuits and drive (fully off-board
// loudness is measured in app/local/ember; this is a coarse RMS bound so a broken table fails here).
void test_auto_gain_holds_level() {
    const double rate = 48000;
    const size_t n = size_t(rate * 4);
    const Vec x = noise(n, .125 * std::sqrt(3.0), 5); // uniform noise, RMS -18 dBFS
    const double in = rms(x, n / 2, n);
    for (int c = 0; c < 8; ++c)
        for (float drive : {0.f, 20.f, 40.f}) {
            Stream s;
            s.left = &x;
            s.base[ember::P_CIRCUIT] = float(c);
            s.base[ember::P_DRIVE] = drive;
            const Out o = render(rate, s, 512);
            const double db = 20 * std::log10(rms(o.l, n / 2, n) / in);
            if (std::fabs(db) > 4.0) std::fprintf(stderr, "auto-gain circuit %d drive %.0f: %.2f dB\n", c, drive, db);
            REQUIRE(std::fabs(db) < 4.0);
        }
}

// Review findings (2026-12-13), one regression test each.
double max_d2(const Vec &v, size_t from, size_t to) {
    double m = 0;
    for (size_t i = std::max<size_t>(from, 2); i < to; ++i) m = std::max(m, std::fabs(double(v[i]) - 2.0 * v[i - 1] + v[i - 2]));
    return m;
}
// A moving Character re-bases the ADAA on the new curve: no crackle on Clip or Fold at full drive.
void test_character_modulation_is_smooth() {
    const double rate = 48000;
    const size_t n = size_t(rate);
    const Vec x = sine(n, 100., rate, .5);
    Vec lfo(n);
    for (size_t i = 0; i < n; ++i) lfo[i] = float(.5 + .5 * std::sin(2 * kPi * 3.0 * double(i) / rate));
    for (int c : {5, 7}) {
        Stream still, moving;
        for (Stream *s : {&still, &moving}) {
            s->left = &x;
            s->base[ember::P_CIRCUIT] = float(c);
            s->base[ember::P_DRIVE] = 40.f;
            s->base[ember::P_AUTO_GAIN] = 0.f;
        }
        moving.sweep[ember::P_CHARACTER] = &lfo;
        double ref = 0;
        for (float ch : {0.f, .5f, 1.f}) {
            still.base[ember::P_CHARACTER] = ch;
            const Out o = render(rate, still);
            ref = std::max(ref, max_d2(o.l, 4800, n));
        }
        const Out o = render(rate, moving);
        const double got = max_d2(o.l, 4800, n);
        if (got > 1.5 * ref + 1e-3) std::fprintf(stderr, "character crackle circuit %d: %.4f vs %.4f\n", c, got, ref);
        REQUIRE(got <= 1.5 * ref + 1e-3);
    }
}
// Emphasis is undone exactly after the circuit; the Diode's clean low path must not change level with it.
void test_diode_lows_ignore_emphasis() {
    const double rate = 48000;
    const size_t n = size_t(rate);
    const Vec x = sine(n, 60., rate, .01);
    double level[3];
    int k = 0;
    for (float e : {-1.f, 0.f, 1.f}) {
        Stream s;
        s.left = &x;
        s.base[ember::P_CIRCUIT] = 4.f;
        s.base[ember::P_DRIVE] = 0.f;
        s.base[ember::P_AUTO_GAIN] = 0.f;
        s.base[ember::P_EMPHASIS] = e;
        const Out o = render(rate, s);
        level[k++] = 20 * std::log10(rms(o.l, n / 2, n));
    }
    REQUIRE(std::fabs(level[0] - level[1]) < .5 && std::fabs(level[2] - level[1]) < .5);
}
// Unpatching R freezes the right side; repatching it must start from silence, not replay old state.
void test_mono_to_stereo_starts_clean() {
    const double rate = 48000;
    const size_t a = 94 * 256, b = 188 * 256, c = 94 * 256, n = a + b + c; // whole 256-frame blocks
    Vec x = noise(n, .8, 3), zero(n, 0.f);
    for (size_t i = a; i < n; ++i) x[i] = 0.f;
    Inst inst(rate);
    Out o;
    Stream stereo, mono;
    stereo.left = &x; stereo.right = &x;
    mono.left = &x;
    for (Stream *s : {&stereo, &mono}) { s->base[ember::P_CIRCUIT] = 3.f; s->base[ember::P_DRIVE] = 24.f; }
    for (size_t at = 0; at < a; at += 256) inst.run(stereo, at, 256, o);
    for (size_t at = a; at < a + b; at += 256) inst.run(mono, at, 256, o);
    for (size_t at = a + b; at < n; at += 256) inst.run(stereo, at, 256, o);
    double peak = 0;
    for (size_t i = a + b; i < n; ++i) peak = std::max(peak, double(std::fabs(o.r[i])));
    REQUIRE(peak < 1e-3);
}
// Switching back during a circuit fade reverses it instead of dropping a slot.
void test_switch_back_mid_fade() {
    const double rate = 48000;
    const size_t seg = 9600, n = seg * 3;
    const Vec x = sine(n, 110., rate, .25);
    Vec circuit(n, 3.f);
    for (size_t i = seg; i < seg + 480; ++i) circuit[i] = 7.f; // back again 10 ms into the 20 ms fade
    for (size_t i = 2 * seg; i < 2 * seg + 240; ++i) circuit[i] = 1.f; // and a third target mid-fade
    for (size_t i = 2 * seg + 240; i < n; ++i) circuit[i] = 6.f;
    Stream s;
    s.left = &x;
    s.base[ember::P_DRIVE] = 18.f;
    s.sweep[ember::P_CIRCUIT] = &circuit;
    const Out o = render(rate, s);
    for (size_t at : {seg, 2 * seg}) {
        const double around = max_step(o.l, at - 50, at + 3000);
        const double steady = std::max(max_step(o.l, at - seg / 2, at - 50), max_step(o.l, at + 4000, at + seg - 50));
        if (around > 1.6 * steady + 1e-3) std::fprintf(stderr, "mid-fade switch at %zu: %.4f vs %.4f\n", at, around, steady);
        REQUIRE(around <= 1.6 * steady + 1e-3);
    }
}
} // namespace

int main() {
    test_descriptor();
    test_latency_reported();
    test_silence_is_silence();
    test_hostile_input_stays_finite();
    test_block_size_and_reset();
    test_mono_normalling();
    test_switches_are_smooth();
    test_filter_stable_at_max_resonance();
    test_envelope_output();
    test_auto_gain_holds_level();
    test_character_modulation_is_smooth();
    test_diode_lows_ignore_emphasis();
    test_mono_to_stereo_starts_clean();
    test_switch_back_mid_fade();
    std::printf("Ember: descriptor, latency, silence, hostile input, block/reset, normalling, switches, "
                "filter stability, envelope, auto-gain, character modulation, diode lows, mono->stereo and "
                "mid-fade switches PASS (instance %zu bytes)\n",
                sizeof(Mod));
}

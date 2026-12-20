// SPDX-License-Identifier: GPL-3.0-only
// essentials.wavefolder adapter tests, through the ABI descriptor: descriptor, memory and state, output level,
// voices and returning voices, the second input, block-size independence, the constant (sleep) path, hostile
// input and audio-rate rows, no allocation in process. The sound itself is tested in kernel_tests.cpp.
#include "../../../sdk/examples/test_support.h"
#include "../../../tests/native/abi2/allocation_watch.h"
#include "../dsp.h"
#include <cstring>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <string>
#include <vector>

namespace {
using namespace wavefolder;
using Vec = std::vector<float>;
using Params = std::array<float, P_COUNT>;
constexpr double kTau = 2. * fold::kPi;
constexpr uint32_t kLat = fold::kLatency;
constexpr double kDelay = fold::kLatencyExact; // the FIR pairs plus the ADAA's half sample at 4x
double delayed(double hz, double amp, size_t i) { return amp * std::sin(kTau * hz * (double(i) - kDelay) / 48000.); }

Params defaults() {
    Params p{};
    for (int i = 0; i < P_COUNT; ++i) p[i] = Wavefolder::params[i].initial;
    return p;
}
Params with(int mode, double amount, double sym = 0., double blend = 1.) {
    auto p = defaults();
    p[P_MODE] = float(mode); p[P_FOLD] = float(amount); p[P_SYMMETRY] = float(sym); p[P_BLEND] = float(blend);
    return p;
}

using Src = std::function<float(uint32_t, size_t)>;
struct Run {
    double rate = 48000.;
    uint32_t voices = 1, block = 64;
    size_t frames = 24000;
    Params base = defaults();
    Src a, b;                                   // empty: unpatched
    Src fold_row, sym_row;                      // per-sample parameter rows (a cable), per voice
    std::function<void(size_t, Params &)> change; // before every block
};
struct Out {
    std::vector<Vec> y;
    size_t constant_blocks = 0;
};

struct Inst {
    const ws2_descriptor *d = ws::Module<Wavefolder>::descriptor();
    std::vector<std::max_align_t> bytes = std::vector<std::max_align_t>(1 << 16);
    size_t used = 0;
    static void *WS2_CALL alloc(void *ctx, size_t n, size_t align, uint32_t) {
        auto &a = *static_cast<Inst *>(ctx);
        const uintptr_t base = reinterpret_cast<uintptr_t>(a.bytes.data());
        const uintptr_t next = (base + a.used + align - 1) & ~(uintptr_t(align) - 1);
        if (next - base + n > a.bytes.size() * sizeof(std::max_align_t)) return nullptr;
        a.used = next - base + n;
        return reinterpret_cast<void *>(next);
    }
    ws2_host host{sizeof(host), this, alloc};
    void *state = nullptr;
    explicit Inst(double rate) {
        const ws2_config cfg{sizeof(cfg), rate, 1024, 16, 1, nullptr, 0};
        state = d->create(&host);
        REQUIRE(state && d->prepare(state, &cfg, &host) == WS2_OK);
    }
    ~Inst() { d->destroy(state); }

    Out run(const Run &s) {
        Out out;
        out.y.resize(s.voices);
        std::vector<Vec> in[2], prow_data[2], o(16, Vec(1024));
        for (auto &x : in) x.assign(16, Vec(1024));
        for (auto &x : prow_data) x.assign(16, Vec(1024));
        float zero = 0.f;
        const float *zrow = &zero;
        Params p = s.base;
        for (size_t at = 0; at < s.frames; at += s.block) {
            const uint32_t n = uint32_t(std::min<size_t>(s.block, s.frames - at));
            if (s.change) s.change(at, p);
            const Src *src[2] = {&s.a, &s.b};
            const float *rows[2][16];
            ws2_signal inputs[2]{};
            for (int k = 0; k < 2; ++k) {
                if (!*src[k]) { inputs[k] = {sizeof(ws2_signal), &zrow, 1, WS2_CONSTANT}; continue; }
                for (uint32_t c = 0; c < s.voices; ++c) {
                    for (uint32_t i = 0; i < n; ++i) in[k][c][i] = (*src[k])(c, at + i);
                    rows[k][c] = in[k][c].data();
                }
                inputs[k] = {sizeof(ws2_signal), rows[k], s.voices, WS2_CONNECTED};
            }
            const float *prow[P_COUNT], *live[2][16];
            ws2_signal ps[P_COUNT]{};
            for (int k = 0; k < P_COUNT; ++k) { prow[k] = &p[k]; ps[k] = {sizeof(ws2_signal), &prow[k], 1, WS2_CONSTANT}; }
            const Src *pr[2] = {&s.fold_row, &s.sym_row};
            const int pid[2] = {P_FOLD, P_SYMMETRY};
            for (int k = 0; k < 2; ++k) {
                if (!*pr[k]) continue;
                for (uint32_t c = 0; c < s.voices; ++c) {
                    for (uint32_t i = 0; i < n; ++i) prow_data[k][c][i] = (*pr[k])(c, at + i);
                    live[k][c] = prow_data[k][c].data();
                }
                ps[pid[k]] = {sizeof(ws2_signal), live[k], s.voices, 0};
            }
            float *orow[16];
            for (int c = 0; c < 16; ++c) orow[c] = o[c].data();
            ws2_signal_out outs[1] = {{sizeof(ws2_signal_out), orow, 1, 0, 16}};
            ws2_process ctx{};
            ctx.struct_size = sizeof(ctx);
            ctx.sample_rate = s.rate;
            ctx.channels = s.voices;
            ctx.input_count = 2; ctx.output_count = 1; ctx.param_count = P_COUNT;
            ctx.inputs = inputs; ctx.outputs = outs; ctx.params = ps;
            ctx.frames = n; ctx.frame_position = at;
            int code;
            {
                allocation_watch::Scope watch;
                code = d->process(state, &ctx);
                REQUIRE(watch.allocations() == 0);
            }
            REQUIRE(code == WS2_OK && outs[0].channels == s.voices);
            const bool constant = outs[0].flags & WS2_CONSTANT;
            out.constant_blocks += constant;
            for (uint32_t c = 0; c < s.voices; ++c)
                for (uint32_t i = 0; i < n; ++i) out.y[c].push_back(o[c][constant ? 0 : i]);
        }
        return out;
    }
};
Out render(const Run &s) { return Inst(s.rate).run(s); }

Src sine(double hz, double rate, double amp) {
    return [=](uint32_t, size_t i) { return float(amp * std::sin(kTau * hz * double(i) / rate)); };
}
double peak(const Vec &v, size_t from = 0) {
    double m = 0.;
    for (size_t i = from; i < v.size(); ++i) m = std::max(m, double(std::abs(v[i])));
    return m;
}
// Power of one frequency (Goertzel over [from, from + n)), as an amplitude.
double tone(const Vec &v, double hz, double rate, size_t from, size_t n) {
    double re = 0., im = 0.;
    for (size_t i = 0; i < n; ++i) {
        const double ph = kTau * hz * double(i) / rate;
        re += v[from + i] * std::cos(ph);
        im += v[from + i] * std::sin(ph);
    }
    return 2. * std::sqrt(re * re + im * im) / double(n);
}
double rms(const Vec &v, size_t from, size_t n) {
    double s = 0.;
    for (size_t i = 0; i < n; ++i) s += double(v[from + i]) * v[from + i];
    return std::sqrt(s / double(n));
}

void test_descriptor() {
    const auto *d = ws::Module<Wavefolder>::descriptor();
    REQUIRE(std::string(d->id) == "essentials.wavefolder");
    REQUIRE(d->input_count == 2 && d->output_count == 1 && d->param_count == P_COUNT);
    REQUIRE(std::string(d->params[P_MODE].id) == "mode" && d->params[P_MODE].maximum == float(fold::kModes - 1));
    REQUIRE(!(d->params[P_FOLD].flags & WS2_STEPPED) && (d->params[P_FOLD].flags & WS2_MODULATABLE));
    Inst inst(48000.);
    REQUIRE(d->latency_frames(inst.state) == kLat);
}

// Output: +12 dB is 4x the level.
void test_level_bounds() {
    Run s;
    s.base = with(fold::SINE, .5);
    s.a = sine(220., 48000., .7);
    const auto ref = render(s);
    s.base[P_OUTPUT] = 12.f;
    const auto up = render(s);
    const double r = rms(up.y[0], 6000, 12000) / rms(ref.y[0], 6000, 12000);
    REQUIRE(std::abs(r - std::pow(10., .6)) < .01);
}

// Voices are independent; the second input sums with B Level; block size does not change the result.
void test_voices_inputs_blocks() {
    Run s;
    s.voices = 4;
    s.base = with(fold::SERGE, .6, .2);
    s.a = [](uint32_t c, size_t i) { return float(.7 * std::sin(kTau * (100. + 50. * c) * i / 48000.)); };
    s.frames = 9600;
    const auto many = render(s);
    for (uint32_t c = 0; c < 4; ++c) {
        Run one = s;
        one.voices = 1;
        one.a = [c](uint32_t, size_t i) { return float(.7 * std::sin(kTau * (100. + 50. * c) * i / 48000.)); };
        const auto single = render(one);
        for (size_t i = 0; i < s.frames; ++i) REQUIRE(std::abs(single.y[0][i] - many.y[c][i]) < 1e-6);
    }
    // In + In B at level 0.5 equals In carrying the sum.
    Run two;
    two.base = with(fold::LOCKHART, .5);
    two.base[P_B_LEVEL] = .5f;
    two.a = sine(200., 48000., .5);
    two.b = sine(330., 48000., .6);
    two.frames = 9600;
    const auto mixed = render(two);
    Run sum = two;
    sum.b = nullptr;
    sum.a = [](uint32_t, size_t i) { return float(.5 * std::sin(kTau * 200. * i / 48000.)) + .5f * float(.6 * std::sin(kTau * 330. * i / 48000.)); };
    const auto summed = render(sum);
    for (size_t i = 0; i < two.frames; ++i) REQUIRE(std::abs(mixed.y[0][i] - summed.y[0][i]) < 1e-5);
    // Block sizes 64 and 17 give the same result.
    Run b64 = s; b64.voices = 1;
    Run b17 = b64; b17.block = 17;
    b64.change = b17.change = [](size_t at, Params &p) { p[P_FOLD] = at < 4800 ? .2f : .9f; };
    const auto r64 = render(b64), r17 = render(b17);
    for (size_t i = 0; i < 4700; ++i) REQUIRE(std::abs(r64.y[0][i] - r17.y[0][i]) < 1e-6);
}

// The tables live in host memory taken in prepare; prepare fails cleanly without it.
void test_state_and_memory() {
    const auto *d = ws::Module<Wavefolder>::descriptor();
    ws2_memory m{};
    m.struct_size = sizeof(m);
    const ws2_config cfg{sizeof(cfg), 48000., 1024, 16, 1, nullptr, 0};
    REQUIRE(d->memory_requirements(&cfg, &m) == WS2_OK && m.large_bytes >= sizeof(Shared));
    // A host that gives the instance its memory but has no large memory left: prepare refuses.
    Inst full(48000.);
    ws2_host stingy{sizeof(stingy), &full, [](void *ctx, size_t n, size_t align, uint32_t hint) -> void * {
        return hint == WS2_LARGE ? nullptr : Inst::alloc(ctx, n, align, hint);
    }};
    void *state = d->create(&stingy);
    REQUIRE(state && d->prepare(state, &cfg, &stingy) != WS2_OK);
    d->destroy(state);
    // Two instances side by side render what each renders alone (nothing shared that is written).
    Run s;
    s.base = with(fold::SERGE, .7, .3);
    s.a = sine(220., 48000., .8);
    s.frames = 4800;
    const auto solo = render(s);
    Inst one(48000.), two(48000.);
    Run half = s;
    const auto x = one.run(half), y = two.run(half);
    for (size_t i = 0; i < s.frames; ++i) REQUIRE(x.y[0][i] == solo.y[0][i] && y.y[0][i] == solo.y[0][i]);
}

// A channel that vanishes and comes back continues where it stopped (core2 rule): it is not reset. Voice 1 of
// "wide, narrow, wide" renders exactly what it renders in "wide, wide", because it did not run in between.
void test_returning_voices() {
    Run wide;
    wide.voices = 2;
    wide.base = with(fold::LOCKHART, .5, .2);
    wide.a = [](uint32_t c, size_t i) { return float(.6 * std::sin(kTau * (150. + 100. * c) * i / 48000.)); };
    wide.frames = 4800;
    Run narrow = wide;
    narrow.voices = 1;
    narrow.frames = 960;
    Inst a(48000.), b(48000.);
    a.run(wide);
    const auto steady = a.run(wide);
    b.run(wide);
    b.run(narrow);
    const auto back = b.run(wide);
    for (size_t i = 0; i < wide.frames; ++i) REQUIRE(back.y[1][i] == steady.y[1][i]);
}

// Sleep: with nothing patched the module settles to constant silence; it wakes cleanly.
void test_sleep() {
    Run s;
    s.base = with(fold::TRIANGLE, .5, .5);
    s.frames = 48000;
    const auto idle = render(s);
    REQUIRE(idle.constant_blocks > 500); // asleep within about 0.3 s
    for (size_t i = 24000; i < 48000; ++i) REQUIRE(idle.y[0][i] == 0.f);
    for (float v : idle.y[0]) REQUIRE(std::abs(v) < 1e-3);
    s.a = [](uint32_t, size_t i) { return i < 24000 ? 0.f : float(.5 * std::sin(kTau * 220. * i / 48000.)); };
    const auto wake = render(s);
    REQUIRE(rms(wake.y[0], 30000, 9600) > .1);
}

// Hostile input and audio-rate modulation: finite and bounded.
void test_extremes() {
    for (int m = 0; m < fold::kModes; ++m) {
        Run s;
        s.voices = 2;
        s.base = with(m, 1., 1.);
        s.base[P_OUTPUT] = 12.f;
        s.frames = 12000;
        s.a = [](uint32_t c, size_t i) {
            if (i == 500) return std::numeric_limits<float>::quiet_NaN();
            if (i == 501) return std::numeric_limits<float>::infinity();
            if (i > 3000 && i < 3100) return c ? 1e30f : -1e30f;
            return float(3. * std::sin(i * .37 + c));
        };
        s.fold_row = [](uint32_t, size_t i) { return i & 1 ? 0.f : 1.f; };
        s.sym_row = [](uint32_t, size_t i) { return i & 2 ? -1.f : 1.f; };
        s.change = [](size_t at, Params &p) { p[P_MODE] = float(at % 7); };
        const auto o = render(s);
        for (const auto &v : o.y) for (float x : v) REQUIRE(std::isfinite(x) && std::abs(x) < 10.f);
    }
}
} // namespace

// State carries the running DSP state (core2's rule, and its checker's test): save, continue, load into the
// same or a fresh instance, and the next samples match exactly, even in the middle of a mode crossfade.
// A damaged state is refused and changes nothing; the first format (version only) loads as "start fresh".
using StateBytes = std::vector<uint8_t>;
StateBytes save(const Inst &i) {
    StateBytes b;
    ws2_writer w{sizeof(w), &b, [](void *ctx, const void *p, uint32_t n) -> int {
        auto &v = *static_cast<StateBytes *>(ctx);
        v.insert(v.end(), static_cast<const uint8_t *>(p), static_cast<const uint8_t *>(p) + n);
        return WS2_OK;
    }};
    REQUIRE(i.d->save_state(i.state, &w) == WS2_OK);
    return b;
}
int load(Inst &i, const StateBytes &b) {
    struct Cursor { const StateBytes *b; size_t at; } c{&b, 0};
    ws2_reader r{sizeof(r), &c, [](void *ctx, void *p, uint32_t n) -> int {
        auto &k = *static_cast<Cursor *>(ctx);
        if (k.at + n > k.b->size()) return WS2_INVALID;
        std::memcpy(p, k.b->data() + k.at, n);
        k.at += n;
        return WS2_OK;
    }, uint32_t(b.size())};
    return i.d->load_state(i.state, &r);
}
void test_state() {
    Run first;
    first.voices = 3;
    first.base = with(fold::CELLS, .6, .25, .8);
    first.a = [](uint32_t c, size_t i) { return float(.7 * std::sin(kTau * (110. + 70. * c) * i / 48000.)); };
    first.b = sine(330., 48000., .3);
    first.frames = 4800;
    first.change = [](size_t at, Params &p) { if (at >= 4736) p[P_MODE] = float(fold::SERGE); }; // fade under way
    Run next = first;
    next.base[P_MODE] = float(fold::SERGE);
    next.change = nullptr;
    Inst a(48000.);
    a.run(first);
    const StateBytes saved = save(a);
    REQUIRE(saved.size() > 4 * 3 * 64 * 3);
    const auto c = a.run(next);
    REQUIRE(load(a, saved) == WS2_OK);
    const auto e = a.run(next);
    Inst fresh(48000.);
    REQUIRE(load(fresh, saved) == WS2_OK);
    const auto f = fresh.run(next);
    for (uint32_t v = 0; v < next.voices; ++v)
        for (size_t i = 0; i < next.frames; ++i) REQUIRE(e.y[v][i] == c.y[v][i] && f.y[v][i] == c.y[v][i]);
    // Damaged: cut short, a NaN in the voice data, another rate, an unknown version. Each is refused and the
    // instance renders as if nothing had been loaded.
    StateBytes cut(saved.begin(), saved.end() - 5), nan = saved, version = saved;
    const float q = std::numeric_limits<float>::quiet_NaN();
    std::memcpy(nan.data() + 32, &q, 4);
    version[0] = 9;
    for (const StateBytes *bad : {&cut, &nan, &version}) {
        Inst x(48000.), y(48000.);
        x.run(first);
        y.run(first);
        REQUIRE(load(x, *bad) != WS2_OK);
        const auto rx = x.run(next), ry = y.run(next);
        for (size_t i = 0; i < next.frames; ++i) REQUIRE(rx.y[2][i] == ry.y[2][i]);
    }
    {
        Inst other(44100.);
        REQUIRE(load(other, saved) != WS2_OK);
    }
    StateBytes v1(4, 0);
    v1[0] = 1;
    Inst old(48000.);
    REQUIRE(load(old, v1) == WS2_OK);
    // A fresh instance saves no lanes: just version, rate and a zero count (16 bytes).
    Inst idle(48000.);
    REQUIRE(save(idle).size() == 4 + 8 + 4 && load(idle, save(idle)) == WS2_OK);
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    test_descriptor();
    test_level_bounds();
    test_state_and_memory();
    test_returning_voices();
    test_state();
    test_voices_inputs_blocks();
    test_sleep();
    test_extremes();
    std::puts("wavefolder: ok");
}

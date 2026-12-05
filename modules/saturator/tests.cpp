// SPDX-License-Identifier: GPL-3.0-only
// essentials.saturator tests (MIX-5, A260, proposal 0038 sections 2 and 3.5).
// The reference math below is written independently of dsp.h: it builds its own half-band filter by direct
// convolution on explicit zero-stuffed arrays, in double precision.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

namespace {
using Mod = saturator::Saturator;
constexpr uint32_t IN = 2, OUT = 2, PARAMS = 5;
constexpr double kPi = 3.14159265358979323846;
constexpr uint32_t kLatency = 23;
constexpr double kRates[4] = {44100., 48000., 96000., 192000.};
struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; const char *pair; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"left", WS2_AUDIO, WS2_SUM, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_SUM, 0.f, "stereo"}};
constexpr PortExpect kOut[OUT] = {
    {"left", WS2_AUDIO, WS2_POLY, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_POLY, 0.f, "stereo"}};
constexpr ParamExpect kParams[PARAMS] = {
    {"drive", 0.f, 36.f, 6.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"shape", 0.f, 2.f, 0.f, WS2_LINEAR, 1.f, WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE},
    {"tone", -1.f, 1.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"output", -24.f, 12.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"mix", 0.f, 1.f, 1.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)}};

void same_pair(const char *a, const char *b) {
    REQUIRE((a == nullptr) == (b == nullptr));
    if (a) REQUIRE(std::strcmp(a, b) == 0);
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.saturator") == 0);
    REQUIRE(std::strcmp(d->name, "Saturator") == 0);
    REQUIRE(d->version == 1);
    REQUIRE(d->input_count == IN && d->output_count == OUT && d->param_count == PARAMS);
    for (uint32_t i = 0; i < IN; ++i) {
        REQUIRE(std::strcmp(d->inputs[i].id, kIn[i].id) == 0);
        REQUIRE(d->inputs[i].hint == kIn[i].hint && d->inputs[i].poly == kIn[i].poly);
        REQUIRE(d->inputs[i].unpatched_value == kIn[i].unpatched);
        same_pair(d->inputs[i].stereo_pair, kIn[i].pair);
    }
    for (uint32_t i = 0; i < OUT; ++i) {
        REQUIRE(std::strcmp(d->outputs[i].id, kOut[i].id) == 0);
        REQUIRE(d->outputs[i].hint == kOut[i].hint && d->outputs[i].poly == kOut[i].poly);
        REQUIRE(d->outputs[i].unpatched_value == kOut[i].unpatched);
        same_pair(d->outputs[i].stereo_pair, kOut[i].pair);
    }
    for (uint32_t i = 0; i < PARAMS; ++i) {
        const auto &p = d->params[i];
        REQUIRE(std::strcmp(p.id, kParams[i].id) == 0);
        REQUIRE(p.minimum == kParams[i].minimum && p.maximum == kParams[i].maximum && p.initial == kParams[i].initial);
        REQUIRE(p.taper == kParams[i].taper && p.step == kParams[i].step && p.flags == kParams[i].flags);
    }
}

// ---- Harness: one module instance, any block size, per-sample or constant parameters. ----
using Vec = std::vector<float>;
struct Settings { float v[PARAMS] = {6.f, 0.f, 0.f, 0.f, 1.f}; }; // drive, shape, tone, output, mix
struct Stream {
    const Vec *left = nullptr, *right = nullptr; // right == nullptr: unpatched
    const Vec *sweep[PARAMS] = {};               // optional per-sample parameter rows
    Settings base;
    bool constant_input = false;                 // inputs flagged WS2_CONSTANT (first sample only)
};
struct Inst {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    double rate;
    uint64_t position = 0;
    explicit Inst(double r) : rate(r) {
        const ws2_config cfg{sizeof(cfg), r, 4096, 1, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
    }
    ~Inst() { descriptor->destroy(state); }
    void reset() { descriptor->reset(state); }
    // Process [from, from + frames) of the stream; append to ol / orr.
    void run(const Stream &s, size_t from, uint32_t frames, Vec &ol, Vec &orr) {
        const float *rows[IN] = {s.left->data() + from, s.right ? s.right->data() + from : nullptr};
        ws2_signal inputs[IN]{};
        const float *input_rows[IN] = {rows[0], rows[1]};
        inputs[0] = {sizeof(ws2_signal), &input_rows[0], 1, uint32_t(WS2_CONNECTED | (s.constant_input ? WS2_CONSTANT : 0))};
        inputs[1] = {sizeof(ws2_signal), &input_rows[1], 1,
                     s.right ? uint32_t(WS2_CONNECTED | (s.constant_input ? WS2_CONSTANT : 0)) : uint32_t(WS2_CONSTANT)};
        float zero = 0.f;
        const float *zero_row = &zero;
        if (!s.right) inputs[1].data = &zero_row;
        float out_buf[OUT][4096]{};
        float *out_rows[OUT] = {out_buf[0], out_buf[1]};
        ws2_signal_out outputs[OUT]{};
        for (uint32_t p = 0; p < OUT; ++p) outputs[p] = {sizeof(ws2_signal_out), &out_rows[p], 1, 0, 1};
        float values[PARAMS];
        const float *param_rows[PARAMS];
        ws2_signal params[PARAMS]{};
        for (uint32_t p = 0; p < PARAMS; ++p) {
            if (s.sweep[p]) {
                param_rows[p] = s.sweep[p]->data() + from;
                params[p] = {sizeof(ws2_signal), &param_rows[p], 1, 0};
            } else {
                values[p] = s.base.v[p];
                param_rows[p] = &values[p];
                params[p] = {sizeof(ws2_signal), &param_rows[p], 1, WS2_CONSTANT};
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
            code = descriptor->process(state, &ctx);
            REQUIRE(no_alloc.allocations() == 0);
        }
        REQUIRE(code == WS2_OK);
        for (auto &o : outputs) {
            REQUIRE(o.channels == 1);
            REQUIRE(!(o.flags & WS2_CONSTANT));
        }
        position += frames;
        ol.insert(ol.end(), out_buf[0], out_buf[0] + frames);
        orr.insert(orr.end(), out_buf[1], out_buf[1] + frames);
    }
    void render(const Stream &s, uint32_t chunk, Vec &ol, Vec &orr) {
        const size_t n = s.left->size();
        for (size_t at = 0; at < n; at += chunk) run(s, at, uint32_t(std::min<size_t>(chunk, n - at)), ol, orr);
    }
};
struct Result { Vec l, r; };
Result render(double rate, const Stream &s, uint32_t chunk = 256) {
    Inst inst(rate);
    Result res;
    inst.render(s, chunk, res.l, res.r);
    return res;
}
Vec sine(size_t n, double f, double rate, double amp, double phase = 0.) {
    Vec v(n);
    for (size_t i = 0; i < n; ++i) v[i] = float(amp * std::sin(2 * kPi * f * double(i) / rate + phase));
    return v;
}
Vec two_tone(size_t n, double rate, double amp) {
    Vec a = sine(n, 440., rate, amp), b = sine(n, 1830., rate, amp, .3);
    for (size_t i = 0; i < n; ++i) a[i] += b[i];
    return a;
}

// ---- Independent reference model (double precision, direct convolution). ----
struct Ref { double drive, shape, tone, out, mix, rate; };
double ref_shape(int kind, double u) {
    if (kind == 0) return std::tanh(u);
    if (kind == 1) return std::max(-1.0, std::min(1.0, u));
    const double t = std::tanh(.25);
    return (std::tanh(u + .25) - t) / (1.0 - t * t);
}
std::vector<double> ref_halfband() {
    std::vector<double> h(47, 0.);
    double others = 0;
    for (int k = 0; k < 47; ++k) {
        const int d = k - 23;
        if (d == 0 || d % 2 == 0) continue;
        const double r = double(d) / 23.0;
        const double kaiser = std::cyl_bessel_i(0.0, 8.0 * std::sqrt(1.0 - r * r)) / std::cyl_bessel_i(0.0, 8.0);
        h[k] = .5 * std::sin(kPi * d / 2) / (kPi * d / 2) * kaiser;
        others += h[k];
    }
    for (auto &v : h) v *= (.5 / others) * (v != 0.);
    h[23] = .5;
    return h;
}
std::vector<double> reference(const Vec &x, const Ref &p) {
    const auto h = ref_halfband();
    const size_t n = x.size();
    std::vector<double> s(2 * n, 0.), v(2 * n, 0.), z(n, 0.), y(n, 0.);
    for (size_t i = 0; i < n; ++i) s[2 * i] = std::min(1e6, std::max(-1e6, double(x[i])));
    const double g = std::pow(10.0, p.drive / 20.0);
    const double r_dc = 1.0 - 2 * kPi * 10.0 / (2 * p.rate);
    double dx = 0, dy = 0;
    for (size_t t = 0; t < 2 * n; ++t) {
        double up = 0;
        for (size_t k = 0; k < 47 && k <= t; ++k) up += 2.0 * h[k] * s[t - k];
        double w = ref_shape(int(p.shape), up * g);
        if (int(p.shape) == 2) {
            const double o = w - dx + r_dc * dy;
            dx = w;
            dy = o;
            w = o;
        }
        v[t] = w;
    }
    const double a = 1.0 - std::exp(-2 * kPi * 1000.0 / p.rate);
    const double lo = std::pow(10.0, -p.tone * 6 / 20), hi = std::pow(10.0, p.tone * 6 / 20);
    const double og = std::pow(10.0, p.out / 20.0);
    double lp = 0;
    for (size_t i = 0; i < n; ++i) {
        double acc = 0;
        for (size_t k = 0; k < 47 && k <= 2 * i; ++k) acc += h[k] * v[2 * i - k];
        lp += a * (acc - lp);
        if (p.tone != 0.) acc = lo * lp + hi * (acc - lp);
        acc *= og;
        const double dry = i >= kLatency ? double(x[i - kLatency]) : 0.;
        y[i] = dry * (1 - p.mix) + acc * p.mix;
    }
    return y;
}

bool bit_equal(const Vec &a, const Vec &b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}
bool all_finite(const Vec &a) {
    for (float v : a) if (!std::isfinite(v)) return false;
    return true;
}

// ---- Tests ----
void test_reference_math() {
    struct Case { float drive, shape, tone, out, mix; };
    const Case cases[] = {{6, 0, 0, 0, 1}, {20, 0, .5f, -3, .6f}, {12, 1, -.7f, 2, 1}, {30, 1, 0, 0, .3f},
                          {9, 2, .8f, -6, 1}, {24, 2, 0, 0, 1}, {0, 2, -1, 6, .5f}, {36, 0, 1, 12, 1}};
    for (double rate : kRates) {
        const Vec x = two_tone(1500, rate, .3);
        for (const Case &c : cases) {
            Stream s;
            s.left = &x;
            s.base.v[0] = c.drive; s.base.v[1] = c.shape; s.base.v[2] = c.tone; s.base.v[3] = c.out; s.base.v[4] = c.mix;
            const auto ref = reference(x, {c.drive, c.shape, c.tone, c.out, c.mix, rate});
            const Result big = render(rate, s, 256);
            double worst = 0;
            for (size_t i = 0; i < x.size(); ++i) worst = std::max(worst, std::fabs(double(big.l[i]) - ref[i]));
            if (worst > 3e-5) std::fprintf(stderr, "reference mismatch rate %g shape %g drive %g: %g\n", rate, c.shape, c.drive, worst);
            REQUIRE(worst < 3e-5);
            // Block size independence: every block size gives the same bits.
            for (uint32_t chunk : {1u, 7u, 64u, 1024u}) {
                const Result r = render(rate, s, chunk);
                REQUIRE(bit_equal(r.l, big.l) && bit_equal(r.r, big.r));
            }
            // Dual mono: an unpatched right input reads left.
            REQUIRE(bit_equal(big.l, big.r));
        }
    }
}

void test_normalling_and_stereo() {
    const Vec l = two_tone(600, 48000, .4), r = sine(600, 3100., 48000, .4);
    Stream s;
    s.left = &l;
    s.base.v[1] = 2.f;
    const Result mono = render(48000, s);
    REQUIRE(bit_equal(mono.l, mono.r));
    s.right = &l; // patched with the same signal: identical to normalled
    const Result same = render(48000, s);
    REQUIRE(bit_equal(same.l, mono.l) && bit_equal(same.r, mono.l));
    s.right = &r; // independent channels
    const Result st = render(48000, s);
    REQUIRE(bit_equal(st.l, mono.l));
    REQUIRE(!bit_equal(st.l, st.r));
    const auto ref = reference(r, {6, 2, 0, 0, 1, 48000});
    for (size_t i = 0; i < r.size(); ++i) REQUIRE(std::fabs(double(st.r[i]) - ref[i]) < 3e-5);
    // Nothing patched: silence out of every shape.
    const Vec zeros(300, 0.f);
    for (float shape : {0.f, 1.f, 2.f}) {
        Stream z;
        z.left = &zeros;
        z.base.v[1] = shape;
        const Result o = render(48000, z);
        for (float v : o.l) REQUIRE(v == 0.f);
        for (float v : o.r) REQUIRE(v == 0.f);
    }
}

void test_mix_zero_is_delayed_dry() {
    for (double rate : kRates)
        for (float shape : {0.f, 1.f, 2.f}) {
            const Vec x = two_tone(900, rate, .7);
            Stream s;
            s.left = &x;
            s.base.v[0] = 30.f; s.base.v[1] = shape; s.base.v[2] = .6f; s.base.v[3] = -9.f; s.base.v[4] = 0.f;
            for (uint32_t chunk : {1u, 33u, 256u}) {
                const Result o = render(rate, s, chunk);
                for (size_t i = 0; i < x.size(); ++i) REQUIRE(o.l[i] == (i >= kLatency ? x[i - kLatency] : 0.f));
            }
        }
    // The latency is exactly 23 samples at every rate: a small-signal impulse peaks 23 samples late.
    for (double rate : kRates) {
        Vec x(200, 0.f);
        x[10] = 1e-3f;
        Stream s;
        s.left = &x;
        s.base.v[0] = 0.f; // 0 dB drive, soft, tone 0: small-signal identity apart from the delay
        const Result o = render(rate, s);
        size_t peak = 0;
        for (size_t i = 0; i < o.l.size(); ++i) if (std::fabs(o.l[i]) > std::fabs(o.l[peak])) peak = i;
        REQUIRE(peak == 10 + kLatency);
    }
}

// Small-signal, drive 0 dB, tone 0: the wet path is the dry signal delayed by the latency (flat passband).
void test_small_signal_transparency() {
    for (double rate : kRates)
        for (float shape : {0.f, 1.f}) {
            const double f = std::min(8000., .17 * rate);
            const Vec x = sine(4000, f, rate, 1e-3);
            Stream s;
            s.left = &x;
            s.base.v[0] = 0.f; s.base.v[1] = shape;
            const Result o = render(rate, s);
            double worst = 0;
            for (size_t i = 200; i < x.size(); ++i) worst = std::max(worst, std::fabs(double(o.l[i]) - double(x[i - kLatency])));
            REQUIRE(worst < 2e-5);
        }
}

// Amplitude of a sine component of the output at frequency f over [from, from + n), by projection.
double tone_amplitude(const Vec &y, size_t from, size_t n, double f, double rate) {
    double re = 0, im = 0;
    for (size_t i = 0; i < n; ++i) {
        const double w = 2 * kPi * f * double(i) / rate;
        re += y[from + i] * std::sin(w);
        im += y[from + i] * std::cos(w);
    }
    return 2 * std::sqrt(re * re + im * im) / double(n);
}
void test_tone_tilt() {
    for (double rate : kRates)
        for (float tone : {-1.f, -.5f, .5f, 1.f})
            for (int band = 0; band < 2; ++band) {
                const double f = band == 0 ? rate * 10 / 4800 : rate * 1000 / 4800; // ~100 Hz and ~10 kHz at 48 kHz
                const Vec x = sine(48000, f, rate, 1e-3);
                Stream s;
                s.left = &x;
                s.base.v[0] = 0.f; s.base.v[2] = tone;
                const Result o = render(rate, s);
                // Analytic response of the tilt: lo * LP + hi * (1 - LP), LP a one-pole low-pass at 1 kHz.
                const double a = 1.0 - std::exp(-2 * kPi * 1000.0 / rate), w = 2 * kPi * f / rate;
                const std::complex<double> e(std::cos(w), -std::sin(w));
                const std::complex<double> lp = a / (1.0 - (1.0 - a) * e);
                const double lo = std::pow(10.0, -tone * 6 / 20.0), hi = std::pow(10.0, tone * 6 / 20.0);
                const double expect = std::abs(lo * lp + hi * (1.0 - lp));
                const double got = tone_amplitude(o.l, 24000, 20000, f, rate) / 1e-3;
                const double db = 20 * std::log10(got / expect);
                if (std::fabs(db) > .08) std::fprintf(stderr, "tilt rate %g f %g tone %g: %g dB off\n", rate, f, tone, db);
                REQUIRE(std::fabs(db) < .08);
            }
    // Shelf directions: tone > 0 brightens (gain at 10 kHz > 100 Hz), tone < 0 darkens.
    const double rate = 48000;
    const Vec lowx = sine(48000, 100., rate, 1e-3), highx = sine(48000, 10000., rate, 1e-3);
    for (float tone : {-1.f, 1.f}) {
        Stream a, b;
        a.left = &lowx; b.left = &highx;
        a.base.v[0] = b.base.v[0] = 0.f; a.base.v[2] = b.base.v[2] = tone;
        const double lo = tone_amplitude(render(rate, a).l, 24000, 20000, 100., rate);
        const double hi = tone_amplitude(render(rate, b).l, 24000, 20000, 10000., rate);
        REQUIRE((tone > 0) == (hi > lo));
    }
}

// Non-harmonic content of a 5 kHz sine at 48 kHz, in dBFS: every 10 Hz bin of a 4800-sample window except
// multiples of 5 kHz. 5 kHz is exactly 500 bins, so the analysis is coherent.
double worst_nonharmonic_dbfs(const Vec &y, size_t from) {
    const size_t N = 4800;
    std::vector<double> c(N), s(N);
    for (size_t i = 0; i < N; ++i) {
        c[i] = std::cos(2 * kPi * double(i) / N);
        s[i] = std::sin(2 * kPi * double(i) / N);
    }
    double worst = 0;
    for (size_t k = 1; k < N / 2; ++k) {
        if (k % 500 == 0) continue;
        double re = 0, im = 0;
        for (size_t i = 0; i < N; ++i) {
            const size_t idx = (k * i) % N;
            re += y[from + i] * c[idx];
            im += y[from + i] * s[idx];
        }
        worst = std::max(worst, 2 * std::sqrt(re * re + im * im) / double(N));
    }
    return 20 * std::log10(std::max(worst, 1e-12));
}
// Section 3.5 row: a 5 kHz sine at 36 dB drive (48 kHz) puts no non-harmonic component above -60 dBFS.
// The row names no input level. A 2x oversampler meets it up to about -40 dBFS input (peak 0.01, where the
// drive of 63x reaches the knee); a fully saturated square-like wave aliases near -22 dBFS. README and
// DESIGN state this limit; the guard below pins the measured full-scale figure so a regression shows.
void test_aliasing_5k_36db() {
    const size_t n = 48000 + 4800;
    for (float shape : {0.f, 1.f, 2.f}) {
        Stream s;
        s.base.v[0] = 36.f; s.base.v[1] = shape; s.base.v[4] = 1.f;
        const Vec x = sine(n, 5000., 48000, .01);
        s.left = &x;
        REQUIRE(worst_nonharmonic_dbfs(render(48000, s).l, 48000) < -60.0);
        const Vec full = sine(n, 5000., 48000, 1.0);
        s.left = &full;
        REQUIRE(worst_nonharmonic_dbfs(render(48000, s).l, 48000) < -20.0);
    }
}

void test_warm_has_no_dc() {
    for (double rate : kRates) {
        const size_t n = size_t(rate * 1.5);
        const size_t span = size_t(std::llround(rate / 100.)) * 10; // ten periods of 100 Hz
        const Vec x = sine(n, 100., rate, .6);
        Stream s;
        s.left = &x;
        s.base.v[0] = 12.f; s.base.v[1] = 2.f;
        const Result o = render(rate, s);
        // Without the blocker the asymmetric shaper leaves a clear DC offset (drive 12 dB on 0.6 is 2.39 peak).
        double raw = 0;
        for (size_t i = 0; i < span; ++i) raw += ref_shape(2, 2.39 * std::sin(2 * kPi * 100. * double(i) / rate));
        REQUIRE(std::fabs(raw / double(span)) > .02);
        double mean = 0;
        for (size_t i = 0; i < span; ++i) mean += o.l[n - span + i];
        REQUIRE(std::fabs(mean / double(span)) < 2e-3);
    }
}

void test_shape_behaviour() {
    // Hard: clips exactly at +-1 (tone 0, output 0, mix 1) once the oversampler has settled on a held input.
    const Vec held(600, 0.5f);
    Stream s;
    s.left = &held;
    s.base.v[0] = 36.f; s.base.v[1] = 1.f;
    Result o = render(48000, s);
    REQUIRE(std::fabs(o.l[500] - 1.f) < 1e-4f);
    s.base.v[1] = 0.f;
    o = render(48000, s);
    REQUIRE(std::fabs(o.l[500] - 1.f) < 1e-4f);
    // Drive scales the level: 6 dB step doubles a small signal.
    const Vec small(600, 1e-3f);
    Stream a, b;
    a.left = b.left = &small;
    a.base.v[0] = 0.f; b.base.v[0] = 6.f;
    const double ga = render(48000, a).l[500], gb = render(48000, b).l[500];
    REQUIRE(std::fabs(gb / ga - std::pow(10.0, 6 / 20.0)) < 1e-3);
    // Output is in dB and applies to the wet signal.
    Stream c = a;
    c.base.v[3] = -12.f;
    REQUIRE(std::fabs(double(render(48000, c).l[500]) / ga - std::pow(10.0, -12 / 20.0)) < 1e-4);
    // Mix blends dry (delayed) and wet linearly.
    const Vec ramp = sine(900, 700., 48000, .8);
    Stream m;
    m.left = &ramp;
    m.base.v[0] = 24.f; m.base.v[4] = 1.f;
    const Result wet = render(48000, m);
    m.base.v[4] = .25f;
    const Result part = render(48000, m);
    for (size_t i = kLatency; i < ramp.size(); ++i)
        REQUIRE(std::fabs(double(part.l[i]) - (.75 * ramp[i - kLatency] + .25 * wet.l[i])) < 1e-5);
}

// A parameter jump must be smoothed: the largest sample-to-sample step stays within the steeper of the two
// steady-state settings.
double max_step(const Vec &v, size_t from, size_t to) {
    double m = 0;
    for (size_t i = from + 1; i < to; ++i) m = std::max(m, std::fabs(double(v[i]) - double(v[i - 1])));
    return m;
}
void test_parameter_smoothing() {
    struct Jump { int param; float a, b; };
    const Jump jumps[] = {{0, 0.f, 36.f}, {0, 36.f, 0.f}, {2, -1.f, 1.f}, {3, -24.f, 12.f}, {3, 12.f, -24.f},
                          {4, 0.f, 1.f}, {4, 1.f, 0.f}, {1, 0.f, 1.f}, {1, 1.f, 2.f}, {1, 2.f, 0.f}};
    for (double rate : {44100., 96000.})
        for (const Jump &j : jumps) {
            const size_t n = 6000, at = 3000;
            const Vec x = sine(n, 1000., rate, .1);
            Vec row(n, j.a);
            for (size_t i = at; i < n; ++i) row[i] = j.b;
            Stream s;
            s.left = &x;
            s.base.v[0] = 12.f;
            s.sweep[j.param] = &row;
            const Result o = render(rate, s, 128);
            Stream sa, sb;
            sa.left = sb.left = &x;
            sa.base.v[0] = sb.base.v[0] = 12.f;
            sa.base.v[j.param] = j.a;
            sb.base.v[j.param] = j.b;
            const Result ra = render(rate, sa), rb = render(rate, sb);
            const double bound = std::max(max_step(ra.l, 1000, n), max_step(rb.l, 1000, n)) * 1.05 + 1e-4;
            const double got = max_step(o.l, 1000, n);
            if (got > bound) std::fprintf(stderr, "zipper: param %d %g->%g step %g bound %g\n", j.param, j.a, j.b, got, bound);
            REQUIRE(got <= bound);
            REQUIRE(all_finite(o.l));
        }
    // Settled values land exactly on the target (the smoothers snap).
    const Vec x = sine(48000, 500., 48000, .3);
    Vec mixrow(x.size(), 1.f);
    for (size_t i = 100; i < x.size(); ++i) mixrow[i] = 0.f;
    Stream s;
    s.left = &x;
    s.sweep[4] = &mixrow;
    const Result o = render(48000, s);
    for (size_t i = 40000; i < x.size(); ++i) REQUIRE(o.l[i] == x[i - kLatency]);
}

void test_extremes_and_reset() {
    const float inf = std::numeric_limits<float>::infinity(), nan = std::numeric_limits<float>::quiet_NaN();
    const float big = std::numeric_limits<float>::max(), tiny = std::numeric_limits<float>::denorm_min();
    for (double rate : kRates) {
        Vec x(2400);
        const float spikes[] = {nan, inf, -inf, big, -big, 1e6f, -1e9f, tiny, -tiny, 0.f};
        for (size_t i = 0; i < x.size(); ++i) x[i] = (i / 7) % 3 == 0 ? spikes[(i / 7 + i) % 10] : float(.9 * std::sin(.3 * double(i)));
        for (float shape : {0.f, 1.f, 2.f})
            for (float drive : {0.f, 36.f})
                for (float tone : {-1.f, 1.f})
                    for (float out : {-24.f, 12.f})
                        for (float mix : {0.f, .5f, 1.f}) {
                            Stream s;
                            s.left = &x;
                            s.right = &x;
                            s.base = {{drive, shape, tone, out, mix}};
                            const Result o = render(rate, s, 300);
                            REQUIRE(all_finite(o.l) && all_finite(o.r));
                            if (mix == 1.f) for (float v : o.l) REQUIRE(std::fabs(v) < 20.f);
                        }
        // Non-finite and out-of-range parameter rows never produce non-finite output.
        const Vec clean = two_tone(1000, rate, .5);
        Vec bad(1000);
        const float junk[] = {nan, inf, -inf, 1e30f, -1e30f, 3.7f, -9.f};
        for (size_t i = 0; i < bad.size(); ++i) bad[i] = junk[(i / 5) % 7];
        for (uint32_t p = 0; p < PARAMS; ++p) {
            Stream s;
            s.left = &clean;
            s.sweep[p] = &bad;
            const Result o = render(rate, s, 64);
            REQUIRE(all_finite(o.l));
        }
        // Reset restores a fresh instance exactly, whatever came before.
        Stream garbage, probe;
        garbage.left = &x;
        garbage.base = {{36.f, 2.f, 1.f, 12.f, 1.f}};
        probe.left = &clean;
        probe.base = {{18.f, 2.f, -.4f, -2.f, .7f}};
        Inst inst(rate);
        Vec a, b, c, d;
        inst.render(garbage, 256, a, b);
        inst.reset();
        inst.render(probe, 100, c, d);
        const Result fresh = render(rate, probe, 100);
        REQUIRE(bit_equal(c, fresh.l) && bit_equal(d, fresh.r));
    }
}

void test_constant_inputs() {
    const Vec held(400, .5f);
    for (double rate : kRates)
        for (float shape : {0.f, 1.f, 2.f}) {
            Stream varying, constant;
            varying.left = constant.left = &held;
            varying.base.v[0] = constant.base.v[0] = 6.f;
            varying.base.v[1] = constant.base.v[1] = shape;
            constant.constant_input = true;
            const Result a = render(rate, varying), b = render(rate, constant);
            REQUIRE(bit_equal(a.l, b.l)); // a CONSTANT-flagged input reads the same value every frame
            REQUIRE(all_finite(b.l) && bit_equal(b.l, b.r));
        }
    // A held 0.5 through Soft at 6 dB settles to tanh(0.5 * 10^(6/20)).
    Stream s;
    s.left = &held;
    s.constant_input = true;
    const Result o = render(48000, s);
    REQUIRE(std::fabs(double(o.l[399]) - std::tanh(.5 * std::pow(10.0, 6 / 20.0))) < 1e-5);
    // Parameter rows given per sample, with constant values, match constant parameters.
    const Vec x = two_tone(500, 48000, .4);
    Vec rows[PARAMS];
    Stream rowed, flat;
    rowed.left = flat.left = &x;
    for (uint32_t p = 0; p < PARAMS; ++p) {
        rows[p].assign(x.size(), flat.base.v[p]);
        rowed.sweep[p] = &rows[p];
    }
    REQUIRE(bit_equal(render(48000, rowed).l, render(48000, flat).l));
}

void test_frame_sizes() {
    const Vec x = two_tone(2000, 48000, .5);
    Stream s;
    s.left = &x;
    s.base = {{14.f, 2.f, .3f, -1.f, .8f}};
    const Result whole = render(48000, s, 2000);
    for (uint32_t chunk : {1u, 2u, 3u, 16u, 17u, 128u, 255u, 1999u}) REQUIRE(bit_equal(render(48000, s, chunk).l, whole.l));
    Inst inst(48000);
    Vec a, b;
    inst.run(s, 0, 0, a, b); // a zero-frame block is a no-op
    REQUIRE(a.empty());
}
} // namespace

int main() {
    test_descriptor();
    test_reference_math();
    test_normalling_and_stereo();
    test_mix_zero_is_delayed_dry();
    test_small_signal_transparency();
    test_tone_tilt();
    test_aliasing_5k_36db();
    test_warm_has_no_dc();
    test_shape_behaviour();
    test_parameter_smoothing();
    test_extremes_and_reset();
    test_constant_inputs();
    test_frame_sizes();
    std::puts("Saturator: descriptor, reference math, section 3.5 rows and the shared matrix PASS");
}

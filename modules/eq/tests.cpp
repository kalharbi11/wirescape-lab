// SPDX-License-Identifier: GPL-3.0-only
// EQ tests (MIX-1, A260, proposal 0038 section 3.1 and section 2). The reference math here is written
// independently of dsp.h: it evaluates the analog prototypes through a bilinear map in long double.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <algorithm>
#include <complex>
#include <limits>
#include <vector>

namespace {
using Mod = eq::Eq;
using eq::LOW_FREQ; using eq::LOW_GAIN; using eq::MID_FREQ; using eq::MID_GAIN; using eq::MID_Q;
using eq::HIGH_FREQ; using eq::HIGH_GAIN; using eq::OUTPUT;
constexpr uint32_t kFrames = 256, IN = 2, OUT = 2, PARAMS = 8;
struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; const char *pair; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"left", WS2_AUDIO, WS2_SUM, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_SUM, 0.f, "stereo"}};
constexpr PortExpect kOut[OUT] = {
    {"left", WS2_AUDIO, WS2_POLY, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_POLY, 0.f, "stereo"}};
constexpr ParamExpect kParams[PARAMS] = {
    {"low_freq", 20.f, 1000.f, 100.f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"low_gain", -18.f, 18.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"mid_freq", 100.f, 10000.f, 1000.f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"mid_gain", -18.f, 18.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"mid_q", 0.3f, 8.f, 0.7f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"high_freq", 1000.f, 20000.f, 8000.f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"high_gain", -18.f, 18.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"output", -24.f, 24.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)}};

void same_pair(const char *a, const char *b) {
    REQUIRE((a == nullptr) == (b == nullptr));
    if (a) REQUIRE(std::strcmp(a, b) == 0);
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.eq") == 0);
    REQUIRE(std::strcmp(d->name, "EQ") == 0);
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

constexpr double kPi = 3.14159265358979323846;
constexpr double kRates[4] = {44100., 48000., 96000., 192000.};

struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    struct Data {
        float input[IN][kFrames]{};
        float output[OUT][kFrames]{};
        float param_rows[PARAMS][kFrames]{};
    };
    std::unique_ptr<Data> data = std::make_unique<Data>();
    const float *input_rows[IN]{};
    float *output_rows[OUT]{};
    ws2_signal inputs[IN]{};
    ws2_signal_out outputs[OUT]{};
    float values[PARAMS]{};
    const float *param_rows[PARAMS]{};
    ws2_signal params[PARAMS]{};
    ws2_process ctx{};
    double rate;

    explicit Rig(double sample_rate = 48000.) : rate(sample_rate) {
        const ws2_config cfg{sizeof(cfg), sample_rate, kFrames, 1, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < IN; ++p) {
            input_rows[p] = data->input[p];
            inputs[p] = {sizeof(ws2_signal), &input_rows[p], 1, WS2_CONSTANT};
        }
        for (uint32_t p = 0; p < OUT; ++p) {
            output_rows[p] = data->output[p];
            outputs[p] = {sizeof(ws2_signal_out), &output_rows[p], 1, 0, 1};
        }
        for (uint32_t p = 0; p < PARAMS; ++p) {
            values[p] = Mod::params[p].initial;
            param_rows[p] = &values[p];
            params[p] = {sizeof(ws2_signal), &param_rows[p], 1, WS2_CONSTANT};
        }
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = sample_rate;
        ctx.channels = 1;
        ctx.input_count = IN;
        ctx.output_count = OUT;
        ctx.param_count = PARAMS;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
    }
    ~Rig() { descriptor->destroy(state); }
    Mod &dsp() { return *static_cast<Mod *>(state); } // Instance holds the DSP as its first member.
    void connect(uint32_t port) { inputs[port].flags = WS2_CONNECTED; }
    void set(uint32_t p, float v) { values[p] = v; }
    void run(uint32_t frames) {
        ctx.frames = frames;
        int code = WS2_INVALID;
        {
            allocation_watch::Scope no_alloc;
            code = descriptor->process(state, &ctx);
            REQUIRE(no_alloc.allocations() == 0);
        }
        REQUIRE(code == WS2_OK);
        for (auto &o : outputs) REQUIRE(o.channels == 1);
        ctx.frame_position += frames;
    }
    float in(uint32_t port, uint32_t frame) const { return data->input[port][frame]; }
    float out(uint32_t port, uint32_t frame) const { return data->output[port][frame]; }

    // Stream `total` samples of gen(n) through left (right unpatched unless gen_r is given), in blocks of
    // `block`. sink(n, outL, outR) sees every output sample.
    template <class G, class S> void stream(uint64_t total, uint32_t block, G gen, S sink) {
        connect(0);
        for (uint64_t n = 0; n < total;) {
            const uint32_t m = uint32_t(std::min<uint64_t>(block, total - n));
            for (uint32_t i = 0; i < m; ++i) data->input[0][i] = gen(n + i);
            run(m);
            for (uint32_t i = 0; i < m; ++i) sink(n + i, out(0, i), out(1, i));
            n += m;
        }
    }
};

float sine(double f, double fs, double amp, uint64_t n) { return float(amp * std::sin(2. * kPi * f * double(n) / fs)); }

// ---- Reference: analog prototypes (RBJ cookbook section "Filter Cookbook", Audio EQ) mapped with the
// bilinear transform, s/w0 -> tan(w/2)/tan(w0/2). Independent of dsp.h's digital coefficients.
struct Setting { float lf, lg, mf, mg, q, hf, hg, out; };
double reference_db(const Setting &s, double fs, double f) {
    using C = std::complex<long double>;
    const auto warp = [&](double f0) { return (long double)std::tan(kPi * f / fs) / std::tan(kPi * std::min(f0, .45 * fs) / fs); };
    const auto db_of = [](C h) { return 20.0 * std::log10(double(std::abs(h))); };
    double total = s.out;
    if (s.lg != 0.f) {
        const long double A = std::pow(10.L, s.lg / 40.L), r2 = std::sqrt(2.L), sa = std::sqrt(A);
        const C x(0, warp(s.lf)), x2 = x * x;
        total += db_of(A * (x2 + (sa / (1 / r2)) * x + A) / (A * x2 + (sa / (1 / r2)) * x + 1.L));
    }
    if (s.mg != 0.f) {
        const long double A = std::pow(10.L, s.mg / 40.L);
        const C x(0, warp(s.mf)), x2 = x * x;
        total += db_of((x2 + x * (A / s.q) + 1.L) / (x2 + x / (A * s.q) + 1.L));
    }
    if (s.hg != 0.f) {
        const long double A = std::pow(10.L, s.hg / 40.L), r2 = std::sqrt(2.L), sa = std::sqrt(A);
        const C x(0, warp(s.hf)), x2 = x * x;
        total += db_of(A * (A * x2 + (sa * r2) * x + 1.L) / (x2 + (sa * r2) * x + A));
    }
    return total;
}
void apply(Rig &r, const Setting &s) {
    const float v[PARAMS] = {s.lf, s.lg, s.mf, s.mg, s.q, s.hf, s.hg, s.out};
    for (uint32_t p = 0; p < PARAMS; ++p) r.set(p, v[p]);
}

// Steady-state gain in dB of one sine, by projection on whole cycles.
double measure_db(double fs, const Setting &s, double f, uint32_t ch = 0) {
    Rig r(fs);
    apply(r, s);
    const uint64_t settle = uint64_t(.5 * fs);
    const uint64_t cycles = std::max<uint64_t>(4, uint64_t(std::ceil(.4 * f)));
    const uint64_t m = uint64_t(std::llround(double(cycles) * fs / f));
    double si = 0, co = 0;
    constexpr double amp = .1;
    r.stream(settle + m, kFrames, [&](uint64_t n) { return sine(f, fs, amp, n); },
             [&](uint64_t n, float l, float rr) {
                 if (n < settle) return;
                 const double y = ch == 0 ? l : rr, ph = 2. * kPi * f * double(n) / fs;
                 si += y * std::sin(ph);
                 co += y * std::cos(ph);
             });
    return 20. * std::log10(2. / double(m) * std::sqrt(si * si + co * co) / amp);
}

void test_passthrough_at_defaults() {
    for (double fs : kRates) {
        for (uint32_t block : {1u, 7u, 64u, 256u}) {
            Rig r(fs);
            r.connect(0);
            r.connect(1);
            for (uint32_t pass = 0; pass < 4; ++pass) {
                for (uint32_t p = 0; p < IN; ++p)
                    for (uint32_t i = 0; i < kFrames; ++i)
                        r.data->input[p][i] = .9f * std::sin(.05f * float(i + pass * 7) * float(p + 1)) + .01f * float(p);
                r.run(block);
                for (uint32_t i = 0; i < block; ++i) {
                    REQUIRE(r.out(0, i) == r.in(0, i));
                    REQUIRE(r.out(1, i) == r.in(1, i));
                }
            }
            // Right unpatched: reads left.
            r.inputs[1].flags = WS2_CONSTANT;
            r.run(block);
            for (uint32_t i = 0; i < block; ++i) {
                REQUIRE(r.out(0, i) == r.in(0, i));
                REQUIRE(r.out(1, i) == r.in(0, i));
            }
        }
    }
}

void test_output_gain_only() {
    for (double fs : kRates)
        for (float db : {-24.f, -6.f, 6.f, 24.f}) {
            Rig r(fs);
            r.set(OUTPUT, db);
            const double g = std::pow(10., db / 20.);
            r.stream(2000, 100, [&](uint64_t n) { return sine(997., fs, .5, n); },
                     [&](uint64_t n, float l, float rr) {
                         const double want = double(sine(997., fs, .5, n)) * g;
                         if (!(std::fabs(double(l) - want) <= 2e-6 * std::fabs(want) + 1e-12)) std::fprintf(stderr, "fs %.0f db %g n %llu l %.9g want %.9g\n", fs, db, (unsigned long long)n, l, want);
                         REQUIRE(std::fabs(double(l) - want) <= 2e-6 * std::fabs(want) + 1e-12);
                         REQUIRE(l == rr);
                     });
        }
}

void test_magnitude_response() {
    const Setting settings[3] = {
        {100.f, 12.f, 1000.f, -9.f, 2.f, 8000.f, 6.f, -3.f},
        {300.f, -15.f, 3000.f, 15.f, .5f, 4000.f, -12.f, 0.f},
        {1000.f, 18.f, 300.f, 6.f, 8.f, 16000.f, -18.f, 6.f}};
    const double freqs[9] = {40., 100., 250., 500., 1000., 2500., 5000., 10000., 16000.};
    for (double fs : kRates)
        for (const Setting &s : settings)
            for (double f : freqs) {
                const double want = reference_db(s, fs, f);
                const double got = measure_db(fs, s, f);
                if (std::fabs(got - want) > .5)
                    std::fprintf(stderr, "fs %.0f f %.0f: got %.3f want %.3f dB\n", fs, f, got, want);
                REQUIRE(std::fabs(got - want) <= .5);
                // Right channel is processed identically.
                if (f == 1000.) REQUIRE(std::fabs(measure_db(fs, s, f, 1) - got) < 1e-9);
            }
}

void test_band_landmarks() {
    // Properties from the analog prototypes, not from any formula: shelf gain far from the corner,
    // peak gain at the centre.
    for (double fs : kRates) {
        Setting s{200.f, 12.f, 1000.f, 0.f, .7f, 8000.f, 0.f, 0.f};
        REQUIRE(std::fabs(measure_db(fs, s, 20.) - 12.) < .3);
        s = {100.f, 0.f, 1000.f, 0.f, .7f, 4000.f, -9.f, 0.f};
        REQUIRE(std::fabs(measure_db(fs, s, 15000.) + 9.) < .6);
        s = {100.f, 0.f, 1000.f, 10.f, 3.f, 8000.f, 0.f, 0.f};
        REQUIRE(std::fabs(measure_db(fs, s, 1000.) - 10.) < .05);
        REQUIRE(std::fabs(measure_db(fs, s, 100.)) < .6);
    }
}

void test_constant_input() {
    // A CONSTANT-flagged input (one value) through a +12 dB low shelf settles at DC gain.
    for (double fs : kRates) {
        Rig r(fs);
        r.set(LOW_GAIN, 12.f);
        r.inputs[0].flags = WS2_CONNECTED | WS2_CONSTANT;
        r.data->input[0][0] = .25f;
        float last = 0;
        for (uint32_t b = 0; b < uint32_t(fs * .3 / kFrames); ++b) {
            r.run(kFrames);
            last = r.out(0, kFrames - 1);
        }
        REQUIRE(std::fabs(20. * std::log10(double(last) / .25) - 12.) < .01);
        REQUIRE(r.out(0, 5) == r.out(0, 5) && r.out(1, 17) == r.out(0, 17));
    }
}

void test_settled_fast_path_matches_loop() {
    // At settled defaults the DSP copies whole blocks. A twin rig whose Output parameter arrives as a
    // per-sample row (not CONSTANT) always takes the per-sample loop. Both must agree bit for bit,
    // including the history left behind when a band switches on after a bypassed stretch.
    for (double fs : kRates)
        for (uint32_t block : {1u, 7u, 64u, 256u}) {
            Rig fast(fs), slow(fs);
            slow.param_rows[OUTPUT] = slow.data->param_rows[OUTPUT];
            slow.params[OUTPUT].flags = 0;
            for (Rig *r : {&fast, &slow}) {
                r->connect(0);
                r->connect(1);
            }
            // 50 ms bypassed, 50 ms with the mid band on, then 200 ms to smooth back to exact bypass.
            const uint64_t on = uint64_t(.05 * fs), off = uint64_t(.1 * fs), total = uint64_t(.3 * fs);
            for (uint64_t n = 0; n < total; n += block) {
                const float mid = n >= on && n < off ? 9.f : 0.f;
                for (Rig *r : {&fast, &slow}) {
                    r->set(MID_GAIN, mid);
                    for (uint32_t i = 0; i < block; ++i) {
                        r->data->param_rows[OUTPUT][i] = 0.f;
                        for (uint32_t p = 0; p < IN; ++p) r->data->input[p][i] = sine(700. * (p + 1), fs, .5, n + i);
                    }
                    r->run(block);
                }
                for (uint32_t i = 0; i < block; ++i)
                    for (uint32_t p = 0; p < OUT; ++p) REQUIRE(fast.out(p, i) == slow.out(p, i));
            }
        }
}

void test_blocks_agree() {
    // Sample-wise processing: the block size cannot change a single bit.
    const Setting s{150.f, 7.f, 800.f, -5.f, 1.3f, 6000.f, 4.f, -2.f};
    for (double fs : kRates) {
        std::vector<float> ref;
        for (uint32_t block : {256u, 1u, 7u, 64u}) {
            Rig r(fs);
            apply(r, s);
            std::vector<float> got;
            r.stream(3000, block, [&](uint64_t n) { return sine(333., fs, .6, n) + sine(5100., fs, .2, n); },
                     [&](uint64_t, float l, float) { got.push_back(l); });
            if (ref.empty()) ref = got;
            REQUIRE(got == ref);
        }
    }
}

void test_right_channel() {
    const Setting s{150.f, 7.f, 800.f, -5.f, 1.3f, 6000.f, 4.f, -2.f};
    Rig r(48000.);
    apply(r, s);
    r.connect(0);
    r.connect(1);
    std::vector<float> mono_ref;
    {
        Rig m(48000.);
        apply(m, s);
        m.stream(2000, 128, [&](uint64_t n) { return sine(700., 48000., .5, n); },
                 [&](uint64_t, float l, float) { mono_ref.push_back(l); });
    }
    uint64_t n = 0;
    for (uint32_t b = 0; b < 15; ++b) {
        for (uint32_t i = 0; i < 128; ++i) {
            r.data->input[0][i] = sine(300., 48000., .4, n + i);
            r.data->input[1][i] = sine(700., 48000., .5, n + i);
        }
        r.run(128);
        for (uint32_t i = 0; i < 128; ++i) REQUIRE(r.out(1, i) == mono_ref[n + i]); // right filtered on its own
        n += 128;
    }
}

void test_extremes() {
    for (double fs : kRates) {
        for (uint32_t corner = 0; corner < 256; ++corner) {
            Rig r(fs);
            for (uint32_t p = 0; p < PARAMS; ++p)
                r.set(p, (corner >> p) & 1 ? Mod::params[p].maximum : Mod::params[p].minimum);
            uint32_t seed = 12345u + corner;
            const uint64_t noise = uint64_t(.2 * fs), tail = uint64_t(1.5 * fs);
            r.stream(noise + tail, kFrames,
                     [&](uint64_t n) {
                         seed = seed * 1664525u + 1013904223u;
                         return n < noise ? float(seed >> 8) / 8388608.f - 1.f : 0.f;
                     },
                     [&](uint64_t n, float l, float rr) {
                         REQUIRE(std::isfinite(l) && std::isfinite(rr));
                         REQUIRE(std::fabs(l) < 1e5f);
                         if (n >= noise + uint64_t(1.4 * fs)) REQUIRE(std::fabs(l) < 1e-2f); // decays: stable
                     });
        }
    }
    // Random hops between corners every block, with full-scale noise.
    for (double fs : kRates) {
        Rig r(fs);
        uint32_t seed = 99;
        r.connect(0);
        for (uint32_t b = 0; b < 600; ++b) {
            seed = seed * 1664525u + 1013904223u;
            for (uint32_t p = 0; p < PARAMS; ++p)
                r.set(p, (seed >> (8 + p)) & 1 ? Mod::params[p].maximum : Mod::params[p].minimum);
            for (uint32_t i = 0; i < kFrames; ++i) {
                seed = seed * 1664525u + 1013904223u;
                r.data->input[0][i] = float(seed >> 8) / 8388608.f - 1.f;
            }
            r.run(kFrames);
            for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(std::isfinite(r.out(0, i)) && std::fabs(r.out(0, i)) < 1e5f);
        }
    }
    // Parameters as per-sample CV rows, flipping every sample.
    Rig r;
    for (uint32_t p = 0; p < PARAMS; ++p) {
        for (uint32_t i = 0; i < kFrames; ++i)
            r.data->param_rows[p][i] = (i + p) & 1 ? Mod::params[p].maximum : Mod::params[p].minimum;
        r.param_rows[p] = r.data->param_rows[p];
        r.params[p].flags = 0;
    }
    r.connect(0);
    for (uint32_t b = 0; b < 100; ++b) {
        for (uint32_t i = 0; i < kFrames; ++i) r.data->input[0][i] = sine(1000., 48000., .5, b * kFrames + i);
        r.run(kFrames);
        for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(std::isfinite(r.out(0, i)) && std::fabs(r.out(0, i)) < 1e5f);
    }
    // Out-of-range and non-finite parameter values behave as clamped / default.
    Rig q;
    q.set(LOW_GAIN, 1000.f);
    q.set(MID_GAIN, std::nanf(""));
    q.set(MID_Q, -4.f);
    q.set(HIGH_FREQ, INFINITY);
    q.connect(0);
    for (uint32_t b = 0; b < 20; ++b) {
        for (uint32_t i = 0; i < kFrames; ++i) q.data->input[0][i] = sine(1000., 48000., .5, b * kFrames + i);
        q.run(kFrames);
        for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(std::isfinite(q.out(0, i)));
    }
}

void test_non_finite_input_and_reset() {
    const Setting active{150.f, 12.f, 800.f, -9.f, 1.3f, 6000.f, 9.f, 24.f};
    const float bad[] = {NAN, INFINITY, -INFINITY, 3.0e38f, -3.0e38f, std::numeric_limits<float>::max()};
    for (double fs : kRates) {
        for (bool use_active : {false, true}) {
            Rig r(fs);
            if (use_active) apply(r, active);
            uint32_t k = 0;
            r.stream(6000, 100,
                     [&](uint64_t n) { return n % 13 == 5 ? bad[k++ % 6] : sine(440., fs, .5, n); },
                     [&](uint64_t, float l, float rr) { REQUIRE(std::isfinite(l) && std::isfinite(rr)); });
            // Recovery: after reset a clean signal gives exactly what a fresh instance gives.
            r.descriptor->reset(r.state);
            Rig fresh(fs);
            if (use_active) apply(fresh, active);
            std::vector<float> a, b;
            r.stream(2000, 256, [&](uint64_t n) { return sine(440., fs, .5, n); },
                     [&](uint64_t, float l, float) { a.push_back(l); });
            fresh.stream(2000, 256, [&](uint64_t n) { return sine(440., fs, .5, n); },
                         [&](uint64_t, float l, float) { b.push_back(l); });
            REQUIRE(a == b);
        }
        // Non-finite input alone leaves no residue: clean output resumes within the filter's memory.
        Rig r(fs);
        apply(r, active);
        r.stream(500, 100, [&](uint64_t n) { return n < 100 ? NAN : 0.f; }, [&](uint64_t, float, float) {});
        float peak = 0;
        r.stream(uint64_t(fs), 256, [&](uint64_t) { return 0.f; },
                 [&](uint64_t n, float l, float) { if (n > uint64_t(fs * .9)) peak = std::max(peak, std::fabs(l)); });
        REQUIRE(peak == 0.f);
    }
}

void test_reset_is_repeatable() {
    const Setting s{150.f, 7.f, 800.f, -5.f, 1.3f, 6000.f, 4.f, -2.f};
    for (double fs : kRates) {
        Rig r(fs);
        apply(r, s);
        std::vector<float> a, b;
        const auto gen = [&](uint64_t n) { return sine(250., fs, .7, n); };
        r.stream(1500, 256, gen, [&](uint64_t, float l, float) { a.push_back(l); });
        r.descriptor->reset(r.state);
        r.stream(1500, 256, gen, [&](uint64_t, float l, float) { b.push_back(l); });
        REQUIRE(a == b);
    }
}

void test_coefficients_only_on_change() {
    Rig r;
    r.connect(0);
    for (uint32_t i = 0; i < kFrames; ++i) r.data->input[0][i] = sine(300., 48000., .5, i);
    r.run(kFrames);
    const uint32_t primed = r.dsp().coefficient_updates();
    for (int b = 0; b < 50; ++b) r.run(kFrames);
    REQUIRE(r.dsp().coefficient_updates() == primed); // nothing changed: nothing recomputed
    r.set(MID_GAIN, 6.f);
    r.run(kFrames);
    REQUIRE(r.dsp().coefficient_updates() > primed);
    for (int b = 0; b < 400; ++b) r.run(kFrames); // 2 s: the smoothing has landed exactly on the target
    const uint32_t settled = r.dsp().coefficient_updates();
    for (int b = 0; b < 50; ++b) r.run(kFrames);
    REQUIRE(r.dsp().coefficient_updates() == settled);
    // A change in one band leaves the others alone: low band parameters stay untouched.
    r.set(HIGH_GAIN, -6.f);
    r.run(1);
    REQUIRE(r.dsp().coefficient_updates() == settled + 1);
    // Back to exactly 0 dB: the band is bypassed exactly again, output is the input.
    r.set(MID_GAIN, 0.f);
    r.set(HIGH_GAIN, 0.f);
    for (int b = 0; b < 400; ++b) r.run(kFrames);
    for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(r.out(0, i) == r.in(0, i));
}

void test_smoothing() {
    // A parameter step must not step the signal by more than the swept change: the bound is the steepest
    // slope of the settled output sine (plus 10 %).
    struct Case { uint32_t param; float to; double amp_gain; double f; };
    const Case cases[] = {{MID_GAIN, 12.f, 4., 1000.}, {OUTPUT, 12.f, 3.98107, 1000.}, {LOW_GAIN, 18.f, 7.943, 20.},
                          {HIGH_GAIN, 15.f, 5.62, 18000.}, {OUTPUT, -24.f, 1., 1000.}};
    for (double fs : kRates)
        for (const Case &c : cases) {
            Rig r(fs);
            r.set(MID_Q, 0.7f);
            const double amp = .5;
            float prev = 0;
            r.stream(2000, kFrames, [&](uint64_t n) { return sine(c.f, fs, amp, n); },
                     [&](uint64_t, float l, float) { prev = l; });
            r.set(c.param, c.to);
            const double bound = 1.1 * amp * std::max(1., c.amp_gain) * 2. * std::sin(kPi * c.f / fs) + 1e-6;
            double worst = 0;
            r.connect(0);
            for (uint64_t n = 2000; n < 2000 + uint64_t(.1 * fs); n += kFrames) {
                for (uint32_t i = 0; i < kFrames; ++i) r.data->input[0][i] = sine(c.f, fs, amp, n + i);
                r.run(kFrames);
                for (uint32_t i = 0; i < kFrames; ++i) {
                    worst = std::max(worst, std::fabs(double(r.out(0, i)) - double(prev)));
                    prev = r.out(0, i);
                }
            }
            if (worst > bound) std::fprintf(stderr, "fs %.0f param %u: step %g > %g\n", fs, c.param, worst, bound);
            REQUIRE(worst <= bound);
        }
}
} // namespace

int main() {
    test_descriptor();
    test_passthrough_at_defaults();
    test_output_gain_only();
    test_magnitude_response();
    test_band_landmarks();
    test_constant_input();
    test_blocks_agree();
    test_settled_fast_path_matches_loop();
    test_right_channel();
    test_extremes();
    test_non_finite_input_and_reset();
    test_reset_is_repeatable();
    test_coefficients_only_on_change();
    test_smoothing();
    std::puts("EQ: descriptor, passthrough, response, extremes, smoothing, reset and no allocations PASS");
}

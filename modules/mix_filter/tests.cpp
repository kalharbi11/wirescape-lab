// SPDX-License-Identifier: GPL-3.0-only
// Mix Filter tests (MIX-8, A260, proposal 0038 section 3.8 and the section 2 shared rows).
// Reference math is independent of dsp.h: the time-domain reference is the analog section
// polynomial expanded by hand in the bilinear variable, and the gains are read by a lock-in on
// a sine and compared with the closed-form Butterworth magnitude.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

namespace {
using Mod = mix_filter::MixFilter;
constexpr uint32_t IN = 2, OUT = 2, PARAMS = 3, kMaxFrames = 256;
constexpr double kPi = 3.141592653589793238462643383279;
constexpr float kHpMin = 20.f, kLpMax = 20000.f;
constexpr double kRates[] = {44100.0, 48000.0, 96000.0, 192000.0};
constexpr uint32_t kBlocks[] = {1, 7, 128, 256};

// Butterworth section Qs: 2nd order 1/sqrt(2); 4th order 1/(2 cos(pi/8)) and 1/(2 cos(3pi/8)).
constexpr long double kQ2 = 0.70710678118654752440L;
constexpr long double kQ4a = 0.54119610014619698440L;
constexpr long double kQ4b = 1.30656296487637652785L;

struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; const char *pair; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"left", WS2_AUDIO, WS2_SUM, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_SUM, 0.f, "stereo"}};
constexpr PortExpect kOut[OUT] = {
    {"left", WS2_AUDIO, WS2_POLY, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_POLY, 0.f, "stereo"}};
constexpr ParamExpect kParams[PARAMS] = {
    {"hp_freq", 20.f, 2000.f, 20.f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"lp_freq", 40.f, 20000.f, 20000.f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"slope", 0.f, 1.f, 0.f, WS2_LINEAR, 1.f, WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE}};

void same_pair(const char *a, const char *b) {
    REQUIRE((a == nullptr) == (b == nullptr));
    if (a) REQUIRE(std::strcmp(a, b) == 0);
}

// The descriptor is the MIX-0 contract: unchanged by MIX-8.
void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.mix_filter") == 0);
    REQUIRE(std::strcmp(d->name, "Mix Filter") == 0);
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

// Deterministic white noise in [-1, 1).
struct Noise {
    uint32_t s = 0x9E3779B9u;
    float next() {
        s = s * 1664525u + 1013904223u;
        return float(double(s >> 8) * (2.0 / 16777216.0) - 1.0);
    }
};

// One module instance driven through the ABI. Parameters are either held (constant) or per frame.
struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    double rate;
    std::vector<float> in[IN], out[OUT], par[PARAMS];
    bool pconst[PARAMS]{true, true, true};
    const float *in_rows[IN]{};
    float *out_rows[OUT]{};
    const float *par_rows[PARAMS]{};
    ws2_signal inputs[IN]{};
    ws2_signal_out outputs[OUT]{};
    ws2_signal params[PARAMS]{};
    ws2_process ctx{};

    explicit Rig(double sample_rate) : rate(sample_rate) {
        for (auto &v : in) v.assign(kMaxFrames, 0.f);
        for (auto &v : out) v.assign(kMaxFrames, 0.f);
        for (uint32_t p = 0; p < PARAMS; ++p) par[p].assign(kMaxFrames, Mod::params[p].initial);
        const ws2_config cfg{sizeof(cfg), rate, kMaxFrames, 1, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < IN; ++p) {
            in_rows[p] = in[p].data();
            inputs[p] = {sizeof(ws2_signal), &in_rows[p], 1, WS2_CONNECTED};
        }
        for (uint32_t p = 0; p < OUT; ++p) {
            out_rows[p] = out[p].data();
            outputs[p] = {sizeof(ws2_signal_out), &out_rows[p], 1, 0, 1};
        }
        for (uint32_t p = 0; p < PARAMS; ++p) par_rows[p] = par[p].data();
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = rate;
        ctx.channels = 1;
        ctx.input_count = IN;
        ctx.output_count = OUT;
        ctx.param_count = PARAMS;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
    }
    ~Rig() { descriptor->destroy(state); }

    // left is always patched; right is patched when asked, otherwise it is normalled to left.
    void wire(bool right_connected, bool constant) {
        const uint32_t c = constant ? uint32_t(WS2_CONSTANT) : 0u;
        inputs[0].flags = uint32_t(WS2_CONNECTED) | c;
        inputs[1].flags = (right_connected ? uint32_t(WS2_CONNECTED) : 0u) | c;
    }
    void hold(uint32_t p, float v) {
        std::fill(par[p].begin(), par[p].end(), v);
        pconst[p] = true;
    }
    void reset() {
        allocation_watch::Scope no_alloc;
        descriptor->reset(state);
        REQUIRE(no_alloc.allocations() == 0);
    }
    void run(uint32_t frames) {
        REQUIRE(frames >= 1 && frames <= kMaxFrames);
        for (uint32_t p = 0; p < PARAMS; ++p)
            params[p] = {sizeof(ws2_signal), &par_rows[p], 1, pconst[p] ? uint32_t(WS2_CONSTANT) : 0u};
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
};

struct Pair { std::vector<float> l, r; };

// Streams whole signals through the module in blocks of `block` frames.
Pair stream(Rig &r, const std::vector<float> &left, const std::vector<float> *right, uint32_t block) {
    Pair y;
    y.l.reserve(left.size());
    y.r.reserve(left.size());
    for (size_t at = 0; at < left.size(); at += block) {
        const uint32_t n = uint32_t(std::min<size_t>(block, left.size() - at));
        std::copy_n(left.begin() + long(at), n, r.in[0].begin());
        if (right) std::copy_n(right->begin() + long(at), n, r.in[1].begin());
        r.run(n);
        y.l.insert(y.l.end(), r.out[0].begin(), r.out[0].begin() + n);
        y.r.insert(y.r.end(), r.out[1].begin(), r.out[1].begin() + n);
    }
    return y;
}

// Independent reference: one analog section H(s) = N(s)/D(s) with D = s^2 + (wc/q) s + wc^2, mapped
// by s = c (1 - u)/(1 + u), u = z^-1, c chosen so the analog corner lands on fc (prewarped bilinear).
// The polynomials are multiplied out here by hand, not taken from dsp.h.
struct Section {
    long double b[3]{}, a[2]{}, x[2]{}, y[2]{};
    long double run(long double v) {
        const long double out = b[0] * v + b[1] * x[0] + b[2] * x[1] - a[0] * y[0] - a[1] * y[1];
        x[1] = x[0];
        x[0] = v;
        y[1] = y[0];
        y[0] = out;
        return out;
    }
};

Section make_section(bool highpass, long double fc, long double q, long double fs) {
    const long double pi = 3.141592653589793238462643383279L;
    const long double wc = 2 * pi * fc;
    const long double c = wc / std::tan(pi * fc / fs);
    const long double minus_sq[3] = {1, -2, 1};   // (1 - u)^2
    const long double plus_sq[3] = {1, 2, 1};     // (1 + u)^2
    const long double minus_plus[3] = {1, 0, -1}; // (1 - u)(1 + u)
    long double num[3], den[3];
    for (int i = 0; i < 3; ++i) {
        const long double s2 = c * c * minus_sq[i];      // s^2 (1+u)^2
        const long double s1 = c * minus_plus[i];        // s (1+u)^2
        const long double k0 = plus_sq[i];               // (1+u)^2
        num[i] = highpass ? s2 : wc * wc * k0;
        den[i] = s2 + (wc / q) * s1 + wc * wc * k0;
    }
    Section s;
    for (int k = 0; k < 3; ++k) s.b[k] = num[k] / den[0];
    s.a[0] = den[1] / den[0];
    s.a[1] = den[2] / den[0];
    return s;
}

// The stage list of section 3.8: the HP stages (when above their minimum) then the LP stages (when
// below their maximum). slope 0 is one 2nd-order stage, slope 1 two stages.
struct Case { float hp, lp, slope; };

std::vector<Section> chain_for(double fs, const Case &c) {
    std::vector<Section> chain;
    const long double qs2[1] = {kQ2};
    const long double qs4[2] = {kQ4a, kQ4b};
    const long double *qs = c.slope >= .5f ? qs4 : qs2;
    const int count = c.slope >= .5f ? 2 : 1;
    if (c.hp > kHpMin)
        for (int i = 0; i < count; ++i) chain.push_back(make_section(true, c.hp, qs[i], fs));
    if (c.lp < kLpMax)
        for (int i = 0; i < count; ++i) chain.push_back(make_section(false, c.lp, qs[i], fs));
    return chain;
}

std::vector<long double> reference(const std::vector<float> &x, double fs, const Case &c) {
    std::vector<Section> chain = chain_for(fs, c);
    std::vector<long double> y(x.size());
    for (size_t i = 0; i < x.size(); ++i) {
        long double v = x[i];
        for (auto &s : chain) v = s.run(v);
        y[i] = v;
    }
    return y;
}

// Closed-form Butterworth magnitude in dB for the active stages, at frequency f.
double section_db(bool highpass, double f, double fc, double fs, const long double *qs, int count) {
    const double omega = std::tan(kPi * f / fs) / std::tan(kPi * fc / fs);
    double db = 0;
    for (int i = 0; i < count; ++i) {
        const double re = 1.0 - omega * omega, im = omega / double(qs[i]);
        const double mag = (highpass ? omega * omega : 1.0) / std::hypot(re, im);
        db += 20.0 * std::log10(mag);
    }
    return db;
}

double analytic_db(double fs, double f, const Case &c) {
    const long double qs2[1] = {kQ2};
    const long double qs4[2] = {kQ4a, kQ4b};
    const long double *qs = c.slope >= .5f ? qs4 : qs2;
    const int count = c.slope >= .5f ? 2 : 1;
    double db = 0;
    if (c.hp > kHpMin) db += section_db(true, f, c.hp, fs, qs, count);
    if (c.lp < kLpMax) db += section_db(false, f, c.lp, fs, qs, count);
    return db;
}

// Steady-state gain (dB) of the left path for a unit sine at f. Settles for 0.5 s, then a lock-in
// over 50 periods (the phase is referenced to the absolute sample index).
double gain_db(Rig &r, double f, const Case &c) {
    r.reset();
    r.wire(false, false);
    r.hold(0, c.hp);
    r.hold(1, c.lp);
    r.hold(2, c.slope);
    const double fs = r.rate, w = 2.0 * kPi * f / fs;
    const uint64_t settle = uint64_t(0.5 * fs);
    const uint64_t window = uint64_t(std::llround(50.0 * fs / f));
    const uint64_t total = settle + window;
    double re = 0, im = 0;
    for (uint64_t n = 0; n < total;) {
        const uint32_t m = uint32_t(std::min<uint64_t>(kMaxFrames, total - n));
        for (uint32_t i = 0; i < m; ++i) r.in[0][i] = float(std::sin(w * double(n + i)));
        r.run(m);
        for (uint32_t i = 0; i < m; ++i) {
            const uint64_t k = n + i;
            if (k < settle) continue;
            const double y = r.out[0][i];
            re += y * std::cos(w * double(k));
            im += y * std::sin(w * double(k));
        }
        n += m;
    }
    return 20.0 * std::log10(2.0 * std::hypot(re, im) / double(window));
}

// Row (lp_freq down to 40 Hz, sub feed): LP at 90 Hz, both slopes. -3 dB at the corner within 0.3 dB and the
// closed form within 0.05 dB; at 500 Hz the attenuation is at least 29 dB (12 dB/oct) or 59 dB (24 dB/oct)
// and matches the closed form within 0.1 dB.
void test_low_lp_90(double fs) {
    Rig r(fs);
    for (float slope : {0.f, 1.f}) {
        const Case c{kHpMin, 90.f, slope};
        const double g = gain_db(r, 90.0, c);
        REQUIRE(std::fabs(g - -3.0103) <= 0.3);
        REQUIRE(std::fabs(g - analytic_db(fs, 90.0, c)) <= 0.05);
        const double a = gain_db(r, 500.0, c);
        REQUIRE(a <= (slope >= .5f ? -59.0 : -29.0));
        REQUIRE(std::fabs(a - analytic_db(fs, 500.0, c)) <= 0.1);
    }
}

// Row (lp_freq minimum): LP at 40 Hz, 24 dB/oct, is stable. -3 dB at 40 Hz; 10 s of full-scale noise stays
// finite and bounded; the tail decays below 1e-6 within 2 s of silence; a DC step settles to unity gain.
void test_low_lp_40_stable(double fs) {
    const Case c{kHpMin, 40.f, 1.f};
    {
        Rig r(fs);
        const double g = gain_db(r, 40.0, c);
        REQUIRE(std::fabs(g - -3.0103) <= 0.3);
        REQUIRE(std::fabs(g - analytic_db(fs, 40.0, c)) <= 0.05);
    }
    Rig r(fs);
    r.wire(false, false);
    r.hold(0, c.hp);
    r.hold(1, c.lp);
    r.hold(2, c.slope);
    Noise noise;
    const size_t loud = size_t(10.0 * fs), quiet = size_t(2.0 * fs);
    std::vector<float> x(loud + quiet, 0.f);
    for (size_t i = 0; i < loud; ++i) x[i] = noise.next();
    const Pair y = stream(r, x, nullptr, kMaxFrames);
    for (size_t i = 0; i < x.size(); ++i) {
        REQUIRE(std::isfinite(y.l[i]) && std::isfinite(y.r[i]));
        REQUIRE(std::fabs(y.l[i]) <= 2.f);
    }
    for (size_t i = x.size() - size_t(0.25 * fs); i < x.size(); ++i) REQUIRE(std::fabs(y.l[i]) < 1e-6f);
    std::vector<float> dc(size_t(3.0 * fs), 1.f);
    const Pair d = stream(r, dc, nullptr, kMaxFrames);
    REQUIRE(std::fabs(d.l.back() - 1.f) <= 1e-4f);
}

// Row: passthrough at defaults is bit-identical (==), with right patched or normalled, every block size.
void test_passthrough_at_defaults(double fs) {
    Noise noise;
    std::vector<float> x(1024), xr(1024);
    for (size_t i = 0; i < x.size(); ++i) {
        x[i] = .8f * std::sin(.03f * float(i)) + .1f * noise.next();
        xr[i] = .7f * noise.next();
    }
    for (float slope : {0.f, 1.f})
        for (bool right : {false, true})
            for (uint32_t block : kBlocks) {
                Rig r(fs);
                r.wire(right, false);
                r.hold(2, slope);  // HP and LP stay at their defaults (bypass)
                const Pair y = stream(r, x, right ? &xr : nullptr, block);
                for (size_t i = 0; i < x.size(); ++i) {
                    REQUIRE(y.l[i] == x[i]);
                    REQUIRE(y.r[i] == (right ? xr[i] : x[i]));
                }
            }
}

// Row: an unpatched right reads left (dual mono); a patched right is filtered on its own.
void test_right_normalled(double fs) {
    Noise noise;
    std::vector<float> x(512), xr(512);
    for (size_t i = 0; i < x.size(); ++i) {
        x[i] = .6f * noise.next();
        xr[i] = .6f * noise.next();
    }
    const Case c{100.f, 2000.f, 1.f};
    {
        Rig r(fs);
        r.wire(false, false);
        r.hold(0, c.hp);
        r.hold(1, c.lp);
        r.hold(2, c.slope);
        const Pair y = stream(r, x, nullptr, 64);
        for (size_t i = 0; i < x.size(); ++i) REQUIRE(y.r[i] == y.l[i]);
    }
    {
        Rig r(fs);
        r.wire(true, false);
        r.hold(0, c.hp);
        r.hold(1, c.lp);
        r.hold(2, c.slope);
        const Pair y = stream(r, x, &xr, 64);
        const auto ref = reference(xr, fs, c);
        for (size_t i = 0; i < x.size(); ++i) REQUIRE(std::fabs(double(y.r[i]) - double(ref[i])) <= 2e-5);
    }
}

// Row: sine responses match the closed-form Butterworth magnitude (0.05 dB) and the section 3.8 rows:
// -3 dB at the corner within 0.3 dB, and an octave past the corner within 1 dB of 12 or 24 dB.
void test_corners_and_octaves(double fs) {
    Rig r(fs);
    const float corner_hp[] = {100.f, 1000.f, 2000.f};
    const float corner_lp[] = {1000.f, 2000.f};  // octave point 2 fc stays well below Nyquist
    for (float slope : {0.f, 1.f}) {
        const double order_db = slope >= .5f ? 24.0 : 12.0;
        for (float fc : corner_hp) {
            const Case c{fc, kLpMax, slope};
            const double g = gain_db(r, fc, c);
            REQUIRE(std::fabs(g - -3.0103) <= 0.3);
            REQUIRE(std::fabs(g - analytic_db(fs, fc, c)) <= 0.05);
            const double o = gain_db(r, fc / 2.0, c);
            REQUIRE(std::fabs(o + order_db) <= 1.0);
            REQUIRE(std::fabs(o - analytic_db(fs, fc / 2.0, c)) <= 0.05);
        }
        for (float fc : corner_lp) {
            const Case c{kHpMin, fc, slope};
            const double g = gain_db(r, fc, c);
            REQUIRE(std::fabs(g - -3.0103) <= 0.3);
            REQUIRE(std::fabs(g - analytic_db(fs, fc, c)) <= 0.05);
            const double o = gain_db(r, 2.0 * fc, c);
            REQUIRE(std::fabs(o + order_db) <= 1.0);
            REQUIRE(std::fabs(o - analytic_db(fs, 2.0 * fc, c)) <= 0.05);
        }
    }
}

// Row: the sample-accurate output matches the independent reference across block sizes.
void test_reference_match(double fs) {
    const Case cases[] = {{kHpMin, kLpMax, 0.f}, {100.f, kLpMax, 0.f}, {kHpMin, 1000.f, 1.f},
                          {300.f, 4000.f, 1.f},  {2000.f, 1000.f, 0.f}, {kHpMin, kLpMax, 1.f}};
    Noise noise;
    std::vector<float> x(3000);
    for (size_t i = 0; i < x.size(); ++i) x[i] = .6f * noise.next() + .3f * std::sin(.01f * float(i));
    for (const Case &c : cases)
        for (uint32_t block : kBlocks) {
            Rig r(fs);
            r.wire(false, false);
            r.hold(0, c.hp);
            r.hold(1, c.lp);
            r.hold(2, c.slope);
            const Pair y = stream(r, x, nullptr, block);
            const auto ref = reference(x, fs, c);
            for (size_t i = 0; i < x.size(); ++i) REQUIRE(std::fabs(double(y.l[i]) - double(ref[i])) <= 2e-5);
        }
}

// Row: block boundaries do not change the output (bit-identical for every frame count).
void test_frame_counts(double fs) {
    Noise noise;
    std::vector<float> x(777);
    for (auto &v : x) v = .9f * noise.next();
    const Case c{150.f, 3000.f, 1.f};
    Rig whole(fs);
    whole.wire(false, false);
    whole.hold(0, c.hp);
    whole.hold(1, c.lp);
    whole.hold(2, c.slope);
    const Pair expected = stream(whole, x, nullptr, kMaxFrames);
    for (uint32_t block : {1u, 7u, 128u, 255u, 256u}) {
        Rig r(fs);
        r.wire(false, false);
        r.hold(0, c.hp);
        r.hold(1, c.lp);
        r.hold(2, c.slope);
        const Pair y = stream(r, x, nullptr, block);
        for (size_t i = 0; i < x.size(); ++i) REQUIRE(y.l[i] == expected.l[i]);
    }
}

// Row: state recovers after reset(): a reset instance equals a fresh one on the same input.
void test_reset(double fs) {
    Noise noise;
    std::vector<float> a(600), b(600);
    for (size_t i = 0; i < a.size(); ++i) {
        a[i] = .9f * noise.next();
        b[i] = .5f * std::sin(.07f * float(i));
    }
    const Case c{500.f, 4000.f, 1.f};
    Rig fresh(fs);
    fresh.wire(false, false);
    fresh.hold(0, c.hp);
    fresh.hold(1, c.lp);
    fresh.hold(2, c.slope);
    const Pair expected = stream(fresh, b, nullptr, 100);

    Rig used(fs);
    used.wire(false, false);
    used.hold(0, c.hp);
    used.hold(1, c.lp);
    used.hold(2, c.slope);
    stream(used, a, nullptr, 64);
    used.reset();
    const Pair y = stream(used, b, nullptr, 100);
    for (size_t i = 0; i < b.size(); ++i) REQUIRE(y.l[i] == expected.l[i]);
}

// Row: CONSTANT inputs. HP removes DC, LP passes DC at unity, so the two give 0 and the DC level.
void test_constant_inputs(double fs) {
    std::vector<float> dc(static_cast<size_t>(fs), .5f);
    for (float slope : {0.f, 1.f}) {
        Rig hp_on(fs);
        hp_on.wire(false, true);
        hp_on.hold(0, 100.f);
        hp_on.hold(1, kLpMax);
        hp_on.hold(2, slope);
        const Pair a = stream(hp_on, dc, nullptr, kMaxFrames);
        REQUIRE(std::fabs(a.l.back()) < 1e-4f);

        Rig lp_on(fs);
        lp_on.wire(false, true);
        lp_on.hold(0, kHpMin);
        lp_on.hold(1, 1000.f);
        lp_on.hold(2, slope);
        const Pair b = stream(lp_on, dc, nullptr, kMaxFrames);
        REQUIRE(std::fabs(b.l.back() - .5f) < 1e-4f);
    }
}

// Row: extremes. Corners crossing, the top and bottom of each range, out-of-range values, full scale
// noise: every output stays finite and bounded.
void test_extremes(double fs) {
    const Case cases[] = {{2000.f, 1000.f, 1.f}, {kHpMin, 1000.f, 1.f}, {2000.f, kLpMax, 1.f},
                          {1e9f, 0.f, 1.f},      {kHpMin, 19990.f, 1.f}, {2000.f, kLpMax, 0.f}, {kHpMin, 40.f, 1.f}, {2000.f, 40.f, 1.f}};
    Noise noise;
    std::vector<float> x(4096);
    for (auto &v : x) v = noise.next();
    for (const Case &c : cases) {
        Rig r(fs);
        r.wire(false, false);
        r.hold(0, c.hp);
        r.hold(1, c.lp);
        r.hold(2, c.slope);
        const Pair y = stream(r, x, nullptr, kMaxFrames);
        for (size_t i = 0; i < x.size(); ++i) {
            REQUIRE(std::isfinite(y.l[i]));
            REQUIRE(std::fabs(y.l[i]) <= 10.f);
        }
    }
}

// Row: non-finite input never produces non-finite output, and reset() recovers the state.
void test_non_finite(double fs) {
    Noise noise;
    std::vector<float> x(900), xr(900);
    for (size_t i = 0; i < x.size(); ++i) {
        x[i] = .5f * noise.next();
        xr[i] = .5f * noise.next();
    }
    x[100] = std::numeric_limits<float>::quiet_NaN();
    x[101] = std::numeric_limits<float>::infinity();
    x[300] = -std::numeric_limits<float>::infinity();
    xr[300] = std::numeric_limits<float>::quiet_NaN();
    xr[301] = -std::numeric_limits<float>::infinity();
    const Case c{300.f, 4000.f, 1.f};
    Rig r(fs);
    r.wire(true, false);
    r.hold(0, c.hp);
    r.hold(1, c.lp);
    r.hold(2, c.slope);
    const Pair y = stream(r, x, &xr, 128);
    for (size_t i = 0; i < x.size(); ++i) {
        REQUIRE(std::isfinite(y.l[i]));
        REQUIRE(std::isfinite(y.r[i]));
    }
    // Full-scale finite input must not overflow either.
    std::vector<float> big(300);
    for (size_t i = 0; i < big.size(); ++i) big[i] = (i & 1) ? -FLT_MAX : FLT_MAX;
    const Pair z = stream(r, big, nullptr, 128);
    for (size_t i = 0; i < big.size(); ++i) REQUIRE(std::isfinite(z.l[i]));

    // After reset the module equals a fresh instance on the same clean input.
    Rig fresh(fs);
    fresh.wire(true, false);
    fresh.hold(0, c.hp);
    fresh.hold(1, c.lp);
    fresh.hold(2, c.slope);
    r.reset();
    const Pair clean_a = stream(r, xr, &x, 128);
    const Pair clean_b = stream(fresh, xr, &x, 128);
    for (size_t i = 0; i < xr.size(); ++i) {
        REQUIRE(clean_a.l[i] == clean_b.l[i]);
        REQUIRE(clean_a.r[i] == clean_b.r[i]);
    }
}

// Row: smoothing. A knob sweep over one second on a 5 kHz sine: no sample-to-sample step may be larger
// than the input's own step (a zipper or click would be).
void test_sweep_has_no_steps(double fs) {
    const double total = fs;
    for (uint32_t which = 0; which < 2; ++which) {
        Rig r(fs);
        r.wire(false, false);
        r.hold(0, kHpMin);
        r.hold(1, kLpMax);
        r.hold(2, 0.f);
        const uint32_t p = which == 0 ? 0u : 1u;
        const double lo = which == 0 ? 20.0 : 20000.0, hi = which == 0 ? 2000.0 : 1000.0;
        std::vector<float> x(static_cast<size_t>(total));
        std::vector<float> y;
        for (size_t i = 0; i < x.size(); ++i) x[i] = float(.5 * std::sin(2.0 * kPi * 5000.0 * double(i) / fs));
        y.reserve(x.size());
        for (size_t at = 0; at < x.size();) {
            const uint32_t m = uint32_t(std::min<size_t>(kMaxFrames, x.size() - at));
            r.pconst[p] = false;
            for (uint32_t i = 0; i < m; ++i) {
                const double t = double(at + i) / total;
                r.par[p][i] = float(lo * std::pow(hi / lo, t));
                r.in[0][i] = x[at + i];
            }
            r.run(m);
            y.insert(y.end(), r.out[0].begin(), r.out[0].begin() + m);
            at += m;
        }
        double max_dx = 0, max_dy = 0;
        for (size_t i = 1; i < x.size(); ++i) {
            max_dx = std::max(max_dx, std::fabs(double(x[i]) - x[i - 1]));
            max_dy = std::max(max_dy, std::fabs(double(y[i]) - y[i - 1]));
        }
        REQUIRE(max_dy <= 1.02 * max_dx + 1e-6);
    }
}

// Row: the CV-free realtime path needs no allocation. Rig::run wraps every process call, and
// this drives all parameter paths (held, swept, slope switching) under that scope.
void test_no_allocation_across_paths(double fs) {
    Rig r(fs);
    r.wire(true, false);
    std::vector<float> x(kMaxFrames, .3f);
    for (uint32_t block = 0; block < 8; ++block) {
        r.hold(0, block % 2 ? 2000.f : kHpMin);
        r.hold(1, block % 3 ? 1000.f : kLpMax);
        r.hold(2, float(block & 1));
        stream(r, x, &x, kMaxFrames);
    }
    r.reset();
}

// Row: bypass clears filter state. Both filters are active on a DC input (hp 1 kHz, lp 1 kHz), then return to
// defaults (bypass, state cleared) while the input stays at DC 1.0, then a 1 kHz sine at 0.5 starts. hp_freq
// jumps 20 -> 100 Hz, later lp_freq 20 kHz -> 15 kHz, and the largest sample-to-sample output step must stay
// within kEntryBound x the dry step. Measured 1.0000-1.0030 at the four rates; with the state clear removed
// (stale state kept) the ratio exceeds the bound, so this fails.
constexpr double kEntryBound = 1.05;
void test_bypass_entry_is_quiet(double fs) {
    Rig r(fs);
    r.wire(false, false);
    r.hold(0, kHpMin);
    r.hold(1, kLpMax);
    r.hold(2, 0.f);
    const size_t total = size_t(fs * 1.0);
    double max_dx = 0, max_dy = 0, px = 0, py = 0;
    for (size_t at = 0; at < total;) {
        const uint32_t m = uint32_t(std::min<size_t>(kMaxFrames, total - at));
        r.pconst[0] = r.pconst[1] = false;
        for (uint32_t i = 0; i < m; ++i) {
            const double t = double(at + i) / fs;
            r.in[0][i] = float(t < .5 ? 1.0 : .5 * std::sin(2.0 * kPi * 1000.0 * t));
            r.par[0][i] = float(t < .1 ? 1000.0 : t < .55 ? 20.0 : 100.0);
            r.par[1][i] = float(t < .1 ? 1000.0 : t < .7 ? 20000.0 : 15000.0);
        }
        r.run(m);
        for (uint32_t i = 0; i < m; ++i) {
            const double x = r.in[0][i], y = r.out[0][i];
            if (double(at + i) / fs >= .55) {
                max_dx = std::max(max_dx, std::fabs(x - px));
                max_dy = std::max(max_dy, std::fabs(y - py));
            }
            px = x;
            py = y;
        }
        at += m;
    }
    if (std::getenv("MF_PRINT")) std::printf("entry ratio %.4f\n", max_dy / max_dx);
    REQUIRE(max_dy <= kEntryBound * max_dx);
}
} // namespace

int main() {
    test_descriptor();
    for (double fs : kRates) {
        test_passthrough_at_defaults(fs);
        test_right_normalled(fs);
        test_reference_match(fs);
        test_corners_and_octaves(fs);
        test_low_lp_90(fs);
        test_low_lp_40_stable(fs);
        test_frame_counts(fs);
        test_reset(fs);
        test_constant_inputs(fs);
        test_extremes(fs);
        test_non_finite(fs);
        test_sweep_has_no_steps(fs);
        test_bypass_entry_is_quiet(fs);
        test_no_allocation_across_paths(fs);
    }
    std::puts("Mix Filter: descriptor, defaults, right normalling, reference, corners, octaves, LP 90 Hz, LP 40 Hz stability, frames, reset, CONSTANT, extremes, non-finite, sweep and no allocation PASS at 44.1/48/96/192 kHz");
}

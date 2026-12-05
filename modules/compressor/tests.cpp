// SPDX-License-Identifier: GPL-3.0-only
// Compressor tests (MIX-2): descriptor, 0038 section 3.2 rows, the module build guide matrix at four rates.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <memory>

namespace {
using Mod = compressor::Compressor;
constexpr uint32_t kFrames = 256, IN = 3, OUT = 3, PARAMS = 7;
struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; const char *pair; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"left", WS2_AUDIO, WS2_SUM, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_SUM, 0.f, "stereo"},
    {"sidechain", WS2_AUDIO, WS2_SUM, 0.f, nullptr}};
constexpr PortExpect kOut[OUT] = {
    {"left", WS2_AUDIO, WS2_POLY, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_POLY, 0.f, "stereo"},
    {"gain_reduction", WS2_CV_UNI, WS2_POLY, 0.f, nullptr}};
constexpr ParamExpect kParams[PARAMS] = {
    {"threshold", -60.f, 0.f, -18.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"ratio", 1.f, 20.f, 4.f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"attack", 0.1f, 100.f, 10.f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"release", 10.f, 2000.f, 150.f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"knee", 0.f, 12.f, 6.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"makeup", 0.f, 24.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"mix", 0.f, 1.f, 1.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)}};

void same_pair(const char *a, const char *b) {
    REQUIRE((a == nullptr) == (b == nullptr));
    if (a) REQUIRE(std::strcmp(a, b) == 0);
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.compressor") == 0);
    REQUIRE(std::strcmp(d->name, "Compressor") == 0);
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


constexpr uint32_t kBlock = 512;
constexpr double kRates[4] = {44100., 48000., 96000., 192000.};
enum P { THR, RAT, ATK, REL, KNE, MKP, MIXP };

// Reference math, written from the paper and independent of dsp.h: output level in dB for input level x in dB
// (Giannoulis, Massberg and Reiss 2012, eq. 4).
double ref_out_db(double x, double t, double r, double w) {
    if (2 * (x - t) < -w) return x;
    if (2 * std::fabs(x - t) <= w) return x + (1 / r - 1) * (x - t + w / 2) * (x - t + w / 2) / (2 * w);
    return t + (x - t) / r;
}
double db(double v) { return 20 * std::log10(v); }
double lin(double d) { return std::pow(10., d / 20); }

struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    struct Data {
        float input[IN][kBlock]{};
        float output[OUT][kBlock]{};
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

    explicit Rig(double sr = 48000.) : rate(sr) {
        const ws2_config cfg{sizeof(cfg), sr, kBlock, 1, 123, nullptr, 0};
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
        ctx.sample_rate = sr;
        ctx.channels = 1;
        ctx.input_count = IN;
        ctx.output_count = OUT;
        ctx.param_count = PARAMS;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
    }
    ~Rig() { descriptor->destroy(state); }
    void connect(uint32_t port) { inputs[port].flags = WS2_CONNECTED; }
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
    float &in(uint32_t port, uint32_t frame) { return data->input[port][frame]; }
    float out(uint32_t port, uint32_t frame) const { return data->output[port][frame]; }
    void reset() { descriptor->reset(state); }
};

// Streams `total` samples through the rig in blocks. gen(port, n) gives input sample n for a port;
// sink(n, left, right, gr) sees every output sample.
template <class Gen, class Sink> void stream(Rig &r, uint32_t total, Gen gen, Sink sink, uint32_t block = kBlock) {
    for (uint32_t n0 = 0; n0 < total; n0 += block) {
        const uint32_t frames = std::min(block, total - n0);
        for (uint32_t i = 0; i < frames; ++i)
            for (uint32_t p = 0; p < IN; ++p) r.in(p, i) = gen(p, n0 + i);
        r.run(frames);
        for (uint32_t i = 0; i < frames; ++i) sink(n0 + i, r.out(0, i), r.out(1, i), r.out(2, i));
    }
}
uint32_t samples(const Rig &r, double seconds) { return uint32_t(seconds * r.rate); }
auto sine(const Rig &r, double amp, double hz = 997.) {
    const double rate = r.rate;
    return [=](uint32_t, uint32_t n) { return float(amp * std::sin(2 * 3.14159265358979 * hz * double(n) / rate)); };
}

void test_static_curve() {
    const double t = -18, ratio = 4, w = 6;
    for (double rate : kRates)
        for (int level = -60; level <= 0; level += 6) {
            Rig r(rate);
            r.connect(0);
            const double amp = lin(level);
            double peak_in = 0, peak_out = 0;
            auto g = sine(r, amp);
            const uint32_t total = samples(r, .8), tail = total - samples(r, .1);
            stream(r, total, [&](uint32_t p, uint32_t n) { return p == 0 ? g(p, n) : 0.f; },
                   [&](uint32_t n, float l, float, float) {
                       if (n >= tail) {
                           peak_out = std::max(peak_out, double(std::fabs(l)));
                           peak_in = std::max(peak_in, std::fabs(double(g(0, n))));
                       }
                   });
            const double measured = db(peak_out / peak_in);
            const double expected = ref_out_db(level, t, ratio, w) - level;
            REQUIRE(std::fabs(measured - expected) < .5);
        }
}

void test_ratio_one_identity() {
    for (double rate : kRates) {
        Rig r(rate);
        r.connect(0);
        r.connect(1);
        r.values[RAT] = 1.f;
        r.values[THR] = -60.f;
        r.values[KNE] = 12.f;
        uint32_t seed = 1;
        auto noise = [&](uint32_t, uint32_t) { seed = seed * 1664525u + 1013904223u; return float(seed >> 8) / 8388608.f - 1.f; };
        float worst = 0;
        stream(r, 4 * kBlock, noise, [&](uint32_t, float, float, float gr) { REQUIRE(gr == 0.f); });
        // Compare against the input of the last block.
        for (uint32_t i = 0; i < kBlock; ++i) {
            worst = std::max(worst, std::fabs(r.out(0, i) - r.in(0, i)));
            worst = std::max(worst, std::fabs(r.out(1, i) - r.in(1, i)));
        }
        REQUIRE(worst <= 1e-6f);
    }
}

// First sample index at which the gain reduction output has covered `fraction` of its settled value.
void test_attack_and_release_times() {
    for (double rate : kRates)
        for (float ms : {2.f, 10.f, 40.f}) {
            Rig r(rate);
            r.connect(0);
            r.values[ATK] = ms;
            r.values[REL] = 100.f;
            r.values[THR] = -20.f;
            r.values[RAT] = 4.f;
            r.values[KNE] = 0.f;
            // DC at -10 dB is 10 dB over the threshold: 7.5 dB of reduction, inside the 24 dB CV scale.
            const double final_db = (1 - 1. / 4) * 10;
            const double final_gr = final_db / 24;
            const uint32_t total = samples(r, .6);
            uint32_t rise = 0;
            const float dc = float(lin(-10));
            stream(r, total, [&](uint32_t p, uint32_t) { return p == 0 ? dc : 0.f; }, [&](uint32_t n, float, float, float gr) {
                if (!rise && gr >= .632 * final_gr) rise = n;
            });
            const double measured_ms = 1000. * rise / rate;
            REQUIRE(std::fabs(measured_ms - ms) <= .1 * ms + 1000. / rate);
        }
    for (double rate : kRates) {
        Rig r(rate);
        r.connect(0);
        r.values[ATK] = .1f;
        r.values[REL] = 100.f;
        r.values[THR] = -20.f;
        r.values[RAT] = 4.f;
        r.values[KNE] = 0.f;
        const float dc = float(lin(-10));
        const uint32_t hold = samples(r, .5), total = hold + samples(r, .6);
        float settled = 0;
        uint32_t fall = 0;
        stream(r, total, [&](uint32_t p, uint32_t n) { return p == 0 && n < hold ? dc : 0.f; },
               [&](uint32_t n, float, float, float gr) {
                   if (n == hold - 1) settled = gr;
                   if (n >= hold && !fall && gr <= .368 * settled) fall = n - hold;
               });
        REQUIRE(settled > .3f);
        REQUIRE(std::fabs(1000. * fall / rate - 100.) <= 10. + 1000. / rate);
    }
}

void test_sidechain_and_link() {
    for (double rate : kRates) {
        // Quiet main, loud sidechain: the sidechain drives detection.
        Rig r(rate);
        r.connect(0);
        r.connect(2);
        float gr_loud = 0, gr_quiet = 0, ratio_seen = 0;
        auto quiet = sine(r, lin(-50)), loud = sine(r, lin(-3));
        const uint32_t total = samples(r, .6);
        stream(r, total, [&](uint32_t p, uint32_t n) { return p == 0 ? quiet(p, n) : p == 2 ? loud(p, n) : 0.f; },
               [&](uint32_t n, float l, float, float gr) {
                   if (n == total - 1) gr_loud = gr;
                   if (n > total / 2) ratio_seen = std::max(ratio_seen, std::fabs(l));
               });
        REQUIRE(gr_loud > .3f);
        REQUIRE(ratio_seen < lin(-50) * .6);
        // Loud main, quiet sidechain: no reduction at all.
        Rig q(rate);
        q.connect(0);
        q.connect(2);
        stream(q, total, [&](uint32_t p, uint32_t n) { return p == 0 ? loud(p, n) : p == 2 ? quiet(p, n) : 0.f; },
               [&](uint32_t, float, float, float gr) { gr_quiet = std::max(gr_quiet, gr); });
        REQUIRE(gr_quiet == 0.f);
        // Link: a loud left and a quiet right get the same gain; right normalled to left when unpatched.
        Rig k(rate);
        k.connect(0);
        k.connect(1);
        int linked = 0;
        stream(k, total, [&](uint32_t p, uint32_t n) { return p == 0 ? loud(p, n) : p == 1 ? .05f * loud(p, n) : 0.f; },
               [](uint32_t, float, float, float) {});
        for (uint32_t i = 0; i < kBlock; ++i) {
            if (std::fabs(k.in(0, i)) > .1f && std::fabs(k.in(1, i)) > 1e-4f) {
                const double gl = k.out(0, i) / k.in(0, i), gr = k.out(1, i) / k.in(1, i);
                REQUIRE(gl < .99 && std::fabs(gl - gr) < 1e-5);
                ++linked;
            }
        }
        REQUIRE(linked > 10);
        Rig m(rate);
        m.connect(0);
        stream(m, total, [&](uint32_t p, uint32_t n) { return p == 0 ? loud(p, n) : 0.f; }, [&](uint32_t, float l, float rr, float) { REQUIRE(l == rr); });
    }
}

void test_gain_reduction_matches_gain() {
    for (double rate : kRates)
        for (float makeup : {0.f, 6.f}) {
            Rig r(rate);
            r.connect(0);
            r.values[MKP] = makeup;
            auto g = sine(r, lin(-6));
            const uint32_t total = samples(r, .5);
            int checked = 0;
            stream(r, total, [&](uint32_t p, uint32_t n) { return p == 0 ? g(p, n) : 0.f; },
                   [&](uint32_t n, float l, float, float gr) {
                       const double x = g(0, n);
                       if (n > total / 2 && std::fabs(x) > .2) {
                           REQUIRE(gr > 0.f && gr < 1.f);
                           const double expect = lin(makeup - 24. * gr);
                           REQUIRE(std::fabs(l / x - expect) < 1e-4 * expect);
                           ++checked;
                       }
                   });
            REQUIRE(checked > 100);
        }
    // Beyond 24 dB of reduction the CV output clamps at 1.
    Rig r;
    r.connect(0);
    r.values[THR] = -60.f;
    r.values[RAT] = 20.f;
    r.values[ATK] = .1f;
    float gr = 0;
    stream(r, 4 * kBlock, [&](uint32_t p, uint32_t) { return p == 0 ? .9f : 0.f; }, [&](uint32_t, float, float, float v) { gr = v; });
    REQUIRE(gr == 1.f);
}

void test_mix_and_smoothing() {
    for (double rate : kRates) {
        Rig r(rate);
        r.connect(0);
        r.values[MIXP] = 0.f;
        auto g = sine(r, .5);
        stream(r, 2 * kBlock, [&](uint32_t p, uint32_t n) { return p == 0 ? g(p, n) : 0.f; },
               [&](uint32_t n, float l, float rr, float) { REQUIRE(l == g(0, n) && rr == l); });
        // A parameter jump at a block boundary must glide: no step near the full change.
        for (int which : {MKP, MIXP, THR}) {
            Rig s(rate);
            s.connect(0);
            if (which == MIXP) s.values[MIXP] = 0.f;
            if (which == THR) s.values[THR] = 0.f;
            const uint32_t half = samples(s, .3);
            float prev = 0, biggest = 0, first = 0, last = 0;
            bool have = false;
            stream(s, half * 2, [&](uint32_t p, uint32_t) { return p == 0 ? .5f : 0.f; },
                   [&](uint32_t n, float l, float, float) {
                       if (n == half - 1) { s.values[which] = which == MKP ? 24.f : which == MIXP ? 1.f : -60.f; first = l; }
                       if (have && n >= half) biggest = std::max(biggest, std::fabs(l - prev));
                       prev = l; have = true; last = l;
                   }, 1);
            const float change = std::fabs(last - first);
            REQUIRE(change > .1f);
            REQUIRE(biggest < .05f * change);
        }
    }
}

void test_block_invariance_reset_constant() {
    for (double rate : kRates) {
        const uint32_t total = 3000;
        float *ref = new float[total * 3];
        auto noise = [&](uint32_t, uint32_t n) { return .9f * std::sin(.013f * float(n) * float(n % 7 + 1)) * (n % 997 < 500 ? 1.f : .05f); };
        auto run = [&](uint32_t block, bool with_reset, float *dst) {
            Rig r(rate);
            r.connect(0);
            r.connect(1);
            r.connect(2);
            if (with_reset) {
                stream(r, 700, noise, [](uint32_t, float, float, float) {}, block);
                r.reset();
            }
            r.ctx.frame_position = 0;
            // Samples are indexed from 0 again after a reset.
            stream(r, total, noise, [&](uint32_t n, float l, float rr, float gr) { dst[3 * n] = l; dst[3 * n + 1] = rr; dst[3 * n + 2] = gr; }, block);
        };
        run(kBlock, false, ref);
        float *other = new float[total * 3];
        for (uint32_t block : {1u, 7u, 64u, 333u}) {
            run(block, false, other);
            REQUIRE(std::memcmp(ref, other, total * 3 * sizeof(float)) == 0);
        }
        run(kBlock, true, other); // reset restores the exact start state
        REQUIRE(std::memcmp(ref, other, total * 3 * sizeof(float)) == 0);
        delete[] other;
        delete[] ref;
        // CONSTANT inputs read element 0 only and give the same result as a full array of that value.
        Rig a(rate), b(rate);
        a.connect(0);
        a.inputs[0].flags = WS2_CONNECTED | WS2_CONSTANT;
        b.connect(0);
        for (uint32_t i = 0; i < kBlock; ++i) b.in(0, i) = .7f;
        a.in(0, 0) = .7f;
        for (uint32_t i = 1; i < kBlock; ++i) a.in(0, i) = 99.f;
        for (int rep = 0; rep < 3; ++rep) {
            a.run(kBlock);
            b.run(kBlock);
            for (uint32_t i = 0; i < kBlock; ++i)
                for (uint32_t p = 0; p < OUT; ++p) REQUIRE(a.out(p, i) == b.out(p, i));
        }
    }
}

void test_extremes() {
    for (double rate : kRates) {
        const float nan = std::nanf(""), inf = INFINITY;
        const float bad[] = {nan, inf, -inf, 1e30f, -1e38f, 1e-40f, 0.f};
        uint32_t seed = 5;
        Rig r(rate);
        r.connect(0);
        r.connect(1);
        r.connect(2);
        auto noisy = [&](uint32_t p, uint32_t n) {
            seed = seed * 1664525u + 1013904223u;
            if (n % 11 == uint32_t(p)) return bad[(seed >> 16) % 7];
            return float(seed >> 8) / 8388608.f - 1.f;
        };
        auto finite_all = [](uint32_t, float l, float rr, float gr) {
            REQUIRE(std::isfinite(l) && std::isfinite(rr) && std::isfinite(gr) && gr >= 0.f && gr <= 1.f);
        };
        // Every combination of parameter minima and maxima.
        for (uint32_t mask = 0; mask < (1u << PARAMS); ++mask) {
            for (uint32_t p = 0; p < PARAMS; ++p) r.values[p] = (mask >> p & 1) ? Mod::params[p].maximum : Mod::params[p].minimum;
            stream(r, 256, noisy, finite_all, 128);
        }
        // Recovery: after bad input and reset the output equals a fresh instance's.
        r.reset();
        for (uint32_t p = 0; p < PARAMS; ++p) r.values[p] = Mod::params[p].initial;
        Rig fresh(rate);
        fresh.connect(0);
        fresh.connect(1);
        fresh.connect(2);
        auto g = sine(r, .5);
        for (uint32_t i = 0; i < kBlock; ++i) { r.in(0, i) = fresh.in(0, i) = g(0, i); r.in(1, i) = fresh.in(1, i) = .1f * g(0, i); r.in(2, i) = fresh.in(2, i) = 0; }
        r.run(kBlock);
        fresh.run(kBlock);
        for (uint32_t i = 0; i < kBlock; ++i)
            for (uint32_t p = 0; p < OUT; ++p) REQUIRE(r.out(p, i) == fresh.out(p, i));
        // Unpatched everything: silence in, silence out.
        Rig quiet(rate);
        quiet.run(kBlock);
        for (uint32_t i = 0; i < kBlock; ++i)
            for (uint32_t p = 0; p < OUT; ++p) REQUIRE(quiet.out(p, i) == 0.f);
    }
}
} // namespace

int main() {
    test_descriptor();
    test_static_curve();
    test_ratio_one_identity();
    test_attack_and_release_times();
    test_sidechain_and_link();
    test_gain_reduction_matches_gain();
    test_mix_and_smoothing();
    test_block_invariance_reset_constant();
    test_extremes();
    std::puts("Compressor: descriptor, 0038 3.2 rows, matrix at 44.1/48/96/192 kHz, no allocations PASS");
}

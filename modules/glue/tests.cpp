// SPDX-License-Identifier: GPL-3.0-only
// Glue tests: descriptor, static curve (independent reference), timing, Auto release, sidechain and HPF, range,
// colour, passthrough cases, smoothing, block-size invariance, reset, CONSTANT inputs, extremes, readout,
// no allocation; at 44.1, 48, 96 and 192 kHz.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <memory>

namespace {
using Mod = glue::Glue;
constexpr uint32_t kBlock = 512, IN = 3, OUT = 3, PARAMS = 10;
constexpr double kRates[4] = {44100., 48000., 96000., 192000.};
enum P { THR, RAT, ATK, REL, MKP, MIXP, HPF, RNG, COL, VOI };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE, kStep = WS2_STEPPED | WS2_MODULATABLE | WS2_AUTOMATABLE;
struct PortExpect { const char *id; uint32_t hint, poly; const char *pair; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {{"left", WS2_AUDIO, WS2_SUM, "stereo"}, {"right", WS2_AUDIO, WS2_SUM, "stereo"},
                                {"sidechain", WS2_AUDIO, WS2_SUM, nullptr}};
constexpr PortExpect kOut[OUT] = {{"left", WS2_AUDIO, WS2_POLY, "stereo"}, {"right", WS2_AUDIO, WS2_POLY, "stereo"},
                                  {"gain_reduction", WS2_CV_UNI, WS2_POLY, nullptr}};
constexpr ParamExpect kParams[PARAMS] = {
    {"threshold", -40.f, 0.f, -16.f, WS2_LINEAR, 0.f, kMod}, {"ratio", 0.f, 5.f, 3.f, WS2_LINEAR, 1.f, kStep},
    {"attack", 0.f, 5.f, 4.f, WS2_LINEAR, 1.f, kStep},       {"release", 0.f, 4.f, 4.f, WS2_LINEAR, 1.f, kStep},
    {"makeup", -12.f, 24.f, 0.f, WS2_LINEAR, 0.f, kMod},     {"mix", 0.f, 1.f, 1.f, WS2_LINEAR, 0.f, kMod},
    {"sc_hpf", 20.f, 500.f, 20.f, WS2_LOG, 0.f, kMod},       {"range", 1.f, 40.f, 40.f, WS2_LINEAR, 0.f, kMod},
    {"colour", 0.f, 1.f, .25f, WS2_LINEAR, 0.f, kMod},       {"voice", 0.f, 1.f, 0.f, WS2_LINEAR, 1.f, kStep}};
// Choices, written independently of dsp.h.
constexpr double kRatio[6] = {1, 1.5, 2, 4, 10, 20};
constexpr double kAttackMs[6] = {.1, .3, 1, 3, 10, 30};
constexpr double kReleaseMs[4] = {100, 300, 600, 1200};
struct Voice { double beta, knee; };
constexpr Voice kVoice[2] = {{.7, 6.}, {0., 1.}};

void same_pair(const char *a, const char *b) {
    REQUIRE((a == nullptr) == (b == nullptr));
    if (a) REQUIRE(std::strcmp(a, b) == 0);
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.glue") == 0 && std::strcmp(d->name, "Glue") == 0 && d->version == 1);
    REQUIRE(d->input_count == IN && d->output_count == OUT && d->param_count == PARAMS && d->readout_count == 1);
    for (uint32_t i = 0; i < IN; ++i) {
        REQUIRE(std::strcmp(d->inputs[i].id, kIn[i].id) == 0 && d->inputs[i].hint == kIn[i].hint && d->inputs[i].poly == kIn[i].poly);
        REQUIRE(d->inputs[i].unpatched_value == 0.f);
        same_pair(d->inputs[i].stereo_pair, kIn[i].pair);
    }
    for (uint32_t i = 0; i < OUT; ++i) {
        REQUIRE(std::strcmp(d->outputs[i].id, kOut[i].id) == 0 && d->outputs[i].hint == kOut[i].hint && d->outputs[i].poly == kOut[i].poly);
        same_pair(d->outputs[i].stereo_pair, kOut[i].pair);
    }
    for (uint32_t i = 0; i < PARAMS; ++i) {
        const auto &p = d->params[i];
        REQUIRE(std::strcmp(p.id, kParams[i].id) == 0 && p.legacy_index == i);
        REQUIRE(p.minimum == kParams[i].minimum && p.maximum == kParams[i].maximum && p.initial == kParams[i].initial);
        REQUIRE(p.taper == kParams[i].taper && p.step == kParams[i].step && p.flags == kParams[i].flags);
    }
    REQUIRE(std::strcmp(d->readouts[0].id, "gr") == 0 && d->readouts[0].hint == 1 && d->readouts[0].maximum == 24.f);
}

double db(double v) { return 20 * std::log10(v); }
double lin(double d) { return std::pow(10., d / 20); }

// Settled reduction (dB) for a detector level, by bisection on r = k * K(x - beta*r - t), k = S / (1 - beta*S).
double ref_reduction(double x, double t, double ratio, double knee, double beta) {
    const double s = 1 - 1 / ratio;
    if (s <= 0) return 0;
    const double k = s / (1 - beta * s);
    auto K = [knee](double o) {
        if (knee < 1e-9) return o > 0 ? o : 0.;
        if (2 * o <= -knee) return 0.;
        if (2 * o >= knee) return o;
        return (o + knee / 2) * (o + knee / 2) / (2 * knee);
    };
    double lo = 0, hi = 400;
    for (int i = 0; i < 200; ++i) {
        const double m = .5 * (lo + hi);
        (m - k * K(x - beta * m - t) > 0 ? hi : lo) = m;
    }
    return .5 * (lo + hi);
}

struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    struct Data { float input[IN][kBlock]{}; float output[OUT][kBlock]{}; };
    std::unique_ptr<Data> data = std::make_unique<Data>();
    const float *input_rows[IN]{};
    float *output_rows[OUT]{};
    ws2_signal inputs[IN]{};
    ws2_signal_out outputs[OUT]{};
    float values[PARAMS]{}, readouts[1]{};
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
        ctx.readout_count = 1;
        ctx.readouts = readouts;
    }
    ~Rig() { descriptor->destroy(state); }
    void connect(uint32_t port) { inputs[port].flags = WS2_CONNECTED; }
    void clean() { values[COL] = 0.f; } // most behaviour tests look at the compressor alone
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
double tone(double rate, double amp, double hz, uint32_t n) { return amp * std::sin(2 * 3.14159265358979 * hz * double(n) / rate); }

void test_static_curve() {
    for (double rate : kRates)
        for (int voice = 0; voice < 2; ++voice)
            for (int ri : {2, 3, 5})
                for (int level = -40; level <= 0; level += 5) {
                    Rig r(rate);
                    r.connect(0);
                    r.clean();
                    r.values[THR] = -20.f;
                    r.values[RAT] = float(ri);
                    r.values[VOI] = float(voice);
                    r.values[ATK] = 2.f;
                    r.values[REL] = 1.f;
                    const double amp = lin(level);
                    double peak_in = 0, peak_out = 0;
                    const uint32_t total = samples(r, .7), tail = total - samples(r, .1);
                    stream(r, total, [&](uint32_t p, uint32_t n) { return p == 0 ? float(tone(rate, amp, 997, n)) : 0.f; },
                           [&](uint32_t n, float l, float, float) {
                               if (n >= tail) {
                                   peak_out = std::max(peak_out, double(std::fabs(l)));
                                   peak_in = std::max(peak_in, std::fabs(tone(rate, amp, 997, n)));
                               }
                           });
                    const double expected = -ref_reduction(level, -20, kRatio[ri], kVoice[voice].knee, kVoice[voice].beta);
                    REQUIRE(std::fabs(db(peak_out / peak_in) - expected) < .25);
                }
}

void test_passthrough() {
    for (double rate : kRates)
        for (int voice = 0; voice < 2; ++voice) {
            uint32_t seed = 1;
            auto noise = [&](uint32_t, uint32_t) { seed = seed * 1664525u + 1013904223u; return float(seed >> 8) / 8388608.f - 1.f; };
            // Ratio 1, colour 0, makeup 0: the output is the input.
            Rig r(rate);
            r.connect(0);
            r.connect(1);
            r.clean();
            r.values[RAT] = 0.f;
            r.values[THR] = -40.f;
            r.values[RNG] = 1.f; // the smallest range must not bend a zero reduction
            r.values[VOI] = float(voice);
            stream(r, 4 * kBlock, noise, [&](uint32_t, float, float, float gr) { REQUIRE(gr == 0.f); });
            for (uint32_t i = 0; i < kBlock; ++i) REQUIRE(r.out(0, i) == r.in(0, i) && r.out(1, i) == r.in(1, i));
            // Mix 0: the output is the dry input whatever else is set.
            Rig m(rate);
            m.connect(0);
            m.connect(1);
            m.values[MIXP] = 0.f;
            m.values[THR] = -40.f;
            m.values[RAT] = 5.f;
            m.values[COL] = 1.f;
            m.values[MKP] = 24.f;
            m.values[VOI] = float(voice);
            stream(m, 4 * kBlock, noise, [](uint32_t, float, float, float) {});
            for (uint32_t i = 0; i < kBlock; ++i) REQUIRE(m.out(0, i) == m.in(0, i) && m.out(1, i) == m.in(1, i));
        }
}

void test_attack_and_release_times() {
    for (double rate : kRates)
        for (int voice = 0; voice < 2; ++voice) {
            for (int ai : {3, 4, 5}) {
                Rig r(rate);
                r.connect(0);
                r.clean();
                r.values[VOI] = float(voice);
                r.values[ATK] = float(ai);
                r.values[REL] = 0.f;
                r.values[THR] = -30.f;
                r.values[RAT] = 3.f;
                const double final_gr = ref_reduction(-10, -30, 4, kVoice[voice].knee, kVoice[voice].beta) / 24;
                // A 997 Hz burst (peak -10 dBFS): the detector holds its crests, so the first crest (0.25 ms) starts the step.
                uint32_t rise = 0;
                stream(r, samples(r, .3), [&](uint32_t p, uint32_t n) { return p == 0 ? float(tone(rate, lin(-10), 997, n)) : 0.f; },
                       [&](uint32_t n, float, float, float gr) { if (!rise && gr >= .632 * final_gr) rise = n; });
                const double ms = 1000. * rise / rate;
                REQUIRE(std::fabs(ms - kAttackMs[ai]) <= .1 * kAttackMs[ai] + .3);
            }
            for (int reli = 0; reli < 4; ++reli) {
                Rig r(rate);
                r.connect(0);
                r.clean();
                r.values[VOI] = float(voice);
                r.values[ATK] = 0.f;
                r.values[REL] = float(reli);
                r.values[THR] = -30.f;
                r.values[RAT] = 3.f;
                const uint32_t hold = samples(r, .3), total = hold + samples(r, 1.6);
                float settled = 0;
                uint32_t fall = 0;
                stream(r, total, [&](uint32_t p, uint32_t n) { return p == 0 && n < hold ? float(tone(rate, lin(-10), 997, n)) : 0.f; },
                       [&](uint32_t n, float, float, float gr) {
                           if (n == hold - 1) settled = gr;
                           if (n >= hold && !fall && gr <= .368 * settled) fall = n - hold;
                       });
                REQUIRE(settled > .5f);
                REQUIRE(std::fabs(1000. * fall / rate - kReleaseMs[reli]) <= .05 * kReleaseMs[reli] + 2000. / rate);
            }
        }
}

// Auto release: a short burst lets go quickly, a sustained one slowly (the slow path has charged).
void test_auto_release_depends_on_material() {
    for (double rate : kRates)
        for (int voice = 0; voice < 2; ++voice) {
            double release_ms[2]{};
            const double bursts[2] = {.03, 2.0};
            for (int b = 0; b < 2; ++b) {
                Rig r(rate);
                r.connect(0);
                r.clean();
                r.values[VOI] = float(voice);
                r.values[ATK] = 0.f;
                r.values[REL] = 4.f;
                r.values[THR] = -30.f;
                r.values[RAT] = 3.f;
                const uint32_t hold = samples(r, bursts[b]), total = hold + samples(r, 4.);
                float settled = 0;
                uint32_t fall = 0;
                stream(r, total, [&](uint32_t p, uint32_t n) { return p == 0 && n < hold ? float(tone(rate, lin(-10), 997, n)) : 0.f; },
                       [&](uint32_t n, float, float, float gr) {
                           if (n == hold - 1) settled = gr;
                           if (n >= hold && !fall && gr <= .368 * settled) fall = n - hold;
                       });
                REQUIRE(settled > .5f && fall > 0);
                release_ms[b] = 1000. * fall / rate;
            }
            REQUIRE(release_ms[0] < (voice ? 80. : 180.));
            REQUIRE(release_ms[1] > (voice ? 350. : 1200.));
        }
}

void test_sidechain_link_and_hpf() {
    for (double rate : kRates) {
        // A loud sidechain drives a quiet main; a quiet sidechain leaves a loud main alone.
        float gr_loud = 0, gr_quiet = 0;
        {
            Rig r(rate);
            r.connect(0);
            r.connect(2);
            r.clean();
            stream(r, samples(r, .5), [&](uint32_t p, uint32_t n) { return float(p == 0 ? tone(rate, lin(-50), 997, n) : p == 2 ? tone(rate, lin(-3), 997, n) : 0.); },
                   [&](uint32_t, float, float, float gr) { gr_loud = gr; });
            Rig q(rate);
            q.connect(0);
            q.connect(2);
            q.clean();
            stream(q, samples(q, .5), [&](uint32_t p, uint32_t n) { return float(p == 0 ? tone(rate, lin(-3), 997, n) : p == 2 ? tone(rate, lin(-50), 997, n) : 0.); },
                   [&](uint32_t, float, float, float gr) { gr_quiet = std::max(gr_quiet, gr); });
        }
        REQUIRE(gr_loud > .2f && gr_quiet == 0.f);
        // Link: one gain for both sides; unpatched right reads left.
        Rig k(rate);
        k.connect(0);
        k.connect(1);
        k.clean();
        stream(k, samples(k, .5), [&](uint32_t p, uint32_t n) { return float(p == 0 ? tone(rate, lin(-3), 997, n) : p == 1 ? .05 * tone(rate, lin(-3), 997, n) : 0.); },
               [](uint32_t, float, float, float) {});
        int linked = 0;
        for (uint32_t i = 0; i < kBlock; ++i)
            if (std::fabs(k.in(0, i)) > .1f) {
                const double gl = k.out(0, i) / k.in(0, i), gr = k.out(1, i) / k.in(1, i);
                REQUIRE(gl < .9 && std::fabs(gl - gr) < 1e-4);
                ++linked;
            }
        REQUIRE(linked > 10);
        Rig m(rate);
        m.connect(0);
        stream(m, samples(m, .2), [&](uint32_t p, uint32_t n) { return p == 0 ? float(tone(rate, .5, 997, n)) : 0.f; },
               [&](uint32_t, float l, float rr, float) { REQUIRE(l == rr); });
        // The sidechain HPF at 500 Hz ignores a 40 Hz tone that compresses hard at 20 Hz.
        float gr_at[2]{};
        for (int h = 0; h < 2; ++h) {
            Rig f(rate);
            f.connect(0);
            f.clean();
            f.values[HPF] = h ? 500.f : 20.f;
            f.values[THR] = -20.f;
            stream(f, samples(f, .6), [&](uint32_t p, uint32_t n) { return p == 0 ? float(tone(rate, .7, 40, n)) : 0.f; },
                   [&](uint32_t, float, float, float gr) { gr_at[h] = gr; });
        }
        REQUIRE(gr_at[0] > .3f && gr_at[1] < .05f);
    }
}

void test_range_cv_and_readout() {
    for (double rate : kRates) {
        // Range caps the reduction (3 dB soft corner); the CV and the readout report what is applied.
        Rig r(rate);
        r.connect(0);
        r.clean();
        r.values[THR] = -40.f;
        r.values[RAT] = 5.f;
        r.values[ATK] = 0.f;
        r.values[RNG] = 6.f;
        float worst = 0;
        float last_gr = 0;
        stream(r, samples(r, .5), [&](uint32_t p, uint32_t n) { return p == 0 ? float(tone(rate, .9, 997, n)) : 0.f; },
               [&](uint32_t, float, float, float gr) { worst = std::max(worst, gr * 24.f); last_gr = gr * 24.f; });
        REQUIRE(worst <= 6.001f && worst > 5.9f);
        REQUIRE(std::fabs(r.readouts[0] - last_gr) < .01f);
        const float x_last = float(tone(rate, .9, 997, samples(r, .5) - 1));
        REQUIRE(std::fabs(r.out(0, (samples(r, .5) - 1) % kBlock) - x_last * lin(-last_gr)) < 1e-4);
        // The CV matches the gain actually applied, with makeup on top.
        for (float makeup : {0.f, 6.f}) {
            Rig g(rate);
            g.connect(0);
            g.clean();
            g.values[MKP] = makeup;
            const uint32_t total = samples(g, .4);
            int checked = 0;
            stream(g, total, [&](uint32_t p, uint32_t n) { return p == 0 ? float(tone(rate, .5, 997, n)) : 0.f; },
                   [&](uint32_t n, float l, float, float gr) {
                       const double x = float(tone(rate, .5, 997, n));
                       if (n > total / 2 && std::fabs(x) > .2) {
                           REQUIRE(gr > 0.f && gr < 1.f);
                           REQUIRE(std::fabs(l / x - lin(makeup - 24. * gr)) < 1e-4 * lin(makeup));
                           ++checked;
                       }
                   });
            REQUIRE(checked > 100);
            // Readout = block maximum of the applied reduction (dB).
            float block_max = 0;
            for (uint32_t i = 0; i < kBlock; ++i) block_max = std::max(block_max, g.out(2, i) * 24.f);
            REQUIRE(std::fabs(g.readouts[0] - block_max) < 1e-3f);
        }
    }
}

// Goertzel magnitude of one frequency.
double magnitude(const float *x, uint32_t n, double hz, double rate) {
    const double w = 2 * 3.14159265358979 * hz / rate, c = 2 * std::cos(w);
    double s1 = 0, s2 = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const double s = x[i] * (.5 - .5 * std::cos(2 * 3.14159265358979 * i / n)) + c * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    return std::sqrt(s1 * s1 + s2 * s2 - c * s1 * s2);
}

void test_colour() {
    for (double rate : kRates) {
        // Harmonics appear with colour and grow with gain reduction; even harmonics from the asymmetry.
        double h2[3]{}, h3[3]{};
        const float thresholds[3] = {-10.f, -10.f, -18.f}; // about 3 dB and 9 dB of reduction
        static float buf[1 << 15];
        for (int c = 0; c < 3; ++c) {
            Rig r(rate);
            r.connect(0);
            r.values[COL] = c == 0 ? 0.f : .6f;
            r.values[THR] = thresholds[c];
            r.values[RAT] = 3.f;
            r.values[REL] = 3.f;
            const uint32_t total = samples(r, .5), n = 1 << 14;
            stream(r, total, [&](uint32_t p, uint32_t i) { return p == 0 ? float(tone(rate, .5, 375, i)) : 0.f; },
                   [&](uint32_t i, float l, float, float) { if (i >= total - n) buf[i - (total - n)] = l; });
            const double f = magnitude(buf, n, 375, rate);
            h2[c] = magnitude(buf, n, 750, rate) / f;
            h3[c] = magnitude(buf, n, 1125, rate) / f;
        }
        REQUIRE(h2[0] < 1e-4 && h3[0] < 1e-3);           // colour 0: only gain-ripple residue
        REQUIRE(h2[1] > 1e-3 && h3[1] > 1e-3);           // colour on: audible 2nd and 3rd
        REQUIRE(h2[2] > h2[1] && h3[2] > h3[1]);         // more reduction, more colour
    }
}

// A parameter step must glide: right after the step, no sample-to-sample jump of a 60 Hz tone's output exceeds
// 1.1 x the larger of the settled jumps before and after the change.
void test_smoothing() {
    for (double rate : kRates)
        for (int which : {THR, MKP, MIXP, COL, RNG, VOI, HPF}) {
            Rig s(rate);
            s.connect(0);
            if (which != COL && which != VOI) s.clean();
            s.values[RAT] = 4.f;
            s.values[ATK] = 4.f;
            s.values[REL] = 3.f;
            float to = 0.f;
            switch (which) {
            case THR: s.values[THR] = 0.f; to = -40.f; break;
            case MKP: to = 24.f; break;
            case MIXP: s.values[MIXP] = 0.f; to = 1.f; break;
            case COL: s.values[COL] = 0.f; to = 1.f; break;
            case RNG: s.values[THR] = -40.f; to = 1.f; break;
            case VOI: s.values[THR] = -30.f; to = 1.f; break;
            default: s.values[THR] = -30.f; to = 500.f; break;
            }
            const uint32_t half = samples(s, .6), settle = samples(s, .2), window = samples(s, .05);
            float prev = 0, before = 0, during = 0, after = 0;
            stream(s, half * 2, [&](uint32_t p, uint32_t n) { return p == 0 ? float(tone(rate, .5, 60, n)) : 0.f; },
                   [&](uint32_t n, float l, float, float) {
                       if (n == half - 1) s.values[which] = to;
                       const float step = std::fabs(l - prev);
                       prev = l;
                       if (n > settle && n < half) before = std::max(before, step);
                       if (n >= half && n < half + window) during = std::max(during, step);
                       if (n >= 2 * half - settle) after = std::max(after, step);
                   }, 1);
            REQUIRE(before > 0.f && after > 0.f);
            if (!(during <= 1.1f * std::max(before, after))) std::fprintf(stderr, "param %d rate %g: before %g during %g after %g\n", which, rate, before, during, after);
            REQUIRE(during <= 1.1f * std::max(before, after));
        }
}

void test_block_invariance_reset_constant() {
    for (double rate : kRates)
        for (int voice = 0; voice < 2; ++voice) {
            const uint32_t total = 3000;
            std::unique_ptr<float[]> ref(new float[total * 3]), other(new float[total * 3]);
            auto noise = [&](uint32_t p, uint32_t n) { return .9f * std::sin(.013f * float(n) * float(n % 7 + 1 + p)) * (n % 997 < 500 ? 1.f : .05f); };
            float last_readout = 0;
            auto run = [&](uint32_t block, bool with_reset, float *dst) {
                Rig r(rate);
                r.connect(0);
                r.connect(1);
                r.connect(2);
                r.values[COL] = .7f;
                r.values[VOI] = float(voice);
                r.values[THR] = -30.f;
                r.values[HPF] = 120.f;
                if (with_reset) {
                    stream(r, 700, noise, [](uint32_t, float, float, float) {}, block);
                    r.reset();
                }
                r.ctx.frame_position = 0;
                stream(r, total, noise, [&](uint32_t n, float l, float rr, float gr) { dst[3 * n] = l; dst[3 * n + 1] = rr; dst[3 * n + 2] = gr; }, block);
                last_readout = r.readouts[0];
            };
            run(kBlock, false, ref.get());
            for (uint32_t block : {1u, 7u, 64u, 333u}) {
                run(block, false, other.get());
                REQUIRE(std::memcmp(ref.get(), other.get(), total * 3 * sizeof(float)) == 0);
            }
            run(kBlock, true, other.get());
            REQUIRE(std::memcmp(ref.get(), other.get(), total * 3 * sizeof(float)) == 0);
            (void)last_readout;
            // CONSTANT inputs read element 0 only.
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
        for (uint32_t mask = 0; mask < (1u << PARAMS); ++mask) {
            for (uint32_t p = 0; p < PARAMS; ++p) r.values[p] = (mask >> p & 1) ? Mod::params[p].maximum : Mod::params[p].minimum;
            stream(r, 64, noisy, finite_all, 64);
        }
        // Out-of-range and non-finite parameter values.
        for (float v : {nan, inf, -inf, 1e9f, -1e9f}) {
            for (uint32_t p = 0; p < PARAMS; ++p) r.values[p] = v;
            stream(r, 256, noisy, finite_all, 128);
        }
        // Full-scale DC and huge input with every hot setting stay finite and bounded by makeup.
        r.reset();
        for (uint32_t p = 0; p < PARAMS; ++p) r.values[p] = Mod::params[p].maximum;
        stream(r, samples(r, .2), [](uint32_t, uint32_t) { return 1.f; }, [](uint32_t, float l, float rr, float) {
            REQUIRE(std::isfinite(l) && std::fabs(l) < 40.f && std::isfinite(rr));
        });
        // Recovery: after bad input and reset the output equals a fresh instance's.
        r.reset();
        for (uint32_t p = 0; p < PARAMS; ++p) r.values[p] = Mod::params[p].initial;
        Rig fresh(rate);
        fresh.connect(0);
        fresh.connect(1);
        fresh.connect(2);
        for (uint32_t i = 0; i < kBlock; ++i) {
            r.in(0, i) = fresh.in(0, i) = float(tone(rate, .5, 997, i));
            r.in(1, i) = fresh.in(1, i) = float(tone(rate, .05, 997, i));
            r.in(2, i) = fresh.in(2, i) = 0;
        }
        r.run(kBlock);
        fresh.run(kBlock);
        for (uint32_t i = 0; i < kBlock; ++i)
            for (uint32_t p = 0; p < OUT; ++p) REQUIRE(r.out(p, i) == fresh.out(p, i));
        // Unpatched: silence in, silence out. After a loud passage, silence decays to exact zeros (no denormals).
        Rig quiet(rate);
        quiet.run(kBlock);
        for (uint32_t i = 0; i < kBlock; ++i)
            for (uint32_t p = 0; p < OUT; ++p) REQUIRE(quiet.out(p, i) == 0.f);
        Rig tail(rate);
        tail.connect(0);
        tail.values[COL] = 1.f;
        tail.values[HPF] = 300.f;
        const uint32_t loud = samples(tail, .3);
        stream(tail, loud + samples(tail, 8.), [&](uint32_t p, uint32_t n) { return p == 0 && n < loud ? float(tone(rate, .9, 50, n)) : 0.f; },
               [](uint32_t, float, float, float) {});
        for (uint32_t i = 0; i < kBlock; ++i) REQUIRE(tail.out(0, i) == 0.f && tail.out(2, i) == 0.f);
    }
}
} // namespace

int main() {
    test_descriptor();
    test_static_curve();
    test_passthrough();
    test_attack_and_release_times();
    test_auto_release_depends_on_material();
    test_sidechain_link_and_hpf();
    test_range_cv_and_readout();
    test_colour();
    test_smoothing();
    test_block_invariance_reset_constant();
    test_extremes();
    std::puts("Glue: descriptor, static curve, timing, Auto, sidechain/HPF, range, colour, passthrough, smoothing, "
              "block invariance, reset, extremes at 44.1/48/96/192 kHz, no allocations PASS");
}

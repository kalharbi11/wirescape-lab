// SPDX-License-Identifier: GPL-3.0-only
// MIX-3 (A260, 0038 section 3.3) tests: descriptor, latency, ceiling guarantee, exact delay below the ceiling,
// an independent reference model, release time, linking, extremes, reset, smoothing and no allocation.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

namespace {
using Mod = limiter::Limiter;
constexpr uint32_t kFrames = 256, IN = 2, OUT = 3, PARAMS = 3;
struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; const char *pair; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"left", WS2_AUDIO, WS2_SUM, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_SUM, 0.f, "stereo"}};
constexpr PortExpect kOut[OUT] = {
    {"left", WS2_AUDIO, WS2_POLY, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_POLY, 0.f, "stereo"},
    {"gain_reduction", WS2_CV_UNI, WS2_POLY, 0.f, nullptr}};
constexpr ParamExpect kParams[PARAMS] = {
    {"input_gain", 0.f, 24.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"ceiling", -24.f, 0.f, -0.3f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"release", 1.f, 1000.f, 50.f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)}};

void same_pair(const char *a, const char *b) {
    REQUIRE((a == nullptr) == (b == nullptr));
    if (a) REQUIRE(std::strcmp(a, b) == 0);
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.limiter") == 0);
    REQUIRE(std::strcmp(d->name, "Limiter") == 0);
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
const double kRates[4] = {44100., 48000., 96000., 192000.};
uint32_t expected_latency(double rate) { return uint32_t(std::lround(.001 * rate)); }

struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    double rate;
    struct Data {
        float input[IN][kFrames]{};
        float output[OUT][kFrames]{};
    };
    std::unique_ptr<Data> data = std::make_unique<Data>();
    const float *input_rows[IN]{};
    float *output_rows[OUT]{};
    ws2_signal inputs[IN]{};
    ws2_signal_out outputs[OUT]{};
    float values[PARAMS]{};
    const float *param_rows[PARAMS]{};
    ws2_signal params[PARAMS]{};
    float readouts[5]{};
    ws2_process ctx{};

    explicit Rig(double sample_rate = 48000) : rate(sample_rate) {
        const ws2_config cfg{sizeof(cfg), sample_rate, kFrames, 1, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < IN; ++p) {
            input_rows[p] = data->input[p];
            inputs[p] = {sizeof(ws2_signal), &input_rows[p], 1, WS2_CONNECTED};
        }
        inputs[1].flags = WS2_CONSTANT; // Right unpatched unless a test connects it.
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
        ctx.readouts = readouts;
        ctx.readout_count = 5;
    }
    ~Rig() { descriptor->destroy(state); }
    void connect_right() { inputs[1].flags = WS2_CONNECTED; }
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
    float out(uint32_t port, uint32_t frame) const { return data->output[port][frame]; }
};

// Streams a long signal through the rig in blocks of `chunk` frames and collects all three outputs.
struct Capture {
    std::vector<float> l, r, gr;
};
Capture stream(Rig &rig, const std::vector<float> &left, const std::vector<float> *right, uint32_t chunk) {
    Capture c;
    if (right) rig.connect_right();
    for (size_t at = 0; at < left.size(); at += chunk) {
        const uint32_t n = uint32_t(std::min<size_t>(chunk, left.size() - at));
        for (uint32_t i = 0; i < n; ++i) {
            rig.data->input[0][i] = left[at + i];
            rig.data->input[1][i] = right ? (*right)[at + i] : 0.f;
        }
        rig.run(n);
        for (uint32_t i = 0; i < n; ++i) {
            c.l.push_back(rig.out(0, i));
            c.r.push_back(rig.out(1, i));
            c.gr.push_back(rig.out(2, i));
        }
    }
    return c;
}
std::vector<float> sine(double rate, double hz, double amp, size_t n) {
    std::vector<float> v(n);
    for (size_t i = 0; i < n; ++i) v[i] = float(amp * std::sin(2 * kPi * hz * double(i) / rate));
    return v;
}
std::vector<float> noise(double amp, size_t n, uint32_t seed = 1) {
    std::vector<float> v(n);
    uint32_t x = seed;
    for (auto &s : v) {
        x = x * 1664525u + 1013904223u;
        s = float(amp * (double(x >> 8) / 8388608.0 - 1.0));
    }
    return v;
}
std::vector<float> impulses(double rate, double amp, size_t n) {
    std::vector<float> v(n);
    const size_t period = size_t(rate * .013) + 1;
    for (size_t i = 0; i < n; i += period) v[i] = float(i / period % 2 ? -amp : amp);
    return v;
}
double ceiling_linear(float db) { return std::pow(10.0, double(db) / 20.0); }

void test_descriptor_latency() {
    for (double rate : kRates) {
        Rig r(rate);
        REQUIRE(r.descriptor->latency_frames(r.state) == expected_latency(rate));
    }
}

// Section 3.3: with +24 dB input gain, sine, noise and impulse trains never exceed the ceiling.
void test_never_exceeds_ceiling() {
    for (double rate : kRates)
        for (float ceiling : {-.3f, -6.f, -24.f, 0.f})
            for (uint32_t kind = 0; kind < 3; ++kind) {
                Rig r(rate);
                r.values[0] = 24.f;
                r.values[1] = ceiling;
                const size_t n = size_t(rate * .25);
                const auto sig = kind == 0 ? sine(rate, 997, .9, n) : kind == 1 ? noise(.8, n, 7) : impulses(rate, .9, n);
                const auto other = noise(.5, n, 11);
                const auto cap = stream(r, sig, &other, 256);
                const double lim = ceiling_linear(ceiling);
                double peak = 0;
                for (size_t i = 0; i < n; ++i) {
                    REQUIRE(std::abs(double(cap.l[i])) <= lim);
                    REQUIRE(std::abs(double(cap.r[i])) <= lim);
                    peak = std::max(peak, std::abs(double(cap.l[i])));
                    REQUIRE(cap.gr[i] >= 0.f && cap.gr[i] <= 1.f);
                }
                REQUIRE(peak > .5 * lim); // The limiter is not just muting.
            }
}

// A signal below the ceiling comes out exactly delayed by the latency; gain_reduction is 0.
void test_exact_delay_below_ceiling() {
    for (double rate : kRates)
        for (uint32_t chunk : {1u, 17u, 256u}) {
            Rig r(rate);
            const size_t n = 2000;
            const auto left = sine(rate, 440, .7, n), right = noise(.6, n, 3);
            const auto cap = stream(r, left, &right, chunk);
            const uint32_t d = expected_latency(rate);
            for (size_t i = 0; i < n; ++i) {
                REQUIRE(cap.l[i] == (i >= d ? left[i - d] : 0.f));
                REQUIRE(cap.r[i] == (i >= d ? right[i - d] : 0.f));
                REQUIRE(cap.gr[i] == 0.f);
            }
        }
    // Right unpatched reads left (dual mono); the two outputs match exactly.
    Rig r;
    const auto left = sine(48000, 330, .5, 600);
    const auto cap = stream(r, left, nullptr, 256);
    for (size_t i = 0; i < 600; ++i) REQUIRE(cap.l[i] == cap.r[i] && cap.l[i] == (i >= 48 ? left[i - 48] : 0.f));
}

// Reference model written without reference to dsp.h: brute-force minimum, direct average, plain arithmetic.
std::vector<double> reference(double rate, const std::vector<float> &l, const std::vector<float> &r, double gain_db,
                              double ceiling_db, double release_ms, std::vector<double> &applied_out, std::vector<double> &out_r) {
    const size_t n = l.size();
    const size_t d = size_t(std::lround(.001 * rate)), win = d + 1;
    const double g = std::pow(10.0, gain_db / 20), c = std::pow(10.0, ceiling_db / 20);
    const double coef = std::exp(-1.0 / (release_ms * .001 * rate));
    std::vector<double> xl(n), xr(n), need(n), e(n);
    for (size_t i = 0; i < n; ++i) {
        xl[i] = double(l[i]) * g;
        xr[i] = double(r[i]) * g;
        const double peak = std::max(std::abs(xl[i]), std::abs(xr[i]));
        need[i] = peak > c ? c / peak : 1.0;
    }
    double prev = 1.0;
    for (size_t i = 0; i < n; ++i) {
        double m = 1.0;
        for (size_t k = 0; k < win && k <= i; ++k) m = std::min(m, need[i - k]);
        prev = m < prev ? m : m + coef * (prev - m);
        e[i] = prev;
    }
    std::vector<double> out(n);
    applied_out.assign(n, 1.0);
    out_r.assign(n, 0.0);
    for (size_t i = 0; i < n; ++i) {
        double sum = 0;
        for (size_t k = 0; k < win; ++k) sum += k <= i ? e[i - k] : 1.0;
        const double s = sum / double(win);
        applied_out[i] = s;
        out[i] = i >= d ? xl[i - d] * s : 0.0;
        out_r[i] = i >= d ? xr[i - d] * s : 0.0;
    }
    return out;
}
void test_reference_model() {
    for (double rate : kRates)
        for (uint32_t kind = 0; kind < 3; ++kind) {
            Rig r(rate);
            r.values[0] = 18.f;
            r.values[1] = -4.f;
            r.values[2] = 8.f;
            const size_t n = size_t(rate * .15);
            const auto left = kind == 0 ? sine(rate, 523, .8, n) : kind == 1 ? noise(.7, n, 5) : impulses(rate, .6, n);
            const auto right = noise(.3, n, 9);
            const auto cap = stream(r, left, &right, 100);
            std::vector<double> applied, out_r;
            const auto ref = reference(rate, left, right, 18, -4, 8, applied, out_r);
            for (size_t i = 0; i < n; ++i) {
                REQUIRE(std::abs(double(cap.l[i]) - ref[i]) < 2e-6);
                REQUIRE(std::abs(double(cap.r[i]) - out_r[i]) < 2e-6);
                const double gr = applied[i] < 1 ? std::min(1.0, -20 * std::log10(applied[i]) / 24) : 0.0;
                REQUIRE(std::abs(double(cap.gr[i]) - gr) < 1e-5);
            }
        }
}

// Analytic settled level: a constant input above the ceiling is held at the ceiling.
void test_settled_ceiling_and_gr() {
    for (double rate : kRates) {
        Rig r(rate);
        r.values[0] = 24.f;
        r.values[1] = -6.f;
        const std::vector<float> dc(size_t(rate * .5), .5f);
        const auto cap = stream(r, dc, nullptr, 256);
        const double c = ceiling_linear(-6.f);
        REQUIRE(std::abs(double(cap.l.back()) - c) < 1e-5);
        const double expected_gr = 20 * std::log10(.5 * std::pow(10.0, 24 / 20.0) / c) / 24;
        REQUIRE(std::abs(double(cap.gr.back()) - expected_gr) < 1e-4);
        // Gain reduction clamps at 1 (24 dB) when more is needed.
        Rig deep(rate);
        deep.values[0] = 24.f;
        deep.values[1] = -24.f;
        const auto deep_cap = stream(deep, std::vector<float>(size_t(rate * .2), 1.f), nullptr, 256);
        REQUIRE(deep_cap.gr.back() == 1.f);
        for (float v : deep_cap.l) REQUIRE(std::abs(double(v)) <= ceiling_linear(-24.f));
    }
}

// Release: after a loud section, the reduction decays with time constant `release`.
void test_release_time() {
    for (double rate : kRates)
        for (float release : {20.f, 100.f, 400.f}) {
            Rig r(rate);
            r.values[1] = -12.f;
            r.values[2] = release;
            const size_t loud = size_t(rate * 1.2), quiet = size_t(rate * 3);
            std::vector<float> sig(loud, 1.f);
            sig.insert(sig.end(), quiet, .05f);
            const auto cap = stream(r, sig, nullptr, 256);
            const double start = 1.0 - ceiling_linear(-12.f);                // settled reduction (linear)
            const double target = start / std::exp(1.0);
            size_t at = loud + expected_latency(rate); // output of the first quiet sample
            while (at < sig.size() && 1.0 - (double(cap.l[at]) / (.05 * 1.0)) > target) ++at;
            // 1 - applied gain, read from the output (input .05 delayed): applied = out / .05.
            const double measured_ms = double(at - loud - expected_latency(rate)) / rate * 1000.0;
            REQUIRE(measured_ms > .9 * release - 1.5 && measured_ms < 1.1 * release + 1.5);
        }
}

// Both channels share one gain; a quiet right channel is reduced by a loud left.
void test_linked() {
    Rig r;
    r.values[1] = -6.f;
    std::vector<float> left(4000, 0.f), right(4000, .1f);
    for (size_t i = 1000; i < 1200; ++i) left[i] = 2.f;
    const auto cap = stream(r, left, &right, 256);
    for (size_t i = 100; i < 4000; ++i) {
        const double s = std::pow(10.0, -double(cap.gr[i]) * 24 / 20);
        REQUIRE(std::abs(double(cap.r[i]) - .1 * s) < 3e-6);
    }
    REQUIRE(cap.r[1060] < .09f);
    REQUIRE(cap.gr[1060] > 0.f);
}

// Non-finite and huge input stay finite and bounded, and the state recovers after reset().
void test_extremes_and_reset() {
    for (double rate : kRates) {
        Rig r(rate);
        r.values[0] = 24.f;
        r.values[1] = -3.f;
        const float inf = std::numeric_limits<float>::infinity(), nan = std::numeric_limits<float>::quiet_NaN();
        std::vector<float> bad = noise(.5, 3000, 2), other = noise(.5, 3000, 4);
        for (size_t i = 100; i < 3000; i += 53) bad[i] = (i / 53) % 4 == 0 ? nan : (i / 53) % 4 == 1 ? inf : (i / 53) % 4 == 2 ? -inf : 3e38f;
        other[200] = nan;
        other[900] = -3e38f;
        const auto cap = stream(r, bad, &other, 256);
        for (size_t i = 0; i < cap.l.size(); ++i) {
            REQUIRE(std::isfinite(cap.l[i]) && std::isfinite(cap.r[i]) && std::isfinite(cap.gr[i]));
            REQUIRE(std::abs(double(cap.l[i])) <= ceiling_linear(-3.f) && std::abs(double(cap.r[i])) <= ceiling_linear(-3.f));
        }
        r.descriptor->reset(r.state);
        r.values[0] = 0.f;
        r.values[1] = 0.f;
        const auto clean = sine(rate, 300, .4, 1500);
        const auto after = stream(r, clean, nullptr, 256);
        const uint32_t d = expected_latency(rate);
        for (size_t i = 0; i < clean.size(); ++i) {
            REQUIRE(after.l[i] == (i >= d ? clean[i - d] : 0.f));
            REQUIRE(after.gr[i] == 0.f);
        }
        // Silence after a reset gives silence.
        r.descriptor->reset(r.state);
        const auto quiet = stream(r, std::vector<float>(512, 0.f), nullptr, 256);
        for (size_t i = 0; i < 512; ++i) REQUIRE(quiet.l[i] == 0.f && quiet.r[i] == 0.f && quiet.gr[i] == 0.f);
    }
    // Extreme settings at every rate: bound still holds.
    for (double rate : kRates)
        for (float release : {1.f, 1000.f})
            for (float ceiling : {-24.f, 0.f}) {
                Rig r(rate);
                r.values[0] = 24.f;
                r.values[1] = ceiling;
                r.values[2] = release;
                const auto cap = stream(r, noise(1.0, size_t(rate * .1), 21), nullptr, 64);
                for (size_t i = 0; i < cap.l.size(); ++i) REQUIRE(std::abs(double(cap.l[i])) <= ceiling_linear(ceiling));
            }
}

// reset() makes a second pass bit-identical to the first; block size does not change the result.
void test_reset_and_block_independence() {
    for (double rate : kRates) {
        const auto left = noise(.9, 4000, 31), right = noise(.9, 4000, 32);
        Rig r(rate);
        r.values[0] = 12.f;
        const auto first = stream(r, left, &right, 256);
        r.descriptor->reset(r.state);
        const auto second = stream(r, left, &right, 256);
        Rig s(rate);
        s.values[0] = 12.f;
        const auto ones = stream(s, left, &right, 17);
        for (size_t i = 0; i < left.size(); ++i) {
            REQUIRE(first.l[i] == second.l[i] && first.r[i] == second.r[i] && first.gr[i] == second.gr[i]);
            REQUIRE(first.l[i] == ones.l[i] && first.r[i] == ones.r[i] && first.gr[i] == ones.gr[i]);
        }
    }
}

// CONSTANT inputs (one value, WS2_CONSTANT) are read per frame like any other.
void test_constant_inputs() {
    for (double rate : kRates) {
        Rig r(rate);
        r.values[0] = 24.f;
        r.inputs[0].flags = WS2_CONNECTED | WS2_CONSTANT;
        r.data->input[0][0] = .75f;
        for (int block = 0; block < 40; ++block) r.run(kFrames);
        for (uint32_t i = 0; i < kFrames; ++i) {
            REQUIRE(std::abs(double(r.out(0, i)) - ceiling_linear(-.3f)) < 1e-5);
            REQUIRE(r.out(1, i) == r.out(0, i));
        }
        REQUIRE(!(r.outputs[0].flags & WS2_CONSTANT));
        r.data->input[0][0] = 0.f;
        for (int block = 0; block < 8; ++block) r.run(kFrames);
        for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(r.out(0, i) == 0.f);
    }
}

// Parameter jumps are smoothed: no output step beyond what the signal itself plus the glide allows.
void test_parameter_smoothing() {
    for (double rate : kRates) {
        Rig r(rate);
        r.inputs[0].flags = WS2_CONNECTED | WS2_CONSTANT;
        r.data->input[0][0] = .02f;
        for (int block = 0; block < 4; ++block) r.run(kFrames);
        float previous = r.out(0, kFrames - 1);
        r.values[0] = 24.f; // 0.02 -> 0.317 (below the ceiling), a 24 dB jump
        float largest = 0.f;
        for (int block = 0; block < 60; ++block) {
            r.run(kFrames);
            for (uint32_t i = 0; i < kFrames; ++i) {
                largest = std::max(largest, std::abs(r.out(0, i) - previous));
                previous = r.out(0, i);
            }
        }
        REQUIRE(largest < .02f * (1.f / 8.f) * float(48000. / rate) + 1e-3f);
        REQUIRE(std::abs(previous - .02f * 15.848932f) < 1e-3f);
    }
}

// The panel's meters: settled levels, a short peak that outlasts the gap between two telemetry reads, then the fall.
void test_readouts() {
    const char *ids[5] = {"in_l", "in_r", "out_l", "out_r", "gr"};
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(d->readout_count == 5);
    for (int i = 0; i < 5; ++i) REQUIRE(std::strcmp(d->readouts[i].id, ids[i]) == 0);
    for (double rate : kRates) {
        Rig r(rate);
        r.values[0] = 12.f;
        r.values[1] = -6.f;
        r.connect_right();
        auto hold = [&](float left, float right, double seconds) {
            for (double t = 0; t < seconds; t += kFrames / rate) {
                std::fill_n(r.data->input[0], kFrames, left);
                std::fill_n(r.data->input[1], kFrames, right);
                r.run(kFrames);
            }
        };
        hold(.5f, .05f, .5);
        const float in = float(20 * std::log10(.5)) + 12.f;
        REQUIRE(std::abs(r.readouts[0] - in) < .01f && std::abs(r.readouts[1] - (in - 20)) < .01f);
        REQUIRE(std::abs(r.readouts[2] + 6.f) < .01f && std::abs(r.readouts[3] + 26.f) < .01f);
        REQUIRE(std::abs(r.readouts[4] - (in + 6)) < .01f);
        hold(0.f, 0.f, .03); // still held
        REQUIRE(std::abs(r.readouts[0] - in) < .01f && std::abs(r.readouts[4] - (in + 6)) < .01f);
        hold(0.f, 0.f, 2.0);
        for (int i = 0; i < 4; ++i) REQUIRE(r.readouts[i] == -60.f);
        REQUIRE(r.readouts[4] < .001f);
        r.descriptor->reset(r.state);
        hold(0.f, 0.f, .01);
        REQUIRE(r.readouts[0] == -60.f && r.readouts[4] == 0.f);
    }
}
} // namespace

int main() {
    test_descriptor();
    test_descriptor_latency();
    test_exact_delay_below_ceiling();
    test_never_exceeds_ceiling();
    test_reference_model();
    test_settled_ceiling_and_gr();
    test_release_time();
    test_linked();
    test_extremes_and_reset();
    test_reset_and_block_independence();
    test_constant_inputs();
    test_parameter_smoothing();
    test_readouts();
    std::puts("Limiter: descriptor, latency, ceiling guarantee, exact delay, reference model, release, link, extremes, reset, smoothing and no allocations PASS");
}

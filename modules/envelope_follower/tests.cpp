// SPDX-License-Identifier: GPL-3.0-only
// MIX-7 (A260, proposal 0038 section 3.7): descriptor, the 3.7 test rows, the section 2 shared rows and the
// build guide matrix (frames, rates, reset, CONSTANT inputs, extremes, no allocation).
// Reference math below is written from the formulas in DESIGN.md, not taken from dsp.h.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace {
using Mod = envelope_follower::EnvelopeFollower;
using envelope_follower::ATTACK;
using envelope_follower::RELEASE;
using envelope_follower::GAIN;
using envelope_follower::THRESHOLD;
using envelope_follower::MODE;
constexpr uint32_t kFrames = 256, IN = 1, OUT = 2, PARAMS = 5;
constexpr double kPi = 3.14159265358979323846;
struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; const char *pair; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"in", WS2_AUDIO, WS2_SUM, 0.f, nullptr}};
constexpr PortExpect kOut[OUT] = {
    {"envelope", WS2_CV_UNI, WS2_POLY, 0.f, nullptr},
    {"gate", WS2_GATE, WS2_POLY, 0.f, nullptr}};
constexpr ParamExpect kParams[PARAMS] = {
    {"attack", 0.1f, 500.f, 5.f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"release", 1.f, 5000.f, 200.f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"gain", -24.f, 24.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"threshold", 0.f, 1.f, 0.1f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"mode", 0.f, 1.f, 0.f, WS2_LINEAR, 1.f, WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE}};

void same_pair(const char *a, const char *b) {
    REQUIRE((a == nullptr) == (b == nullptr));
    if (a) REQUIRE(std::strcmp(a, b) == 0);
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.envelope_follower") == 0);
    REQUIRE(std::strcmp(d->name, "Envelope Follower") == 0);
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

struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<Mod>::descriptor();
    void *state = nullptr;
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
    ws2_process ctx{};

    explicit Rig(double rate = 48000) {
        const ws2_config cfg{sizeof(cfg), rate, kFrames, 1, 123, nullptr, 0};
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
    // Patched inputs read the buffer; a constant patch reads sample 0 of it.
    void connect(bool constant) { inputs[0].flags = WS2_CONNECTED | (constant ? uint32_t(WS2_CONSTANT) : 0u); }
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

struct Trace {
    std::vector<float> env, gate;
};
// Feeds x through r in blocks of `block` frames, collecting both outputs.
Trace drive(Rig &r, const std::vector<float> &x, uint32_t block = kFrames) {
    Trace t;
    for (size_t pos = 0; pos < x.size(); pos += block) {
        const uint32_t n = uint32_t(std::min<size_t>(block, x.size() - pos));
        std::copy_n(x.begin() + long(pos), n, r.data->input[0]);
        r.run(n);
        t.env.insert(t.env.end(), r.data->output[0], r.data->output[0] + n);
        t.gate.insert(t.gate.end(), r.data->output[1], r.data->output[1] + n);
    }
    return t;
}

std::vector<float> sine(double rate, double freq, double amp, size_t n) {
    std::vector<float> x(n);
    for (size_t i = 0; i < n; ++i) x[i] = float(amp * std::sin(2.0 * kPi * freq * double(i) / rate));
    return x;
}

// Independent reference, in double, from DESIGN.md. Coefficients are c = 1 - exp(-1 / (tau * rate)).
// Peak: level |x|. RMS: level sqrt of a 5 ms one-pole average of x^2. Each level goes through an
// instant-attack hold with the release coefficient, then an attack smoother on the rise (falls follow the
// hold). Output: the two chains crossfaded by mode (10 ms coefficient), times 10^(gain/20), clamped to [0, 1].
struct Ref {
    double rate, attack_ms, release_ms, gain_db, mode;
};
std::vector<double> reference_envelope(const std::vector<float> &x, Ref p) {
    const double ca = 1.0 - std::exp(-1.0 / (p.attack_ms * 1e-3 * p.rate));
    const double cr = 1.0 - std::exp(-1.0 / (p.release_ms * 1e-3 * p.rate));
    const double cw = 1.0 - std::exp(-1.0 / (5e-3 * p.rate));
    const double cm = 1.0 - std::exp(-1.0 / (10e-3 * p.rate));
    const double g = std::pow(10.0, p.gain_db / 20.0);
    double ms = 0, peak_hold = 0, peak_env = 0, rms_hold = 0, rms_env = 0, blend = 0;
    std::vector<double> env;
    env.reserve(x.size());
    for (float xf : x) {
        const double v = double(xf);
        ms += cw * (v * v - ms);
        const double peak = std::fabs(v);
        const double rms = std::sqrt(ms);
        peak_hold = peak > peak_hold ? peak : peak_hold + cr * (peak - peak_hold);
        peak_env = peak_hold > peak_env ? peak_env + ca * (peak_hold - peak_env) : peak_hold;
        rms_hold = rms > rms_hold ? rms : rms_hold + cr * (rms - rms_hold);
        rms_env = rms_hold > rms_env ? rms_env + ca * (rms_hold - rms_env) : rms_hold;
        blend += cm * (p.mode - blend);
        const double level = peak_env * (1.0 - blend) + rms_env * blend;
        env.push_back(std::clamp(level * g, 0.0, 1.0));
    }
    return env;
}

// 3.7 row: a 0.5 amplitude sine settles to 0.5 (Peak) and 0.354 (RMS) within 2%.
void test_sine_settles() {
    const double rate = 48000;
    const std::vector<float> x = sine(rate, 1000., .5, size_t(.5 * rate));
    const double rms = .5 / std::sqrt(2.0);
    {
        Rig r;
        r.connect(false);
        const Trace t = drive(r, x);
        for (size_t i = size_t(.4 * rate); i < x.size(); ++i) REQUIRE(std::fabs(double(t.env[i]) - .5) <= .02 * .5);
    }
    {
        Rig r;
        r.connect(false);
        r.values[MODE] = 1.f;
        const Trace t = drive(r, x);
        for (size_t i = size_t(.4 * rate); i < x.size(); ++i) REQUIRE(std::fabs(double(t.env[i]) - rms) <= .02 * rms);
    }
}

// 3.7 row: time constants within 10% of the knobs. Time to 63% on attack, to 37% on release.
void check_time_constants(double rate, float attack_ms, float release_ms) {
    std::vector<float> x(size_t(3 * rate), 0.f);
    std::fill_n(x.begin(), size_t(rate), 1.f);
    Rig r(rate);
    r.connect(false);
    r.values[ATTACK] = attack_ms;
    r.values[RELEASE] = release_ms;
    const Trace t = drive(r, x);
    const float up_level = 1.f - std::exp(-1.f), down_level = std::exp(-1.f);
    size_t up = x.size(), down = x.size();
    for (size_t i = 0; i < size_t(rate); ++i)
        if (t.env[i] >= up_level) { up = i; break; }
    for (size_t i = size_t(rate); i < x.size(); ++i)
        if (t.env[i] <= down_level) { down = i - size_t(rate); break; }
    REQUIRE(up < x.size() && down < size_t(2 * rate));
    const double expect_up = attack_ms * 1e-3 * rate, expect_down = release_ms * 1e-3 * rate;
    REQUIRE(std::fabs(double(up + 1) - expect_up) <= .1 * expect_up);
    REQUIRE(std::fabs(double(down + 1) - expect_down) <= .1 * expect_down);
}
void test_time_constants() {
    for (double rate : {44100., 48000., 96000.})
        for (float attack_ms : {5.f, 20.f})
            for (float release_ms : {50.f, 1000.f}) check_time_constants(rate, attack_ms, release_ms);
}

// 3.7 row: the gate edges come at the threshold (the threshold is compared with the envelope after gain).
void test_gate_edges() {
    const double rate = 48000;
    {
        Rig r;
        r.connect(false);
        r.values[THRESHOLD] = .3f;
        const Trace t = drive(r, sine(rate, 1000., .5, size_t(.1 * rate)));
        size_t high = 0, low = 0;
        for (size_t i = 0; i < t.gate.size(); ++i) {
            REQUIRE(t.gate[i] == (t.env[i] > .3f ? 1.f : 0.f));
            (t.gate[i] == 1.f ? high : low)++;
        }
        REQUIRE(high > 0 && low > 0);
    }
    {
        // A 0.5 step, rising through the threshold: the first high sample is the first one above it.
        Rig r;
        r.connect(false);
        r.values[THRESHOLD] = .3f;
        const Trace t = drive(r, std::vector<float>(size_t(.1 * rate), .5f));
        size_t first = t.gate.size();
        for (size_t i = 0; i < t.gate.size() && first == t.gate.size(); ++i)
            if (t.gate[i] == 1.f) first = i;
        REQUIRE(first > 0 && first < t.gate.size());
        REQUIRE(t.env[first] > .3f && t.env[first - 1] <= .3f);
    }
    {
        // Gain acts before the threshold: 0.2 with +6 dB (0.399) opens a 0.3 gate; with 0 dB it stays shut.
        Rig r;
        r.connect(true);
        r.data->input[0][0] = .2f;
        r.values[THRESHOLD] = .3f;
        r.values[GAIN] = 6.f;
        for (int b = 0; b < 200; ++b) r.run(kFrames);
        REQUIRE(r.out(1, kFrames - 1) == 1.f);
        r.values[GAIN] = 0.f;
        for (int b = 0; b < 200; ++b) r.run(kFrames);
        REQUIRE(r.out(1, kFrames - 1) == 0.f);
    }
}

// Section 2 and 3.7 gain and clamp: the envelope is the amplitude after gain, clamped to [0, 1].
void test_gain_and_clamp() {
    struct Case { float level, gain_db; };
    for (Case c : {Case{.1f, 6.f}, Case{1.f, -24.f}, Case{.5f, 24.f}, Case{.25f, 0.f}}) {
        Rig r;
        r.connect(true);
        r.data->input[0][0] = c.level;
        r.values[GAIN] = c.gain_db;
        for (int b = 0; b < 200; ++b) r.run(kFrames);
        const double expect = std::min(1.0, double(c.level) * std::pow(10.0, double(c.gain_db) / 20.0));
        for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(std::fabs(double(r.out(0, i)) - expect) < 1e-5);
    }
}

// Independent reference trace across both modes, several knob settings and a noisy input.
void test_reference_trace() {
    const double rate = 48000;
    std::vector<float> x = sine(rate, 300., .4, size_t(.5 * rate));
    uint32_t seed = 7;
    for (auto &v : x) {
        seed = seed * 1664525u + 1013904223u;
        const double u = double(seed >> 8) / 16777216.0 * 2.0 - 1.0;
        v += float(.2 * u);
    }
    for (float mode : {0.f, 1.f})
        for (float attack_ms : {.5f, 5.f})
            for (float release_ms : {30.f, 400.f})
                for (float gain_db : {-6.f, 3.f}) {
                    Rig r;
                    r.connect(false);
                    r.values[ATTACK] = attack_ms;
                    r.values[RELEASE] = release_ms;
                    r.values[GAIN] = gain_db;
                    r.values[THRESHOLD] = .2f;
                    r.values[MODE] = mode;
                    const Trace t = drive(r, x);
                    const auto ref = reference_envelope(x, {rate, double(attack_ms), double(release_ms), double(gain_db), double(mode)});
                    for (size_t i = 0; i < x.size(); ++i) REQUIRE(std::fabs(double(t.env[i]) - ref[i]) < 1e-4);
                }
}

// Build guide: CONSTANT input settles to its value; an unpatched input reads 0 (silent envelope, closed gate).
void test_constant_and_unpatched() {
    Rig r;
    r.connect(true);
    r.data->input[0][0] = .25f;
    for (int b = 0; b < 200; ++b) r.run(kFrames);
    REQUIRE(!(r.outputs[0].flags & WS2_CONSTANT) && !(r.outputs[1].flags & WS2_CONSTANT));
    // Float state stalls about 2e-6 short of a constant target (the attack step drops below one ulp):
    // about -110 dBFS, so the tolerance is 2e-5.
    for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(std::fabs(r.out(0, i) - .25f) < 2e-5f && r.out(1, i) == 1.f);

    Rig u; // Unpatched: the input flag is CONSTANT with value 0.
    for (int b = 0; b < 4; ++b) u.run(kFrames);
    for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(u.out(0, i) == 0.f && u.out(1, i) == 0.f);
}

// Section 2 non-finite rule and reset recovery. Non-finite input is read as silence, so a stream with
// NaN and infinities matches the same stream with those samples set to 0, exactly. A non-finite knob
// falls back to its default, so NaN gain equals 0 dB.
void test_nonfinite_and_reset() {
    const double rate = 48000;
    std::vector<float> dirty = sine(rate, 440., .7, 9600);
    const float bad[3] = {NAN, INFINITY, -INFINITY};
    for (size_t i = 0; i < dirty.size(); i += 7) dirty[i] = bad[(i / 7) % 3];
    std::vector<float> zeroed = dirty;
    for (auto &v : zeroed)
        if (!std::isfinite(v)) v = 0.f;

    Rig a;
    a.connect(false);
    const Trace ta = drive(a, dirty);
    for (size_t i = 0; i < ta.env.size(); ++i) {
        REQUIRE(std::isfinite(ta.env[i]) && ta.env[i] >= 0.f && ta.env[i] <= 1.f);
        REQUIRE(ta.gate[i] == 0.f || ta.gate[i] == 1.f);
    }
    Rig b;
    b.connect(false);
    const Trace tb = drive(b, zeroed);
    REQUIRE(ta.env == tb.env && ta.gate == tb.gate);

    a.descriptor->reset(a.state);
    const Trace tc = drive(a, zeroed);
    REQUIRE(tc.env == tb.env && tc.gate == tb.gate);

    Rig n;
    n.connect(false);
    n.values[GAIN] = NAN;
    n.values[THRESHOLD] = NAN;
    const Trace tn = drive(n, zeroed);
    Rig d;
    d.connect(false);
    const Trace td = drive(d, zeroed);
    REQUIRE(tn.env == td.env && tn.gate == td.gate);
}

// Build guide extremes: every knob at both ends, with overdriven input, silence and reset-free recovery.
void test_extremes() {
    const double rate = 48000;
    std::vector<float> x = sine(rate, 997., 4.f, 9600);
    for (size_t i = 4800; i < 6000; ++i) x[i] = 0.f;
    for (float attack_ms : {.1f, 500.f})
        for (float release_ms : {1.f, 5000.f})
            for (float gain_db : {-24.f, 24.f})
                for (float threshold : {0.f, 1.f})
                    for (float mode : {0.f, 1.f}) {
                        Rig r;
                        r.connect(false);
                        r.values[ATTACK] = attack_ms;
                        r.values[RELEASE] = release_ms;
                        r.values[GAIN] = gain_db;
                        r.values[THRESHOLD] = threshold;
                        r.values[MODE] = mode;
                        const Trace t = drive(r, x);
                        for (size_t i = 0; i < t.env.size(); ++i) {
                            REQUIRE(std::isfinite(t.env[i]) && t.env[i] >= 0.f && t.env[i] <= 1.f);
                            REQUIRE(t.gate[i] == 0.f || t.gate[i] == 1.f);
                            if (threshold == 1.f) REQUIRE(t.gate[i] == 0.f); // The envelope never exceeds 1.
                        }
                    }
}

// Section 2 smoothing: a gain sweep (one value per sample, -24 to +24 dB over 2 s) on a settled level
// moves the output by no more than a tiny step between samples, so nothing steps or zippers.
void test_knob_sweep() {
    const double rate = 48000;
    const size_t total = size_t(2 * rate);
    Rig r;
    r.connect(true);
    r.data->input[0][0] = .2f;
    for (int b = 0; b < 100; ++b) r.run(kFrames);
    std::vector<float> track(kFrames);
    r.param_rows[GAIN] = track.data();
    r.params[GAIN].flags = 0; // Per-sample gain.
    std::vector<float> env;
    for (size_t pos = 0; pos < total; pos += kFrames) {
        for (uint32_t j = 0; j < kFrames; ++j)
            track[j] = float(-24.0 + 48.0 * double(pos + j) / double(total));
        r.run(kFrames);
        env.insert(env.end(), r.data->output[0], r.data->output[0] + kFrames);
    }
    for (size_t i = 1; i < env.size(); ++i) REQUIRE(std::fabs(env[i] - env[i - 1]) < 1e-3f);
}

// Mode switching with a settled DC level: both detectors agree, so the crossfade must not move the output.
void test_mode_switch() {
    Rig r;
    r.connect(true);
    r.data->input[0][0] = .2f;
    for (int b = 0; b < 100; ++b) r.run(kFrames);
    const float before = r.out(0, kFrames - 1);
    r.values[MODE] = 1.f;
    r.run(kFrames);
    for (int b = 0; b < 20; ++b) r.run(kFrames);
    REQUIRE(std::fabs(r.out(0, kFrames - 1) - before) < 1e-5f);
}

// Build guide reset: a reset returns the module to the state of a fresh instance.
void test_reset_recovers() {
    const double rate = 48000;
    const std::vector<float> first = sine(rate, 220., .9, 12000);
    const std::vector<float> second = sine(rate, 1500., .3, 12000);
    Rig a;
    a.connect(false);
    drive(a, first);
    a.descriptor->reset(a.state);
    const Trace ta = drive(a, second);
    Rig b;
    b.connect(false);
    const Trace tb = drive(b, second);
    REQUIRE(ta.env == tb.env && ta.gate == tb.gate);
}

// Build guide matrix: rates 44.1/48/96/192 kHz and frame sizes 1, 17 and 256. Each rate matches the
// independent reference, and the block size does not change the result (exact equality).
void test_rate_frame_matrix() {
    for (double rate : {44100., 48000., 96000., 192000.}) {
        std::vector<float> x = sine(rate, 1000., .5, size_t(.1 * rate));
        for (size_t i = 0; i < x.size(); i += 997) x[i] += 1.f; // Impulses.
        Rig base(rate);
        base.connect(false);
        const Trace expect = drive(base, x);
        const auto ref = reference_envelope(x, {rate, 5., 200., 0., 0.});
        for (size_t i = 0; i < x.size(); ++i) {
            REQUIRE(std::isfinite(expect.env[i]));
            REQUIRE(std::fabs(double(expect.env[i]) - ref[i]) < 1e-4);
        }
        for (uint32_t frames : {1u, 17u, 256u}) {
            Rig r(rate);
            r.connect(false);
            const Trace t = drive(r, x, frames);
            REQUIRE(t.env == expect.env && t.gate == expect.gate);
        }
    }
}
} // namespace

int main() {
    test_descriptor();
    test_sine_settles();
    test_time_constants();
    test_gate_edges();
    test_gain_and_clamp();
    test_reference_trace();
    test_constant_and_unpatched();
    test_nonfinite_and_reset();
    test_extremes();
    test_knob_sweep();
    test_mode_switch();
    test_reset_recovers();
    test_rate_frame_matrix();
    std::puts("Envelope Follower: 3.7 rows, section 2 rows and the build-guide matrix PASS");
}

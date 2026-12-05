// SPDX-License-Identifier: GPL-3.0-only
// Gate tests (MIX-4, A260, proposal 0038 sections 2 and 3.4): descriptor, behaviour with reference math
// written here (not taken from dsp.h), the rate/frame/reset/CONSTANT/extreme matrix, and no allocation.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace {
using Mod = gate::Gate;
constexpr uint32_t kCap = 131072, IN = 3, OUT = 3, PARAMS = 5;
enum { THRESHOLD, RANGE, ATTACK, HOLD, RELEASE };
constexpr double kRates[4] = {44100., 48000., 96000., 192000.};
struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; const char *pair; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"left", WS2_AUDIO, WS2_SUM, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_SUM, 0.f, "stereo"},
    {"sidechain", WS2_AUDIO, WS2_SUM, 0.f, nullptr}};
constexpr PortExpect kOut[OUT] = {
    {"left", WS2_AUDIO, WS2_POLY, 0.f, "stereo"},
    {"right", WS2_AUDIO, WS2_POLY, 0.f, "stereo"},
    {"gate", WS2_GATE, WS2_POLY, 0.f, nullptr}};
constexpr ParamExpect kParams[PARAMS] = {
    {"threshold", -80.f, 0.f, -50.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"range", 0.f, 80.f, 80.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"attack", 0.1f, 50.f, 1.f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"hold", 0.f, 500.f, 20.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"release", 5.f, 2000.f, 100.f, WS2_LOG, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)}};

void same_pair(const char *a, const char *b) {
    REQUIRE((a == nullptr) == (b == nullptr));
    if (a) REQUIRE(std::strcmp(a, b) == 0);
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.gate") == 0);
    REQUIRE(std::strcmp(d->name, "Gate") == 0);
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
double db_to_lin(double db) { return std::pow(10.0, db / 20.0); }
double lin_to_db(double x) { return 20.0 * std::log10(x); }

// One module instance with per-port sample rows. Rows are filled outside the allocation watch.
struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    double rate;
    std::vector<float> in_row[IN], out_row[OUT], param_row[PARAMS];
    const float *in_ptr[IN]{};
    float *out_ptr[OUT]{};
    const float *param_ptr[PARAMS]{};
    ws2_signal inputs[IN]{};
    ws2_signal_out outputs[OUT]{};
    ws2_signal params[PARAMS]{};
    ws2_process ctx{};

    explicit Rig(double sample_rate = 48000.) : rate(sample_rate) {
        const ws2_config cfg{sizeof(cfg), uint32_t(sample_rate), 4096, 1, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
        for (auto &v : in_row) v.assign(kCap, 0.f);
        for (auto &v : out_row) v.assign(kCap, 0.f);
        for (uint32_t p = 0; p < PARAMS; ++p) set_param(p, Mod::params[p].initial);
        for (uint32_t p = 0; p < IN; ++p) inputs[p] = {sizeof(ws2_signal), &in_ptr[p], 1, WS2_CONSTANT};
        for (uint32_t p = 0; p < OUT; ++p) outputs[p] = {sizeof(ws2_signal_out), &out_ptr[p], 1, 0, 1};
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
    uint32_t samples(double seconds) const { return uint32_t(seconds * rate); }
    template <class F> void set_in(uint32_t port, F f, bool connected = true, bool constant = false) {
        for (uint32_t n = 0; n < kCap; ++n) in_row[port][n] = constant ? float(f(0u)) : float(f(n));
        inputs[port].flags = (connected ? WS2_CONNECTED : 0u) | (constant ? WS2_CONSTANT : 0u);
    }
    void set_param(uint32_t p, float v) {
        param_row[p].assign(kCap, v);
        params[p] = {sizeof(ws2_signal), &param_ptr[p], 1, WS2_CONSTANT};
    }
    template <class F> void set_param_row(uint32_t p, F f) {
        param_row[p].resize(kCap);
        for (uint32_t n = 0; n < kCap; ++n) param_row[p][n] = float(f(n));
        params[p] = {sizeof(ws2_signal), &param_ptr[p], 1, 0};
    }
    // Processes rows [0, total) in blocks, then continues the frame position. Outputs land in out_row.
    void run(uint32_t total, uint32_t block = 128) {
        REQUIRE(total <= kCap);
        for (uint32_t off = 0; off < total; off += block) {
            const uint32_t frames = std::min(block, total - off);
            for (uint32_t p = 0; p < IN; ++p) in_ptr[p] = in_row[p].data() + off;
            for (uint32_t p = 0; p < OUT; ++p) out_ptr[p] = out_row[p].data() + off;
            for (uint32_t p = 0; p < PARAMS; ++p) param_ptr[p] = param_row[p].data() + off;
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
    }
    float out(uint32_t port, uint32_t n) const { return out_row[port][n]; }
    float in(uint32_t port, uint32_t n) const { return in_row[port][n]; }
    bool gate_at(uint32_t n) const { return out_row[2][n] == 1.f; }
    void all_finite(uint32_t total) const {
        for (uint32_t k = 0; k < OUT; ++k)
            for (uint32_t n = 0; n < total; ++n) REQUIRE(std::isfinite(out_row[k][n]));
    }
};

// A sine of peak amplitude `db` dBFS at `hz`.
struct Sine {
    double hz, amp, rate;
    double operator()(uint32_t n) const { return amp * std::sin(2.0 * kPi * hz * double(n) / rate); }
};
Sine sine_db(double hz, double db, double rate) { return {hz, db_to_lin(db), rate}; }

// Descriptor check is above. Section 2: with range 0 the outputs are bit-identical to the inputs.
void test_passthrough_range0() {
    for (double rate : kRates) {
        for (uint32_t block : {1u, 7u, 128u, 1000u}) {
            Rig r(rate);
            r.set_param(RANGE, 0.f);
            r.set_in(0, Sine{440., .7, rate});
            r.set_in(1, Sine{613., .4, rate});
            r.set_in(2, [](uint32_t) { return 0.f; }); // A silent sidechain must not matter at range 0.
            r.run(3000, block);
            for (uint32_t n = 0; n < 3000; ++n) {
                REQUIRE(r.out(0, n) == r.in(0, n));
                REQUIRE(r.out(1, n) == r.in(1, n));
            }
            // Right unpatched: it reads left, even when the right row holds something else.
            Rig q(rate);
            q.set_param(RANGE, 0.f);
            q.set_in(0, Sine{440., .7, rate});
            q.set_in(1, [](uint32_t) { return 0.9f; }, false);
            q.run(3000, block);
            for (uint32_t n = 0; n < 3000; ++n) {
                REQUIRE(q.out(0, n) == q.in(0, n));
                REQUIRE(q.out(1, n) == q.in(0, n));
            }
        }
    }
}

// An open gate at any range passes the input exactly once the attack has finished (gain snaps to 1).
void test_open_is_identity_and_gate_output() {
    for (double rate : kRates) {
        Rig r(rate); // defaults: threshold -50 dB, range 80 dB
        r.set_in(0, Sine{300., .5, rate});
        r.run(r.samples(.5));
        const uint32_t end = r.samples(.5);
        REQUIRE(r.gate_at(end - 1));
        for (uint32_t n = end - 500; n < end; ++n) {
            REQUIRE(r.out(0, n) == r.in(0, n));
            REQUIRE(r.out(1, n) == r.in(0, n));
        }
        for (uint32_t n = 0; n < end; ++n) REQUIRE(r.out(2, n) == 0.f || r.out(2, n) == 1.f);
    }
}

// 0038 3.4: open at the threshold, closed 6 dB under it. The test drives a 4 kHz sine through levels.
void test_hysteresis() {
    for (double rate : kRates) {
        Rig r(rate);
        const double thr = -30.;
        r.set_param(THRESHOLD, float(thr));
        r.set_param(HOLD, 0.f);
        r.set_param(RANGE, 40.f);
        const uint32_t n = r.samples(.4);
        auto settle = [&](double db) {
            r.set_in(0, sine_db(4000., db, rate));
            r.run(n);
            return r.gate_at(n - 1);
        };
        REQUIRE(!settle(thr - 3.));  // Closed gate stays closed under the open level.
        REQUIRE(!settle(thr - 1.));
        REQUIRE(settle(thr + 1.));   // Opens just over the threshold.
        REQUIRE(settle(thr - 1.));   // Open gate holds between open and close levels...
        REQUIRE(settle(thr - 3.));
        REQUIRE(settle(thr - 5.));
        REQUIRE(!settle(thr - 7.));  // ...and closes under threshold - 6 dB.
        REQUIRE(!settle(thr - 3.));  // Back inside the band, still closed.
        REQUIRE(settle(thr + 1.));
        // The 6 dB figure is independent of the threshold knob.
        r.set_param(THRESHOLD, -60.f);
        REQUIRE(settle(-60. - 5.));
        REQUIRE(!settle(-60. - 7.));
    }
}

// Hold: closing is delayed by the hold time; the difference between two hold values is within one block.
void test_hold() {
    constexpr uint32_t kBlock = 64;
    for (double rate : kRates) {
        uint32_t edge[2]{};
        const float holds[2] = {0.f, 100.f};
        for (int k = 0; k < 2; ++k) {
            Rig r(rate);
            r.set_param(THRESHOLD, -30.f);
            r.set_param(HOLD, holds[k]);
            const uint32_t burst = r.samples(.1);
            r.set_in(0, [&](uint32_t n) { return n < burst ? Sine{4000., .5, rate}(n) : 0.0; });
            r.run(r.samples(.6), kBlock);
            REQUIRE(r.gate_at(burst - 1));
            uint32_t n = burst;
            while (n < r.samples(.6) && r.gate_at(n)) ++n;
            REQUIRE(n < r.samples(.6)); // It did close.
            edge[k] = n;
        }
        const double diff = double(edge[1]) - double(edge[0]);
        REQUIRE(std::fabs(diff - 0.1 * rate) <= double(kBlock));
    }
}

// Closed gain is exactly -range dB; the downward expander with a partial range.
void test_range_attenuation() {
    for (double rate : kRates) {
        for (float range : {6.f, 20.f, 60.f, 80.f}) {
            Rig r(rate);
            r.set_param(THRESHOLD, -20.f);
            r.set_param(RANGE, range);
            const double level_db = -26.; // Under the threshold, so the gate never opens.
            r.set_in(0, sine_db(700., level_db, rate));
            r.set_in(1, sine_db(1100., level_db, rate));
            r.run(r.samples(.2));
            const double g = db_to_lin(-double(range));
            for (uint32_t n = 0; n < r.samples(.2); ++n) {
                REQUIRE(r.out(2, n) == 0.f);
                REQUIRE(std::fabs(double(r.out(0, n)) - double(r.in(0, n)) * g) <= 2e-6 * std::fabs(r.in(0, n)) + 1e-12);
                REQUIRE(std::fabs(double(r.out(1, n)) - double(r.in(1, n)) * g) <= 2e-6 * std::fabs(r.in(1, n)) + 1e-12);
            }
        }
    }
}

// Attack and release are time constants (63%) of the gain in dB. Audio is DC 0.5 so gain = out / in; the
// sidechain switches DC 0.5 to silence.
void test_time_constants() {
    for (double rate : kRates) {
        const double R = 40., attack_ms = 5., release_ms = 50.;
        Rig r(rate);
        r.set_param(THRESHOLD, -40.f);
        r.set_param(RANGE, float(R));
        r.set_param(ATTACK, float(attack_ms));
        r.set_param(RELEASE, float(release_ms));
        r.set_param(HOLD, 0.f);
        const uint32_t n0 = r.samples(.05), total = r.samples(.3);
        r.set_in(0, [](uint32_t) { return .5; });
        r.set_in(2, [&](uint32_t n) { return n < n0 ? .5 : 0.; });
        r.run(total);
        auto gain_db = [&](uint32_t n) { return lin_to_db(double(r.out(0, n)) / .5); };
        uint32_t a = 0;
        while (a < n0 && gain_db(a) < -R * std::exp(-1.0)) ++a;
        REQUIRE(a < n0);
        const double attack_samples = attack_ms * .001 * rate;
        REQUIRE(std::fabs(double(a + 1) - attack_samples) <= .1 * attack_samples + 1);
        REQUIRE(r.gate_at(0));
        uint32_t e = n0;
        while (e < total && r.gate_at(e)) ++e;
        REQUIRE(e < total);
        uint32_t m = e;
        while (m < total && gain_db(m) > -R * (1. - std::exp(-1.0))) ++m;
        REQUIRE(m < total);
        const double release_samples = release_ms * .001 * rate;
        REQUIRE(std::fabs(double(m - e + 1) - release_samples) <= .1 * release_samples + 1);
    }
}

// The sidechain, when patched, replaces the detector input; when unpatched it is ignored.
void test_sidechain() {
    for (double rate : kRates) {
        Rig r(rate);
        r.set_param(THRESHOLD, -30.f);
        r.set_param(RANGE, 40.f);
        const uint32_t n = r.samples(.3);
        // Loud audio, silent sidechain: closed.
        r.set_in(0, sine_db(500., -6., rate));
        r.set_in(2, [](uint32_t) { return 0.; });
        r.run(n);
        REQUIRE(!r.gate_at(n - 1));
        REQUIRE(std::fabs(r.out(0, n - 1)) <= std::fabs(r.in(0, n - 1)) * float(db_to_lin(-40.) * 1.001));
        // Quiet audio, loud sidechain: open, and the audio passes unchanged.
        r.set_in(0, sine_db(500., -50., rate));
        r.set_in(2, sine_db(2000., -6., rate));
        r.run(n);
        REQUIRE(r.gate_at(n - 1));
        for (uint32_t k = n - 200; k < n; ++k) REQUIRE(r.out(0, k) == r.in(0, k));
        // Unpatched sidechain holding a loud signal is ignored: the quiet audio stays closed.
        Rig q(rate);
        q.set_param(THRESHOLD, -30.f);
        q.set_in(0, sine_db(500., -50., rate));
        q.set_in(2, sine_db(2000., -6., rate), false);
        q.run(n);
        REQUIRE(!q.gate_at(n - 1));
        // Without a sidechain the detector links both channels: the louder side decides.
        Rig s(rate);
        s.set_param(THRESHOLD, -30.f);
        s.set_in(0, sine_db(500., -50., rate));
        s.set_in(1, sine_db(700., -6., rate));
        s.run(n);
        REQUIRE(s.gate_at(n - 1));
    }
}

// Sweeping range (a knob move, as a ramp and as a jump) never steps the gain by more than 0.5 dB a sample.
void test_param_smoothing() {
    for (double rate : kRates) {
        for (int mode = 0; mode < 2; ++mode) {
            Rig r(rate);
            r.set_param(THRESHOLD, -20.f);
            const uint32_t total = r.samples(.5), mid = total / 2;
            r.set_in(0, [](uint32_t) { return .05; }); // -26 dBFS DC: always closed.
            r.set_param_row(RANGE, [&](uint32_t n) {
                if (mode == 0) return 10.0 + 60.0 * std::min(1.0, double(n) / double(total));
                return n < mid ? 10.0 : 70.0;
            });
            r.run(total);
            for (uint32_t n = 1; n < total; ++n) {
                const double d = lin_to_db(double(r.out(0, n)) / .05) - lin_to_db(double(r.out(0, n - 1)) / .05);
                REQUIRE(std::fabs(d) <= .5);
            }
            // And the jump arrives: closing follows the 100 ms release, so 0.25 s later it is 2.5 time constants in.
            if (mode == 1) REQUIRE(lin_to_db(double(r.out(0, total - 1)) / .05) < -10. - 60. * (1. - std::exp(-2.4)));
            // The reverse jump (70 -> 10) is smooth too.
            Rig q(rate);
            q.set_param(THRESHOLD, -20.f);
            q.set_in(0, [](uint32_t) { return .05; });
            q.set_param_row(RANGE, [&](uint32_t n) { return n < mid ? 70.0 : 10.0; });
            q.run(total);
            for (uint32_t n = 1; n < total; ++n) {
                const double d = lin_to_db(double(q.out(0, n)) / .05) - lin_to_db(double(q.out(0, n - 1)) / .05);
                REQUIRE(std::fabs(d) <= .5);
            }
            REQUIRE(std::fabs(lin_to_db(double(q.out(0, total - 1)) / .05) + 10.) < .01);
        }
    }
}

uint32_t lcg(uint32_t &s) { return s = s * 1664525u + 1013904223u; }

// The output must not depend on how the stream is cut into blocks.
void test_block_sizes() {
    for (double rate : kRates) {
        auto make = [&](Rig &r) {
            uint32_t seed = 12345;
            r.set_param(THRESHOLD, -35.f);
            r.set_param(HOLD, 5.f);
            r.set_in(0, [&](uint32_t n) {
                const double env = (n / 6000) % 2 ? .003 : .6;
                return env * (double(lcg(seed) >> 8) / 8388608.0 - 1.0);
            });
            r.set_in(1, Sine{210., .2, rate});
        };
        Rig whole(rate);
        make(whole);
        whole.run(20000, 4096);
        for (uint32_t block : {1u, 2u, 3u, 17u, 64u, 128u, 509u, 4096u}) {
            Rig r(rate);
            make(r);
            r.run(20000, block);
            for (uint32_t k = 0; k < OUT; ++k)
                for (uint32_t n = 0; n < 20000; ++n) REQUIRE(same_element(r.out(k, n), whole.out(k, n)));
        }
    }
}

// reset() clears the state: the run after it equals a fresh instance, bit for bit.
void test_reset() {
    for (double rate : kRates) {
        auto setup = [&](Rig &r) {
            r.set_param(THRESHOLD, -25.f);
            r.set_in(0, Sine{330., .3, rate});
        };
        Rig fresh(rate);
        setup(fresh);
        fresh.run(8000);
        Rig used(rate);
        setup(used);
        used.set_param(HOLD, 400.f);
        used.set_in(0, [](uint32_t) { return .9; });
        used.run(5000); // Leaves the gate open, holding, with a loud envelope.
        used.set_param(HOLD, 20.f);
        setup(used);
        used.descriptor->reset(used.state);
        used.run(8000);
        for (uint32_t k = 0; k < OUT; ++k)
            for (uint32_t n = 0; n < 8000; ++n) REQUIRE(same_element(used.out(k, n), fresh.out(k, n)));
    }
}

// CONSTANT inputs and parameters: a constant row of one value.
void test_constant_inputs() {
    for (double rate : kRates) {
        Rig loud(rate);
        loud.set_in(0, [](uint32_t) { return .8; }, true, true);
        loud.set_in(2, [](uint32_t) { return 0.; }, false, true);
        loud.run(loud.samples(.3));
        const uint32_t end = loud.samples(.3);
        REQUIRE(loud.gate_at(end - 1));
        REQUIRE(loud.out(0, end - 1) == .8f && loud.out(1, end - 1) == .8f);
        Rig quiet(rate);
        quiet.set_in(0, [](uint32_t) { return 0.; }, true, true);
        quiet.run(quiet.samples(.3));
        for (uint32_t n = 0; n < quiet.samples(.3); ++n) {
            REQUIRE(quiet.out(0, n) == 0.f && quiet.out(1, n) == 0.f && quiet.out(2, n) == 0.f);
        }
        // Everything unpatched: silence in, silence out, gate closed.
        Rig none(rate);
        none.run(1000);
        for (uint32_t n = 0; n < 1000; ++n) REQUIRE(none.out(0, n) == 0.f && none.out(2, n) == 0.f);
    }
}

// Extremes: non-finite and huge inputs, non-finite and extreme parameters, noise at every corner of the ranges.
void test_extremes() {
    const float inf = INFINITY, nan = NAN;
    for (double rate : kRates) {
        {
            Rig r(rate);
            r.set_param(THRESHOLD, -80.f);
            r.set_in(0, [&](uint32_t n) { return n % 7 == 0 ? double(nan) : n % 11 == 0 ? double(inf) : n % 13 == 0 ? -double(inf) : .3; });
            r.set_in(1, [&](uint32_t n) { return n % 5 == 0 ? double(inf) : n % 17 == 0 ? double(nan) : -.2; });
            r.set_in(2, [&](uint32_t n) { return n % 3 == 0 ? double(nan) : n % 29 == 0 ? double(inf) : .1; });
            r.run(5000);
            r.all_finite(5000);
            // Recovery: clean input after the bad run gives the same output as a fresh instance after reset().
            r.descriptor->reset(r.state);
            r.set_in(0, Sine{440., .5, rate});
            r.set_in(1, Sine{440., .5, rate});
            r.set_in(2, [](uint32_t) { return 0.; }, false);
            r.run(4000);
            Rig f(rate);
            f.set_param(THRESHOLD, -80.f);
            f.set_in(0, Sine{440., .5, rate});
            f.set_in(1, Sine{440., .5, rate});
            f.run(4000);
            for (uint32_t k = 0; k < OUT; ++k)
                for (uint32_t n = 0; n < 4000; ++n) REQUIRE(same_element(r.out(k, n), f.out(k, n)));
        }
        {
            Rig r(rate); // Non-finite parameters fall back to the range minimum.
            for (uint32_t p = 0; p < PARAMS; ++p) r.set_param(p, p % 2 ? nan : inf);
            r.set_in(0, Sine{440., .5, rate});
            r.run(5000);
            r.all_finite(5000);
        }
        const float lo[PARAMS] = {-80.f, 0.f, .1f, 0.f, 5.f}, hi[PARAMS] = {0.f, 80.f, 50.f, 500.f, 2000.f};
        for (uint32_t corner = 0; corner < 32; ++corner) {
            Rig r(rate);
            for (uint32_t p = 0; p < PARAMS; ++p) r.set_param(p, (corner >> p) & 1 ? hi[p] : lo[p]);
            uint32_t seed = 99 + corner;
            r.set_in(0, [&](uint32_t n) { return (n / 3000) % 2 ? double(FLT_MAX) * ((lcg(seed) >> 31) ? 1. : -1.) : .8 * (double(lcg(seed) >> 8) / 8388608.0 - 1.0); });
            r.set_in(1, [&](uint32_t n) { return (n / 2000) % 2 ? 0. : 1e-30; });
            r.run(12000, 97);
            r.all_finite(12000);
            for (uint32_t n = 0; n < 12000; ++n) {
                // Downward only: the gain is never above 1.
                REQUIRE(std::fabs(r.out(0, n)) <= std::fabs(r.in(0, n)));
                REQUIRE(std::fabs(r.out(1, n)) <= std::fabs(r.in(1, n)));
            }
        }
    }
}
} // namespace

int main() {
    test_descriptor();
    test_passthrough_range0();
    test_open_is_identity_and_gate_output();
    test_hysteresis();
    test_hold();
    test_range_attenuation();
    test_time_constants();
    test_sidechain();
    test_param_smoothing();
    test_block_sizes();
    test_reset();
    test_constant_inputs();
    test_extremes();
    std::puts("Gate: descriptor, behaviour, rates, blocks, reset, CONSTANT, extremes and no allocations PASS");
}

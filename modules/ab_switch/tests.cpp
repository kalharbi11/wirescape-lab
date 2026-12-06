// SPDX-License-Identifier: GPL-3.0-only
// A/B Switch tests (LOGIC-6, 0039 section 8.1): descriptor, core.h rules and the module through its descriptor.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "core.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>

namespace {
using Mod = ab_switch::AbSwitch;
constexpr uint32_t kFrames = 256, IN = 3, OUT = 1, PARAMS = 2, kMaxCh = WS2_MAX_CHANNELS;
struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"a", WS2_ANY, WS2_POLY, 0.f},
    {"b", WS2_ANY, WS2_POLY, 0.f},
    {"select", WS2_GATE, WS2_POLY, 0.f}};
constexpr PortExpect kOut[OUT] = {
    {"out", WS2_ANY, WS2_POLY, 0.f}};
constexpr ParamExpect kParams[2] = {
    {"mode", 0.f, 1.f, 0.f, WS2_LINEAR, 1.f, (WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE)},
    {"fade", 0.f, 50.f, 1.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)}};

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.ab_switch") == 0);
    REQUIRE(std::strcmp(d->name, "A/B Switch") == 0);
    REQUIRE(d->version == 1);
    REQUIRE(d->input_count == IN && d->output_count == OUT && d->param_count == PARAMS);
    for (uint32_t i = 0; i < IN; ++i) {
        REQUIRE(std::strcmp(d->inputs[i].id, kIn[i].id) == 0);
        REQUIRE(d->inputs[i].hint == kIn[i].hint && d->inputs[i].poly == kIn[i].poly);
        REQUIRE(d->inputs[i].unpatched_value == kIn[i].unpatched);
    }
    for (uint32_t i = 0; i < OUT; ++i) {
        REQUIRE(std::strcmp(d->outputs[i].id, kOut[i].id) == 0);
        REQUIRE(d->outputs[i].hint == kOut[i].hint && d->outputs[i].poly == kOut[i].poly);
        REQUIRE(d->outputs[i].unpatched_value == kOut[i].unpatched);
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
        float input[IN][kMaxCh][kFrames]{};
        float output[OUT][kMaxCh][kFrames]{};
    };
    std::unique_ptr<Data> data = std::make_unique<Data>();
    float *input_rows[IN][kMaxCh]{};
    float *output_rows[OUT][kMaxCh]{};
    ws2_signal inputs[IN]{};
    ws2_signal_out outputs[OUT]{};
    float values[PARAMS + 1]{};
    const float *param_rows[PARAMS + 1]{};
    ws2_signal params[PARAMS + 1]{};
    ws2_process ctx{};

    explicit Rig(uint32_t channels, uint32_t rate = 48000) {
        const ws2_config cfg{sizeof(cfg), double(rate), kFrames, kMaxCh, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < IN; ++p) {
            for (uint32_t c = 0; c < kMaxCh; ++c) {
                input_rows[p][c] = data->input[p][c];
                for (uint32_t i = 0; i < kFrames; ++i)
                    data->input[p][c][i] = .8f * std::sin(.05f * float(i) * float(p + c + 1));
            }
            inputs[p] = {sizeof(ws2_signal), input_rows[p], channels, WS2_CONNECTED};
        }
        for (uint32_t p = 0; p < OUT; ++p) {
            for (uint32_t c = 0; c < kMaxCh; ++c) {
                output_rows[p][c] = data->output[p][c];
                for (uint32_t i = 0; i < kFrames; ++i) data->output[p][c][i] = 7.f; // proves the module writes
            }
            outputs[p] = {sizeof(ws2_signal_out), output_rows[p], 1, 0, kMaxCh};
        }
        for (uint32_t p = 0; p < PARAMS; ++p) {
            values[p] = Mod::params[p].initial;
            param_rows[p] = &values[p];
            params[p] = {sizeof(ws2_signal), &param_rows[p], 1, WS2_CONSTANT};
        }
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = rate;
        ctx.channels = channels;
        ctx.input_count = IN;
        ctx.output_count = OUT;
        ctx.param_count = PARAMS;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
    }
    ~Rig() { descriptor->destroy(state); }
    void run(uint32_t frames) {
        ctx.frames = frames;
        int code = WS2_INVALID;
        {
            allocation_watch::Scope no_alloc;
            code = descriptor->process(state, &ctx);
            REQUIRE(no_alloc.allocations() == 0);
        }
        REQUIRE(code == WS2_OK);
        ctx.frame_position += frames;
    }
};

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();
const uint32_t kRates[4] = {44100, 48000, 96000, 192000};

uint32_t expected_n(float ms, uint32_t rate) { return uint32_t(std::lround(ms * float(rate) * 0.001f)); }

// Run the core with constant a, b and a select step at sample 0 (the previous select is low).
void test_core_fade_length() {
    for (uint32_t rate : kRates)
        for (float ms : {1.f, 10.f, 50.f}) {
            ab_switch::AbSwitchCore core;
            core.prepare(float(rate));
            const uint32_t n = expected_n(ms, rate);
            REQUIRE(core.fade_samples(ms) == n);
            // settle on A, then raise select
            for (int i = 0; i < 8; ++i) REQUIRE(core.process(0, 2.f, 6.f, 0.f, false, ms) == 2.f);
            uint32_t k = 0;
            float prev = 2.f;
            for (; k < n + 8; ++k) {
                const float y = core.process(0, 2.f, 6.f, 1.f, false, ms);
                if (y == 6.f) break;
                REQUIRE(y >= prev && y < 6.f); // linear ramp, monotonic
                REQUIRE(std::fabs(y - (2.f + 4.f * float(k) / float(n))) < 1e-4f);
                prev = y;
            }
            REQUIRE(k == n); // the fade is n samples long
            for (int i = 0; i < 8; ++i) REQUIRE(core.process(0, 2.f, 6.f, 1.f, false, ms) == 6.f);
            // and back
            k = 0;
            for (; k < n + 8; ++k)
                if (core.process(0, 2.f, 6.f, 0.f, false, ms) == 2.f) break;
            REQUIRE(k == n);
        }
}

void test_core_fade_zero_and_identity() {
    ab_switch::AbSwitchCore core;
    core.prepare(48000.f);
    REQUIRE(core.fade_samples(0.f) == 0);
    REQUIRE(core.process(0, .3f, -.7f, 0.f, false, 0.f) == .3f);
    REQUIRE(core.process(0, .3f, -.7f, 1.f, false, 0.f) == -.7f); // on the sample
    REQUIRE(core.process(0, .3f, -.7f, 0.f, false, 0.f) == .3f);
    // at rest, with a fade set, the output is == the chosen input for arbitrary values
    float seed = .1234f;
    for (int rep = 0; rep < 2; ++rep) {
        const bool b_side = rep == 1;
        ab_switch::AbSwitchCore c2;
        c2.prepare(44100.f);
        for (int i = 0; i < 3000; ++i) {
            seed = std::fmod(seed * 37.1f + .31f, 7.f);
            const float a = seed - 3.f, b = 1.f / (seed + .01f) - 5.f;
            const float y = c2.process(0, a, b, b_side ? 1.f : 0.f, false, 20.f);
            if (i > 1000) REQUIRE(y == (b_side ? b : a));
        }
    }
}

void test_core_toggle() {
    ab_switch::AbSwitchCore core;
    core.prepare(48000.f);
    auto step = [&](float sel) { return core.process(0, 1.f, 2.f, sel, true, 0.f); };
    REQUIRE(step(0.f) == 1.f);
    REQUIRE(step(1.f) == 2.f); // rising edge flips
    for (int i = 0; i < 10; ++i) REQUIRE(step(1.f) == 2.f); // held high: no flip
    REQUIRE(step(0.f) == 2.f); // falling edge: no flip
    REQUIRE(step(.49f) == 2.f); // below threshold is low
    REQUIRE(step(.5f) == 1.f); // 0.5 is high: edge
    REQUIRE(step(0.f) == 1.f);
    REQUIRE(step(1.f) == 2.f);
    core.reset();
    REQUIRE(step(0.f) == 1.f); // reset chooses A
    // after reset the previous select is low: high on the first sample is an edge
    core.reset();
    REQUIRE(step(1.f) == 2.f);
    // gate mode: select high chooses B, low chooses A
    ab_switch::AbSwitchCore g;
    g.prepare(48000.f);
    REQUIRE(g.process(0, 1.f, 2.f, 1.f, false, 0.f) == 2.f);
    REQUIRE(g.process(0, 1.f, 2.f, 0.f, false, 0.f) == 1.f);
}

void test_core_nonfinite_and_voices() {
    ab_switch::AbSwitchCore core;
    core.prepare(48000.f);
    REQUIRE(core.process(0, kNaN, 5.f, 0.f, false, 0.f) == 0.f);
    REQUIRE(core.process(0, 5.f, kInf, 1.f, false, 0.f) == 0.f);
    REQUIRE(core.process(0, 5.f, -kInf, 1.f, false, 0.f) == 0.f);
    REQUIRE(core.process(0, 5.f, 7.f, kNaN, false, 0.f) == 5.f); // non-finite select is low
    REQUIRE(core.process(0, 5.f, 7.f, kInf, false, 0.f) == 5.f);
    REQUIRE(core.fade_samples(kNaN) == 0);
    REQUIRE(core.fade_samples(-3.f) == 0);
    REQUIRE(core.fade_samples(500.f) == core.fade_samples(50.f)); // clamped
    // voices are independent
    REQUIRE(core.process(3, 1.f, 2.f, 1.f, true, 0.f) == 2.f);
    REQUIRE(core.process(4, 1.f, 2.f, 0.f, true, 0.f) == 1.f);
    REQUIRE(core.process(3, 1.f, 2.f, 1.f, true, 0.f) == 2.f);
}

void set_select(Rig &r, uint32_t frame_from, float value) {
    for (uint32_t c = 0; c < kMaxCh; ++c)
        for (uint32_t i = frame_from; i < kFrames; ++i) r.data->input[2][c][i] = value;
}

void test_module_gate_and_fade() {
    for (uint32_t channels : {1u, 2u, 8u, kMaxCh})
        for (uint32_t rate : kRates) {
            Rig r(channels, rate);
            r.values[0] = 0.f; // gate
            r.values[1] = 1.f; // 1 ms
            const uint32_t n = expected_n(1.f, rate);
            for (uint32_t c = 0; c < kMaxCh; ++c)
                for (uint32_t i = 0; i < kFrames; ++i) {
                    r.data->input[0][c][i] = 2.f;
                    r.data->input[1][c][i] = 6.f;
                }
            set_select(r, 0, 0.f);
            set_select(r, 20, 1.f);
            r.run(kFrames);
            REQUIRE(r.outputs[0].channels == channels);
            for (uint32_t c = 0; c < channels; ++c) {
                for (uint32_t i = 0; i <= 20; ++i) REQUIRE(r.data->output[0][c][i] == 2.f);
                for (uint32_t i = 20 + n; i < kFrames; ++i) REQUIRE(r.data->output[0][c][i] == 6.f);
                REQUIRE(r.data->output[0][c][20 + n - 1] < 6.f);
                REQUIRE(r.data->output[0][c][101] > 2.f);
            }
        }
}

void test_module_fade_zero_and_rest_identity() {
    for (uint32_t channels : {1u, 2u, 8u, kMaxCh}) {
        Rig r(channels);
        r.values[1] = 0.f;
        set_select(r, 0, 0.f);
        set_select(r, 64, 1.f);
        r.run(kFrames);
        for (uint32_t c = 0; c < channels; ++c)
            for (uint32_t i = 0; i < kFrames; ++i)
                REQUIRE(r.data->output[0][c][i] == r.data->input[i < 64 ? 0 : 1][c][i]);
        // with a fade, a settled block is bit-identical to B
        r.values[1] = 20.f; // 960 samples at 48 kHz
        set_select(r, 0, 1.f);
        for (int k = 0; k < 5; ++k) r.run(kFrames);
        for (uint32_t c = 0; c < channels; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(r.data->output[0][c][i] == r.data->input[1][c][i]);
    }
}

void test_module_toggle_edges_only() {
    for (uint32_t channels : {1u, 2u, 8u, kMaxCh}) {
        Rig r(channels);
        r.values[0] = 1.f;
        r.values[1] = 0.f;
        // pulses at 10..19 and 50..59; edges at 10 and 50
        set_select(r, 0, 0.f);
        for (uint32_t i : {10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u, 18u, 19u, 50u, 51u, 52u, 53u, 54u, 55u, 56u, 57u, 58u, 59u})
            for (uint32_t c = 0; c < kMaxCh; ++c) r.data->input[2][c][i] = 1.f;
        r.run(kFrames);
        for (uint32_t c = 0; c < channels; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) {
                const uint32_t expect = (i >= 10 && i < 50) ? 1u : 0u;
                REQUIRE(r.data->output[0][c][i] == r.data->input[expect][c][i]);
            }
        // state carries over blocks: select stays low, so the choice stays
        set_select(r, 0, 0.f);
        r.run(kFrames);
        for (uint32_t c = 0; c < channels; ++c) REQUIRE(r.data->output[0][c][kFrames - 1] == r.data->input[0][c][kFrames - 1]);
        // reset chooses A even after a flip
        set_select(r, 0, 0.f);
        r.data->input[2][0][0] = 1.f;
        r.run(kFrames);
        REQUIRE(r.data->output[0][0][1] == r.data->input[1][0][1]);
        r.descriptor->reset(r.state);
        set_select(r, 0, 0.f);
        r.run(kFrames);
        REQUIRE(r.data->output[0][0][5] == r.data->input[0][0][5]);
        // after reset the previous select is low: high on sample 0 is an edge
        r.descriptor->reset(r.state);
        r.data->input[2][0][0] = 1.f;
        for (uint32_t i = 1; i < 4; ++i) r.data->input[2][0][i] = 1.f;
        r.run(kFrames);
        REQUIRE(r.data->output[0][0][0] == r.data->input[1][0][0]);
    }
}

void test_module_nonfinite_and_state() {
    Rig r(2);
    r.values[1] = 0.f;
    r.data->input[0][0][5] = kNaN;
    r.data->input[1][0][5] = kInf;
    r.run(kFrames);
    REQUIRE(r.data->output[0][0][5] == 0.f);
    // an unpatched (zero) a and b give 0 on every channel
    for (uint32_t c = 0; c < 2; ++c)
        for (uint32_t i = 0; i < kFrames; ++i)
            if (i != 5 || c != 0) REQUIRE(std::isfinite(r.data->output[0][c][i]));
}
} // namespace

int main() {
    test_descriptor();
    test_core_fade_length();
    test_core_fade_zero_and_identity();
    test_core_toggle();
    test_core_nonfinite_and_voices();
    test_module_gate_and_fade();
    test_module_fade_zero_and_rest_identity();
    test_module_toggle_edges_only();
    test_module_nonfinite_and_state();
    std::puts("A/B Switch: descriptor, core, fade lengths, identity, toggle, non-finite, no allocations PASS");
}

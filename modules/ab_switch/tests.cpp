// SPDX-License-Identifier: GPL-3.0-only
// Scaffold tests (LOGIC-0): descriptor, stub outputs 0 and no allocation. LOGIC-6 adds the DSP tests.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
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

    explicit Rig(uint32_t channels) {
        const ws2_config cfg{sizeof(cfg), 48000, kFrames, kMaxCh, 123, nullptr, 0};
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
                for (uint32_t i = 0; i < kFrames; ++i) data->output[p][c][i] = 7.f; // proves the stub writes
            }
            outputs[p] = {sizeof(ws2_signal_out), output_rows[p], 1, 0, kMaxCh};
        }
        for (uint32_t p = 0; p < PARAMS; ++p) {
            values[p] = Mod::params[p].initial;
            param_rows[p] = &values[p];
            params[p] = {sizeof(ws2_signal), &param_rows[p], 1, WS2_CONSTANT};
        }
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = 48000;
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

void test_stub_outputs_zero() {
    for (uint32_t channels : {1u, 2u, 8u, kMaxCh}) {
        Rig r(channels);
        r.run(kFrames);
        for (uint32_t k = 0; k < OUT; ++k) {
            REQUIRE(r.outputs[k].channels >= 1 && r.outputs[k].channels <= kMaxCh);
            for (uint32_t c = 0; c < r.outputs[k].channels; ++c)
                for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(r.data->output[k][c][i] == 0.f);
        }
        r.descriptor->reset(r.state);
        r.run(kFrames / 2);
    }
}
} // namespace

int main() {
    test_descriptor();
    test_stub_outputs_zero();
    std::puts("A/B Switch scaffold: descriptor, stub outputs 0 and no allocations PASS");
}

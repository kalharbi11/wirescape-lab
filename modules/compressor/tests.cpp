// SPDX-License-Identifier: GPL-3.0-only
// Scaffold tests (MIX-0): descriptor, stub passthrough and no allocation. MIX-2 adds the DSP tests.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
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

    Rig() {
        const ws2_config cfg{sizeof(cfg), 48000, kFrames, 1, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < IN; ++p) {
            input_rows[p] = data->input[p];
            inputs[p] = {sizeof(ws2_signal), &input_rows[p], 1, WS2_CONSTANT};
            for (uint32_t i = 0; i < kFrames; ++i)
                data->input[p][i] = .8f * std::sin(.05f * float(i) * float(p + 1)) + .01f * float(p);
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
        ctx.sample_rate = 48000;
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
    float in(uint32_t port, uint32_t frame) const { return data->input[port][frame]; }
    float out(uint32_t port, uint32_t frame) const { return data->output[port][frame]; }
};

void test_stub_passthrough() {
    Rig r;
    r.connect(0);
    // Both inputs patched: each side passes through exactly.
    r.connect(1);
    r.run(kFrames);
    for (uint32_t i = 0; i < kFrames; ++i) {
        REQUIRE(r.out(0, i) == r.in(0, i));
        REQUIRE(r.out(1, i) == r.in(1, i));
    }
    // Right unpatched: it reads left.
    r.inputs[1].flags = WS2_CONSTANT;
    r.run(kFrames);
    for (uint32_t i = 0; i < kFrames; ++i) {
        REQUIRE(r.out(0, i) == r.in(0, i));
        REQUIRE(r.out(1, i) == r.in(0, i));
    }
    for (uint32_t k = 2; k < OUT; ++k)
        for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(r.out(k, i) == 0.f);
    // Reset leaves the stub unchanged and still allocation-free.
    r.descriptor->reset(r.state);
    r.run(kFrames);
}
} // namespace

int main() {
    test_descriptor();
    test_stub_passthrough();
    std::puts("Compressor scaffold: descriptor, stub passthrough and no allocations PASS");
}

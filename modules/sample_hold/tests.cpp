// SPDX-License-Identifier: GPL-3.0-only
// Tests: descriptor (LOGIC-0) and the 0039 8.1 behaviour (LOGIC-5).
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>
#include <memory>

namespace {
using Mod = sample_hold::SampleHold;
constexpr uint32_t kFrames = 256, IN = 2, OUT = 1, PARAMS = 1, kMaxCh = WS2_MAX_CHANNELS;
struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"in", WS2_CV_BI, WS2_POLY, 0.f},
    {"trigger", WS2_GATE, WS2_POLY, 0.f}};
constexpr PortExpect kOut[OUT] = {
    {"out", WS2_CV_BI, WS2_POLY, 0.f}};
constexpr ParamExpect kParams[1] = {
    {"mode", 0.f, 1.f, 0.f, WS2_LINEAR, 1.f, (WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE)}};

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.sample_hold") == 0);
    REQUIRE(std::strcmp(d->name, "Sample & Hold") == 0);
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
                for (uint32_t i = 0; i < kFrames; ++i) data->output[p][c][i] = 7.f; // proves process writes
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

using sample_hold::SampleHoldCore;
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN(), kInf = std::numeric_limits<float>::infinity();

// Reference-free helpers: signal for channel c at frame i.
float in_at(uint32_t c, uint32_t i) { return .5f * std::sin(.07f * float(i) + float(c)) + .1f * float(c); }
bool trig_at(uint32_t c, uint32_t i) { return ((i + 3 * c) % 37) < 5; } // rising edges at i = 37k - 3c

void core_run(SampleHoldCore &core, uint32_t channels, bool track, std::vector<float> &out) {
    out.assign(size_t(channels) * kFrames, 0.f);
    for (uint32_t c = 0; c < channels; ++c)
        for (uint32_t i = 0; i < kFrames; ++i)
            out[size_t(c) * kFrames + i] = core.step(c, in_at(c, i), trig_at(c, i) ? 1.f : 0.f, track);
}

float expected(uint32_t c, uint32_t i, bool track) {
    float held = 0.f;
    bool prev = false;
    for (uint32_t k = 0; k <= i; ++k) {
        const bool h = trig_at(c, k);
        if (track ? h : (h && !prev)) held = in_at(c, k);
        prev = h;
    }
    return held;
}

void test_core_sample_and_track() {
    for (uint32_t channels : {1u, 2u, 8u, kMaxCh})
        for (bool track : {false, true}) {
            SampleHoldCore core;
            std::vector<float> out;
            core_run(core, channels, track, out);
            for (uint32_t c = 0; c < channels; ++c)
                for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(out[size_t(c) * kFrames + i] == expected(c, i, track));
        }
}

void test_core_rules() {
    SampleHoldCore core;
    REQUIRE(core.step(0, .5f, 0.f, false) == 0.f); // held value 0 after reset
    REQUIRE(core.step(0, .7f, .49f, false) == 0.f); // below threshold: low
    REQUIRE(core.step(0, .7f, .5f, false) == .7f);  // threshold is high
    REQUIRE(core.step(0, .2f, 1.f, false) == .7f);  // still high: no new edge
    REQUIRE(core.step(0, .2f, 0.f, false) == .7f);
    REQUIRE(core.step(0, -.3f, 1.f, false) == -.3f);
    // reset: held 0 and previous trigger low, so a trigger already high is an edge
    core.reset();
    REQUIRE(core.step(0, .4f, 1.f, false) == .4f);
    core.reset();
    REQUIRE(core.step(0, .4f, 0.f, false) == 0.f);
    // non-finite input reads as 0; non-finite trigger is low
    core.reset();
    REQUIRE(core.step(1, .9f, 1.f, false) == .9f);
    REQUIRE(core.step(1, kNaN, 0.f, false) == .9f);
    REQUIRE(core.step(1, kNaN, 1.f, false) == 0.f);
    REQUIRE(core.step(1, .6f, 0.f, false) == 0.f);
    REQUIRE(core.step(1, kInf, 1.f, false) == 0.f);
    REQUIRE(core.step(1, .6f, 0.f, false) == 0.f);
    REQUIRE(core.step(1, .6f, kNaN, false) == 0.f);
    REQUIRE(core.step(1, .6f, 1.f, false) == .6f);
    // clamp
    REQUIRE(core.step(2, 100.f, 1.f, false) == 16.f);
    REQUIRE(core.step(2, -100.f, 0.f, false) == 16.f);
    REQUIRE(core.step(2, -100.f, 1.f, false) == -16.f);
    // track: ramp follows while high, holds while low
    core.reset();
    float last = 0.f;
    for (uint32_t i = 0; i < 100; ++i) {
        const bool high = (i / 10) % 2 == 0;
        const float x = .01f * float(i), o = core.step(3, x, high ? 1.f : 0.f, true);
        if (high) { REQUIRE(o == x); last = x; } else REQUIRE(o == last);
    }
}

// Run the descriptor with block splits; every split position is a block boundary.
void test_descriptor_dsp() {
    for (uint32_t channels : {1u, 2u, 8u, kMaxCh})
        for (float mode : {0.f, 1.f})
            for (uint32_t split : {1u, 2u, 3u, 5u, 36u, 37u, 38u, 64u, 127u, 255u}) {
                Rig r(channels);
                r.values[0] = mode;
                for (uint32_t c = 0; c < kMaxCh; ++c)
                    for (uint32_t i = 0; i < kFrames; ++i) {
                        r.data->input[0][c][i] = in_at(c, i);
                        r.data->input[1][c][i] = trig_at(c, i) ? 1.f : 0.f;
                    }
                // the rig points each port at the row starts; advance them per block
                std::vector<float> got[kMaxCh];
                uint32_t pos = 0;
                while (pos < kFrames) {
                    const uint32_t n = std::min(pos == 0 ? split : kFrames - pos, kFrames - pos);
                    for (uint32_t p = 0; p < IN; ++p)
                        for (uint32_t c = 0; c < kMaxCh; ++c) r.input_rows[p][c] = r.data->input[p][c] + pos;
                    for (uint32_t c = 0; c < kMaxCh; ++c) r.output_rows[0][c] = r.data->output[0][c] + pos;
                    r.run(n);
                    pos += n;
                }
                REQUIRE(r.outputs[0].channels == channels);
                for (uint32_t c = 0; c < channels; ++c)
                    for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(r.data->output[0][c][i] == expected(c, i, mode >= .5f));
            }
}

void test_descriptor_reset_and_state() {
    Rig r(2);
    r.run(kFrames);
    r.descriptor->reset(r.state);
    for (uint32_t c = 0; c < 2; ++c)
        for (uint32_t i = 0; i < kFrames; ++i) { r.data->input[0][c][i] = .5f; r.data->input[1][c][i] = 0.f; }
    r.run(32);
    for (uint32_t c = 0; c < 2; ++c)
        for (uint32_t i = 0; i < 32; ++i) REQUIRE(r.data->output[0][c][i] == 0.f);
}
} // namespace

int main() {
    test_descriptor();
    test_core_sample_and_track();
    test_core_rules();
    test_descriptor_dsp();
    test_descriptor_reset_and_state();
    std::puts("Sample & Hold: descriptor, core, descriptor DSP at block splits, rules and no allocations PASS");
}

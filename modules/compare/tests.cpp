// SPDX-License-Identifier: GPL-3.0-only
// Compare tests (LOGIC-0 descriptor checks; LOGIC-1 DSP tests, proposal 0039 section 8.1).
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "core.h"
#include "dsp.h"
#include <limits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

namespace {
using Mod = compare::Compare;
constexpr uint32_t kFrames = 256, IN = 2, OUT = 2, PARAMS = 2, kMaxCh = WS2_MAX_CHANNELS;
struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"a", WS2_CV_BI, WS2_POLY, 0.f},
    {"b", WS2_CV_BI, WS2_POLY, 0.f}};
constexpr PortExpect kOut[OUT] = {
    {"greater", WS2_GATE, WS2_POLY, 0.f},
    {"less", WS2_GATE, WS2_POLY, 0.f}};
constexpr ParamExpect kParams[2] = {
    {"threshold", -1.f, 1.f, 0.f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)},
    {"hysteresis", 0.f, 0.5f, 0.01f, WS2_LINEAR, 0.f, (WS2_MODULATABLE | WS2_AUTOMATABLE)}};

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.compare") == 0);
    REQUIRE(std::strcmp(d->name, "Compare") == 0);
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
        const ws2_config cfg{sizeof(cfg), rate, kFrames, kMaxCh, 123, nullptr, 0};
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

// Drives a/b/threshold/hysteresis from per-sample functions and returns the gates.
struct Result { float g[kMaxCh][kFrames]; float l[kMaxCh][kFrames]; uint32_t channels; };

template <class A, class B>
void drive(Rig &r, A fa, B fb, float thr, float hyst, Result &out) {
    for (uint32_t c = 0; c < kMaxCh; ++c)
        for (uint32_t i = 0; i < kFrames; ++i) {
            r.data->input[0][c][i] = fa(c, i);
            r.data->input[1][c][i] = fb(c, i);
        }
    r.values[0] = thr;
    r.values[1] = hyst;
    r.run(kFrames);
    REQUIRE(r.outputs[0].channels == r.ctx.channels && r.outputs[1].channels == r.ctx.channels);
    out.channels = r.outputs[0].channels;
    for (uint32_t c = 0; c < out.channels; ++c)
        for (uint32_t i = 0; i < kFrames; ++i) {
            out.g[c][i] = r.data->output[0][c][i];
            out.l[c][i] = r.data->output[1][c][i];
        }
}

void check_gates(const Result &x) {
    for (uint32_t c = 0; c < x.channels; ++c)
        for (uint32_t i = 0; i < kFrames; ++i) {
            REQUIRE(x.g[c][i] == 0.f || x.g[c][i] == 1.f);
            REQUIRE(x.l[c][i] == 1.f - x.g[c][i]); // complement on every sample
        }
}

void test_core_band() {
    compare::CompareCore k;
    // threshold 0.2, hysteresis 0.2: on above 0.3, off below 0.1.
    REQUIRE(!k.step(0, .25f, 0.f, .2f, .2f));
    REQUIRE(!k.step(0, .30f, 0.f, .2f, .2f)); // exactly on the edge: not above
    REQUIRE(k.step(0, .31f, 0.f, .2f, .2f));
    REQUIRE(k.step(0, .15f, 0.f, .2f, .2f));  // inside the band holds on
    REQUIRE(k.step(0, .10f, 0.f, .2f, .2f));  // exactly on the lower edge holds
    REQUIRE(!k.step(0, .09f, 0.f, .2f, .2f));
    REQUIRE(!k.step(0, .25f, 0.f, .2f, .2f)); // inside the band holds off
    REQUIRE(!k.step(1, .25f, 0.f, .2f, .2f)); // voices are independent
    // b is subtracted
    REQUIRE(k.step(2, 1.f, .5f, 0.f, 0.f));
    REQUIRE(!k.step(2, .5f, 1.f, 0.f, 0.f));
}

void test_core_zero_hysteresis_strict() {
    compare::CompareCore k;
    REQUIRE(!k.step(0, 0.f, 0.f, 0.f, 0.f)); // equal is not greater
    REQUIRE(k.step(0, 1e-6f, 0.f, 0.f, 0.f));
    REQUIRE(!k.step(0, 0.f, 0.f, 0.f, 0.f)); // no hold at h = 0
    REQUIRE(!k.step(0, .5f, .5f, .5f - .5f, 0.f));
    REQUIRE(!k.step(0, .3f, 0.f, .3f, 0.f));
    REQUIRE(k.step(0, .3001f, 0.f, .3f, 0.f));
    REQUIRE(!k.step(0, .3f, 0.f, .3f, 0.f));
}

void test_core_nonfinite_and_reset() {
    compare::CompareCore k;
    REQUIRE(!k.step(0, kNaN, 0.f, 0.f, 0.f));   // NaN reads as 0: 0 - 0 is not > 0
    REQUIRE(k.step(0, 1.f, kNaN, 0.f, 0.f));    // b NaN -> 0, so 1 > 0
    REQUIRE(!k.step(0, kInf, kInf, 0.f, 0.f));  // both 0
    REQUIRE(k.step(0, 1.f, 0.f, kNaN, kNaN));   // non-finite params read as 0
    k.reset();
    REQUIRE(!k.high[0]);
    k.step(0, 1.f, 0.f, 0.f, .5f);
    REQUIRE(k.high[0]);
    k.reset();
    // after reset the previous value is low: an input inside the band stays low
    REQUIRE(!k.step(0, .1f, 0.f, 0.f, .5f));
    // negative hysteresis acts as 0
    REQUIRE(k.step(0, .1f, 0.f, 0.f, -1.f));
    REQUIRE(!k.step(0, 0.f, 0.f, 0.f, -1.f));
}

void test_descriptor_band_and_complement() {
    for (uint32_t rate : {22050u, 44100u, 48000u, 96000u})
        for (uint32_t channels : {1u, 2u, 8u, kMaxCh}) {
            Rig r(channels, rate);
            Result x{};
            // a is a ramp from -0.5 to 0.5 over the block; b = 0; threshold 0, hysteresis 0.2.
            auto ramp = [](uint32_t, uint32_t i) { return -.5f + float(i) / float(kFrames - 1); };
            auto zero = [](uint32_t, uint32_t) { return 0.f; };
            drive(r, ramp, zero, 0.f, .2f, x);
            check_gates(x);
            for (uint32_t c = 0; c < channels; ++c)
                for (uint32_t i = 0; i < kFrames; ++i) {
                    const float v = ramp(c, i);
                    if (v > .1f) REQUIRE(x.g[c][i] == 1.f);
                    else REQUIRE(x.g[c][i] == 0.f); // rising: off until above +0.1
                }
            // falling ramp, state carries over the block boundary: on at the start holds in the band.
            auto up = [](uint32_t, uint32_t) { return .5f; };
            drive(r, up, zero, 0.f, .2f, x);
            auto fall = [](uint32_t, uint32_t i) { return .5f - float(i) / float(kFrames - 1); };
            drive(r, fall, zero, 0.f, .2f, x);
            check_gates(x);
            for (uint32_t c = 0; c < channels; ++c)
                for (uint32_t i = 0; i < kFrames; ++i) {
                    const float v = fall(c, i);
                    if (v < -.1f) REQUIRE(x.g[c][i] == 0.f);
                    else if (v > .1f) REQUIRE(x.g[c][i] == 1.f);
                    else REQUIRE(x.g[c][i] == 1.f); // holds on through the band
                }
            REQUIRE(x.g[0][kFrames - 1] == 0.f);
            // h = 0 is strict
            auto eq = [](uint32_t, uint32_t) { return .25f; };
            drive(r, eq, eq, 0.f, 0.f, x);
            check_gates(x);
            for (uint32_t c = 0; c < channels; ++c)
                for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(x.g[c][i] == 0.f);
            drive(r, eq, eq, -.5f, 0.f, x); // d = 0 > -0.5
            for (uint32_t c = 0; c < channels; ++c)
                for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(x.g[c][i] == 1.f);
            // per-voice independence: voice c gets level c/16 - 0.5 against threshold 0
            auto lvl = [](uint32_t c, uint32_t) { return float(c) / 16.f - .5f; };
            drive(r, lvl, zero, 0.f, 0.f, x);
            for (uint32_t c = 0; c < channels; ++c)
                REQUIRE(x.g[c][5] == (lvl(c, 0) > 0.f ? 1.f : 0.f));
            // reset: previous value low
            drive(r, up, zero, 0.f, .2f, x);
            REQUIRE(x.g[0][kFrames - 1] == 1.f);
            r.descriptor->reset(r.state);
            auto inband = [](uint32_t, uint32_t) { return .05f; };
            drive(r, inband, zero, 0.f, .2f, x);
            for (uint32_t c = 0; c < channels; ++c)
                for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(x.g[c][i] == 0.f);
        }
}

void test_descriptor_nonfinite() {
    Rig r(2);
    Result x{};
    auto bad = [](uint32_t c, uint32_t i) {
        const float v[4] = {kNaN, kInf, -kInf, 1.f};
        return v[(c + i) & 3];
    };
    auto zero = [](uint32_t, uint32_t) { return 0.f; };
    drive(r, bad, zero, 0.f, 0.f, x);
    check_gates(x);
    for (uint32_t c = 0; c < 2; ++c)
        for (uint32_t i = 0; i < kFrames; ++i)
            REQUIRE(x.g[c][i] == (((c + i) & 3) == 3 ? 1.f : 0.f));
    drive(r, zero, bad, 0.f, 0.f, x);
    for (uint32_t c = 0; c < 2; ++c)
        for (uint32_t i = 0; i < kFrames; ++i)
            REQUIRE(x.g[c][i] == 0.f);
}

} // namespace

int main() {
    test_descriptor();
    test_core_band();
    test_core_zero_hysteresis_strict();
    test_core_nonfinite_and_reset();
    test_descriptor_band_and_complement();
    test_descriptor_nonfinite();
    std::puts("Compare: descriptor, band, strict h=0, complement, edge rules and no allocations PASS");
}

// SPDX-License-Identifier: GPL-3.0-only
// Min/Max tests (LOGIC-3, proposal 0039 section 8.1): core maths directly, then through the descriptor.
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
using Mod = min_max::MinMax;
using Core = min_max::MinMaxCore;
constexpr uint32_t kFrames = 256, IN = 2, OUT = 2, PARAMS = 0, kMaxCh = WS2_MAX_CHANNELS;
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();
constexpr double kRates[4] = {44100., 48000., 96000., 192000.};
constexpr uint32_t kChannels[4] = {1u, 2u, 8u, kMaxCh};

struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"a", WS2_CV_BI, WS2_POLY, 0.f},
    {"b", WS2_CV_BI, WS2_POLY, 0.f}};
constexpr PortExpect kOut[OUT] = {
    {"min", WS2_CV_BI, WS2_POLY, 0.f},
    {"max", WS2_CV_BI, WS2_POLY, 0.f}};
constexpr ParamExpect kParams[1] = {};

// Reference: std::min / std::max on the same sample, non-finite read as 0, clamped to +-16.
float ref_limit(float x) { return std::clamp(x, -16.f, 16.f); }
float ref_read(float x) { return std::isfinite(x) ? x : 0.f; }
float ref_min(float a, float b) { return ref_limit(std::min(ref_read(a), ref_read(b))); }
float ref_max(float a, float b) { return ref_limit(std::max(ref_read(a), ref_read(b))); }

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.min_max") == 0);
    REQUIRE(std::strcmp(d->name, "Min/Max") == 0);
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

// Core, directly: sweep against std::min / std::max (both inside +-16, so the clamp is a no-op).
void test_core_sweep() {
    uint32_t n = 0;
    for (int ia = -160; ia <= 160; ++ia) {
        for (int ib = -160; ib <= 160; ++ib) {
            const float a = float(ia) * 0.1f, b = float(ib) * 0.1f;
            float lo = 0.f, hi = 0.f;
            Core::pair(a, b, lo, hi);
            REQUIRE(lo == std::min(a, b));
            REQUIRE(hi == std::max(a, b));
            REQUIRE(lo <= hi);
            ++n;
        }
    }
    REQUIRE(n == 321u * 321u);
}

// Core, directly: values outside +-16 are clamped, and lo <= hi still holds.
void test_core_clamp() {
    float lo = 0.f, hi = 0.f;
    Core::pair(100.f, -100.f, lo, hi);
    REQUIRE(lo == -16.f && hi == 16.f);
    Core::pair(16.f, 16.f, lo, hi);
    REQUIRE(lo == 16.f && hi == 16.f);
    Core::pair(-17.5f, 3.f, lo, hi);
    REQUIRE(lo == -16.f && hi == 3.f);
    for (float a = -40.f; a <= 40.f; a += 0.73f)
        for (float b = -40.f; b <= 40.f; b += 0.61f) {
            Core::pair(a, b, lo, hi);
            REQUIRE(lo <= hi && lo >= -16.f && hi <= 16.f);
            REQUIRE(lo == ref_min(a, b) && hi == ref_max(a, b));
        }
}

// Core: a NaN or infinite input reads as 0, on either side, and in both positions.
void test_core_nonfinite() {
    float lo = 9.f, hi = 9.f;
    Core::pair(kNaN, 0.5f, lo, hi);
    REQUIRE(lo == 0.f && hi == 0.5f);
    Core::pair(0.5f, kNaN, lo, hi);
    REQUIRE(lo == 0.f && hi == 0.5f);
    Core::pair(kNaN, -3.f, lo, hi);
    REQUIRE(lo == -3.f && hi == 0.f);
    Core::pair(kNaN, kNaN, lo, hi);
    REQUIRE(lo == 0.f && hi == 0.f);
    Core::pair(kInf, 2.f, lo, hi);
    REQUIRE(lo == 0.f && hi == 2.f);
    Core::pair(-kInf, 2.f, lo, hi);
    REQUIRE(lo == 0.f && hi == 2.f);
    Core::pair(kInf, -kInf, lo, hi);
    REQUIRE(lo == 0.f && hi == 0.f);
    REQUIRE(Core::read(kNaN) == 0.f && Core::read(-kInf) == 0.f && Core::read(1.25f) == 1.25f);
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

    Rig(uint32_t channels, double rate) {
        const ws2_config cfg{sizeof(cfg), rate, kFrames, kMaxCh, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < IN; ++p) {
            for (uint32_t c = 0; c < kMaxCh; ++c) input_rows[p][c] = data->input[p][c];
            inputs[p] = {sizeof(ws2_signal), input_rows[p], channels, WS2_CONNECTED};
        }
        for (uint32_t p = 0; p < OUT; ++p) {
            for (uint32_t c = 0; c < kMaxCh; ++c) {
                output_rows[p][c] = data->output[p][c];
                for (uint32_t i = 0; i < kFrames; ++i) data->output[p][c][i] = 7.f; // proves the write
            }
            outputs[p] = {sizeof(ws2_signal_out), output_rows[p], 1, 0, kMaxCh};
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
    void run(uint32_t frames = kFrames) {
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

// Fill input port p, channel c with a deterministic signal that sweeps through and past +-16.
void fill(Rig &r, uint32_t p, uint32_t c, uint32_t salt) {
    for (uint32_t i = 0; i < kFrames; ++i) {
        const float t = float(i + 97 * salt);
        r.data->input[p][c][i] = 24.f * std::sin(.031f * t * float(p + c + 1)) +
                                 (i % 17 == 0 ? 3.f : 0.f);
    }
}

// Through the descriptor: every channel count and sample rate; outputs match the reference bit for bit,
// lo <= hi on every sample, and the output carries the block's channel count.
void test_descriptor_sweep() {
    for (double rate : kRates) {
        for (uint32_t channels : kChannels) {
            Rig r(channels, rate);
            for (uint32_t p = 0; p < IN; ++p)
                for (uint32_t c = 0; c < channels; ++c) fill(r, p, c, c + 3 * p);
            for (uint32_t block = 0; block < 3; ++block) {
                r.run();
                REQUIRE(r.outputs[0].channels == channels && r.outputs[1].channels == channels);
                for (uint32_t c = 0; c < channels; ++c)
                    for (uint32_t i = 0; i < kFrames; ++i) {
                        const float a = r.data->input[0][c][i], b = r.data->input[1][c][i];
                        const float lo = r.data->output[0][c][i], hi = r.data->output[1][c][i];
                        REQUIRE(same_element(lo, ref_min(a, b)));
                        REQUIRE(same_element(hi, ref_max(a, b)));
                        REQUIRE(lo <= hi);
                    }
            }
        }
    }
}

// Through the descriptor: a mono input is broadcast across a 8-channel block, as the SDK does for every module.
void test_descriptor_broadcast() {
    Rig r(kMaxCh, 48000.);
    fill(r, 0, 0, 1);
    for (uint32_t c = 0; c < kMaxCh; ++c) fill(r, 1, c, 5 + c);
    r.inputs[0].channels = 1;
    r.run();
    for (uint32_t c = 0; c < kMaxCh; ++c)
        for (uint32_t i = 0; i < kFrames; ++i) {
            REQUIRE(same_element(r.data->output[0][c][i], ref_min(r.data->input[0][0][i], r.data->input[1][c][i])));
            REQUIRE(same_element(r.data->output[1][c][i], ref_max(r.data->input[0][0][i], r.data->input[1][c][i])));
        }
}

// Through the descriptor: NaN and infinity read as 0; CV is clamped to +-16 on both outputs.
void test_descriptor_edges() {
    Rig r(2, 48000.);
    const float specials[4] = {kNaN, kInf, -kInf, 40.f};
    for (uint32_t c = 0; c < 2; ++c)
        for (uint32_t i = 0; i < kFrames; ++i) {
            r.data->input[0][c][i] = specials[i % 4];
            r.data->input[1][c][i] = (i % 3 == 0) ? kNaN : -5.f * float(c + 1);
        }
    r.run();
    for (uint32_t c = 0; c < 2; ++c)
        for (uint32_t i = 0; i < kFrames; ++i) {
            const float lo = r.data->output[0][c][i], hi = r.data->output[1][c][i];
            REQUIRE(std::isfinite(lo) && std::isfinite(hi));
            REQUIRE(same_element(lo, ref_min(r.data->input[0][c][i], r.data->input[1][c][i])));
            REQUIRE(same_element(hi, ref_max(r.data->input[0][c][i], r.data->input[1][c][i])));
            REQUIRE(lo <= hi && lo >= -16.f && hi <= 16.f);
        }
}

// Unpatched b: the host reads the port default, so with a zero default min = min(a, 0) and max = max(a, 0).
void test_unpatched_input() {
    Rig r(2, 48000.);
    fill(r, 0, 0, 2);
    fill(r, 0, 1, 4);
    for (uint32_t c = 0; c < 2; ++c)
        for (uint32_t i = 0; i < kFrames; ++i) r.data->input[1][c][i] = 0.f;
    r.inputs[1].flags = 0;
    r.run();
    for (uint32_t c = 0; c < 2; ++c)
        for (uint32_t i = 0; i < kFrames; ++i) {
            const float a = r.data->input[0][c][i];
            REQUIRE(same_element(r.data->output[0][c][i], ref_min(a, 0.f)));
            REQUIRE(same_element(r.data->output[1][c][i], ref_max(a, 0.f)));
        }
}

// reset(): the module is stateless, so after reset the same input gives the same output, bit for bit.
void test_reset_recovers() {
    Rig r(8, 96000.);
    for (uint32_t c = 0; c < 8; ++c) {
        fill(r, 0, c, c);
        fill(r, 1, c, c + 9);
    }
    r.run();
    static float first[OUT][kMaxCh][kFrames];
    for (uint32_t k = 0; k < OUT; ++k)
        for (uint32_t c = 0; c < 8; ++c)
            std::memcpy(first[k][c], r.data->output[k][c], sizeof(first[k][c]));
    r.descriptor->reset(r.state);
    for (uint32_t c = 0; c < 8; ++c)
        for (uint32_t k = 0; k < OUT; ++k)
            for (uint32_t i = 0; i < kFrames; ++i) r.data->output[k][c][i] = 7.f;
    r.run();
    for (uint32_t k = 0; k < OUT; ++k)
        for (uint32_t c = 0; c < 8; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(same_element(first[k][c][i], r.data->output[k][c][i]));
}

// save_state writes a version word only (4 bytes); load_state accepts it and rejects other versions.
void test_state_version_word() {
    Rig r(1, 48000.);
    Bytes bytes;
    ws2_writer w{sizeof(w), &bytes, sink};
    REQUIRE(r.descriptor->save_state(r.state, &w) == WS2_OK);
    REQUIRE(bytes.size() == 4);
    Source good{&bytes, 0};
    ws2_reader rd{sizeof(rd), &good, source, uint32_t(bytes.size())};
    REQUIRE(r.descriptor->load_state(r.state, &rd) == WS2_OK);

    Bytes other;
    other.push_back(2); other.push_back(0); other.push_back(0); other.push_back(0);
    Source bad{&other, 0};
    ws2_reader rb{sizeof(rb), &bad, source, uint32_t(other.size())};
    REQUIRE(r.descriptor->load_state(r.state, &rb) != WS2_OK);
}

} // namespace

int main() {
    test_descriptor();
    test_core_sweep();
    test_core_clamp();
    test_core_nonfinite();
    test_descriptor_sweep();
    test_descriptor_broadcast();
    test_descriptor_edges();
    test_unpatched_input();
    test_reset_recovers();
    test_state_version_word();
    std::puts("Min/Max PASS: descriptor, core sweep and clamp, non-finite, channels 1/2/8/16 at four rates, broadcast, unpatched, reset, state, no allocations");
}

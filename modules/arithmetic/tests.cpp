// SPDX-License-Identifier: GPL-3.0-only
// Arithmetic tests (LOGIC-4, proposal 0039 section 8.1): descriptor, core maths against reference maths,
// the clamp, the unconnected-b product, non-finite reads, reset, state, and no allocation in process.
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
using Mod = arithmetic::Arithmetic;
using Core = arithmetic::ArithmeticCore;
constexpr uint32_t kFrames = 256, IN = 2, OUT = 3, PARAMS = 0, kMaxCh = WS2_MAX_CHANNELS;
struct PortExpect { const char *id; uint32_t hint, poly; float unpatched; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr PortExpect kIn[IN] = {
    {"a", WS2_CV_BI, WS2_POLY, 0.f},
    {"b", WS2_CV_BI, WS2_POLY, 0.f}};
constexpr PortExpect kOut[OUT] = {
    {"sum", WS2_CV_BI, WS2_POLY, 0.f},
    {"difference", WS2_CV_BI, WS2_POLY, 0.f},
    {"product", WS2_CV_BI, WS2_POLY, 0.f}};
constexpr ParamExpect kParams[1] = {};

constexpr float kInf = std::numeric_limits<float>::infinity();
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

// Reference maths: double arithmetic is exact for float + float, float - float and float * float (the
// product of two 24-bit significands fits in 53 bits), so one rounding to float gives the correctly
// rounded float result, bit for bit what the module must produce, before the clamp.
float ref_clamp(double x) {
    if (x > 16.) return 16.f;
    if (x < -16.) return -16.f;
    return static_cast<float>(x);
}
float ref_read(float x) { return std::isfinite(x) ? x : 0.f; }

bool same_bits(float x, float y) { return std::memcmp(&x, &y, sizeof(float)) == 0; }

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.arithmetic") == 0);
    REQUIRE(std::strcmp(d->name, "Arithmetic") == 0);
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

// Core maths directly: exact results against reference maths over a dense grid of operands.
void test_core_exact_against_reference() {
    const float samples[] = {0.f, -0.f, 1.f, -1.f, .5f, -.5f, .1f, -.3f, 3.25f, -7.5f, 15.9f, -15.9f,
                             16.f, -16.f, 16.5f, -20.f, 40.f, -40.f, 1e-30f, 1e30f, -1e30f, 1.2345678f};
    for (float a : samples) {
        for (float b : samples) {
            const auto r = Core::frame(a, b, true);
            REQUIRE(same_bits(r.sum, ref_clamp(double(a) + double(b))));
            REQUIRE(same_bits(r.difference, ref_clamp(double(a) - double(b))));
            REQUIRE(same_bits(r.product, ref_clamp(double(a) * double(b))));
        }
    }
    // A sweep of in-range values: no clamp, so the results are exact float results.
    for (int i = -200; i <= 200; ++i) {
        for (int j = -200; j <= 200; ++j) {
            const float a = .07f * float(i), b = .08f * float(j);
            const auto r = Core::frame(a, b, true);
            REQUIRE(same_bits(r.sum, ref_clamp(double(a) + double(b))));
            REQUIRE(same_bits(r.difference, ref_clamp(double(a) - double(b))));
            REQUIRE(same_bits(r.product, ref_clamp(double(a) * double(b))));
        }
    }
    // Spot values a reader can check by hand.
    REQUIRE(Core::frame(2.f, 3.f, true).sum == 5.f);
    REQUIRE(Core::frame(2.f, 3.f, true).difference == -1.f);
    REQUIRE(Core::frame(2.f, 3.f, true).product == 6.f);
    REQUIRE(Core::frame(-.5f, .25f, true).product == -.125f);
}

// The clamp: every output within +-16, exactly 16 at the boundary, and the clamp sign-symmetric.
void test_clamp() {
    auto r = Core::frame(10.f, 10.f, true);
    REQUIRE(r.sum == 16.f && r.product == 16.f && r.difference == 0.f);
    r = Core::frame(-12.f, -12.f, true);
    REQUIRE(r.sum == -16.f && r.difference == 0.f && r.product == 16.f);
    r = Core::frame(16.f, -16.f, true);
    REQUIRE(r.sum == 0.f && r.difference == 16.f && r.product == -16.f);
    r = Core::frame(-16.f, 16.f, true);
    REQUIRE(r.sum == 0.f && r.difference == -16.f && r.product == -16.f);
    r = Core::frame(16.f, 0.f, true);
    REQUIRE(r.sum == 16.f && r.difference == 16.f && r.product == 0.f);
    r = Core::frame(1e30f, 1e30f, true);
    REQUIRE(r.sum == 16.f && r.difference == 0.f && r.product == 16.f);
    r = Core::frame(-1e30f, 1e30f, true);
    REQUIRE(r.sum == 0.f && r.difference == -16.f && r.product == -16.f);
    for (int i = -400; i <= 400; ++i) {
        const float a = .25f * float(i);
        const auto s = Core::frame(a, a * .5f, true);
        REQUIRE(s.sum <= 16.f && s.sum >= -16.f);
        REQUIRE(s.difference <= 16.f && s.difference >= -16.f);
        REQUIRE(s.product <= 16.f && s.product >= -16.f);
    }
}

// Unconnected b: the product counts b as 1, so it is bit-identical to a whenever a is within +-16.
void test_core_unconnected_b_product_is_a() {
    const float samples[] = {0.f, -0.f, .3f, -.3f, 1.f, -1.f, 7.77f, -15.999f, 16.f, -16.f, .0001f, -.0001f};
    for (float a : samples) {
        const auto r = Core::frame(a, 123.f, false); // b's value is ignored when unconnected
        REQUIRE(same_bits(r.product, a));
    }
    // Beyond the clamp the product is clamped a, the same rule as any other product.
    REQUIRE(Core::frame(40.f, 0.f, false).product == 16.f);
    REQUIRE(Core::frame(-40.f, 0.f, false).product == -16.f);
}

// Non-finite reads as 0, on either input, connected or not.
void test_core_non_finite_reads_zero() {
    const float bad[] = {kNaN, kInf, -kInf};
    for (float x : bad) {
        auto r = Core::frame(x, 3.f, true);
        REQUIRE(r.sum == 3.f && r.difference == -3.f && r.product == 0.f);
        r = Core::frame(2.f, x, true);
        REQUIRE(r.sum == 2.f && r.difference == 2.f && r.product == 0.f);
        r = Core::frame(x, x, true);
        REQUIRE(r.sum == 0.f && r.difference == 0.f && r.product == 0.f);
        r = Core::frame(x, 5.f, false);
        REQUIRE(r.product == 0.f);
    }
    REQUIRE(Core::frame(kNaN, kNaN, false).product == 0.f);
    REQUIRE(Core::frame(kNaN, 0.f, false).sum == 0.f);
    REQUIRE(Core::frame(2.f, kNaN, false).sum == 2.f);
    REQUIRE(Core::read(kNaN) == 0.f && Core::read(kInf) == 0.f && Core::read(-kInf) == 0.f);
    REQUIRE(Core::read(-3.5f) == -3.5f);
}

// Descriptor-level: a block through the real process(), against the reference maths, per channel.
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
            for (uint32_t c = 0; c < kMaxCh; ++c) input_rows[p][c] = data->input[p][c];
            inputs[p] = {sizeof(ws2_signal), input_rows[p], channels, WS2_CONNECTED};
        }
        for (uint32_t p = 0; p < OUT; ++p) {
            for (uint32_t c = 0; c < kMaxCh; ++c) {
                output_rows[p][c] = data->output[p][c];
                for (uint32_t i = 0; i < kFrames; ++i) data->output[p][c][i] = 7.f; // proves the module writes
            }
            outputs[p] = {sizeof(ws2_signal_out), output_rows[p], 1, 0, kMaxCh};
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
    // Fill input a or b for every channel, frame by frame, from f(channel, frame).
    template <class F> void fill(uint32_t port, F f) {
        for (uint32_t c = 0; c < kMaxCh; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) data->input[port][c][i] = f(c, i);
    }
};

// Operands that exercise the clamp, negatives, zeros and small values, different per channel and frame.
float operand_a(uint32_t c, uint32_t i) { return 24.f * std::sin(.031f * float(i) * float(c + 1)); }
float operand_b(uint32_t c, uint32_t i) { return 9.f * std::cos(.047f * float(i) + float(c)); }

void check_block(Rig &r, uint32_t channels, uint32_t frames) {
    for (uint32_t k = 0; k < OUT; ++k) REQUIRE(r.outputs[k].channels == channels);
    for (uint32_t c = 0; c < channels; ++c) {
        for (uint32_t i = 0; i < frames; ++i) {
            const float a = r.data->input[0][c][i], b = r.data->input[1][c][i];
            REQUIRE(same_bits(r.data->output[0][c][i], ref_clamp(double(ref_read(a)) + double(ref_read(b)))));
            REQUIRE(same_bits(r.data->output[1][c][i], ref_clamp(double(ref_read(a)) - double(ref_read(b)))));
            REQUIRE(same_bits(r.data->output[2][c][i], ref_clamp(double(ref_read(a)) * double(ref_read(b)))));
        }
    }
}

void test_process_matches_reference_at_channel_counts() {
    for (uint32_t channels : {1u, 2u, 8u, kMaxCh}) {
        Rig r(channels);
        r.fill(0, operand_a);
        r.fill(1, operand_b);
        r.run(kFrames);
        check_block(r, channels, kFrames);
    }
}

// Non-finite samples in the block, through the descriptor: they read as 0.
void test_process_non_finite_reads_zero() {
    Rig r(2);
    r.fill(0, operand_a);
    r.fill(1, operand_b);
    for (uint32_t c = 0; c < 2; ++c) {
        r.data->input[0][c][3] = kNaN;
        r.data->input[1][c][7] = kInf;
        r.data->input[0][c][11] = -kInf;
        r.data->input[1][c][13] = kNaN;
    }
    r.run(kFrames);
    check_block(r, 2, kFrames); // reference with non-finite read as 0 pins every value
    REQUIRE(r.data->output[2][0][3] == 0.f);  // NaN a: product 0
    REQUIRE(r.data->output[2][0][7] == 0.f);  // inf b: product 0
    REQUIRE(same_bits(r.data->output[0][0][7], ref_clamp(double(r.data->input[0][0][7])))); // inf b reads as 0
}

// Unconnected b: its buffer is ignored (here it holds 5), so product is bit-identical to a.
void test_process_unconnected_b_product_is_a() {
    for (uint32_t channels : {1u, 2u, 8u, kMaxCh}) {
        Rig r(channels);
        r.fill(0, operand_a);
        r.fill(1, [](uint32_t, uint32_t) { return 5.f; });
        r.inputs[1].flags = 0; // no WS2_CONNECTED
        r.run(kFrames);
        for (uint32_t c = 0; c < channels; ++c) {
            for (uint32_t i = 0; i < kFrames; ++i) {
                const float a = r.data->input[0][c][i];
                // a is clamped like any output: bit-identical to a whenever a is within +-16.
                REQUIRE(same_bits(r.data->output[2][c][i], ref_clamp(double(a))));
                if (std::fabs(a) <= 16.f) REQUIRE(same_bits(r.data->output[2][c][i], a));
                // Unpatched b reads as the descriptor's unpatched value, 0: sum and difference pass a too.
                REQUIRE(same_bits(r.data->output[0][c][i], ref_clamp(double(a))));
                REQUIRE(same_bits(r.data->output[1][c][i], ref_clamp(double(a))));
            }
        }
    }
}

// A mono input on a multi-channel block broadcasts channel 0, as every module does.
void test_process_mono_input_broadcasts() {
    Rig r(8);
    r.fill(0, operand_a);
    r.fill(1, operand_b);
    r.inputs[0].channels = 1;
    r.run(kFrames);
    REQUIRE(r.outputs[0].channels == 8);
    for (uint32_t c = 0; c < 8; ++c)
        for (uint32_t i = 0; i < kFrames; ++i)
            REQUIRE(same_bits(r.data->output[2][c][i],
                              ref_clamp(double(operand_a(0, i)) * double(r.data->input[1][c][i]))));
}

// Stateless: the same block gives the same output after reset(), and reset is safe at any time.
void test_reset_recovers() {
    Rig r(2);
    r.fill(0, operand_a);
    r.fill(1, operand_b);
    r.run(kFrames);
    float first[OUT][2][kFrames];
    for (uint32_t k = 0; k < OUT; ++k)
        for (uint32_t c = 0; c < 2; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) first[k][c][i] = r.data->output[k][c][i];
    r.descriptor->reset(r.state);
    for (uint32_t k = 0; k < OUT; ++k)
        for (uint32_t c = 0; c < 2; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) r.data->output[k][c][i] = 7.f;
    r.run(kFrames);
    for (uint32_t k = 0; k < OUT; ++k)
        for (uint32_t c = 0; c < 2; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(same_bits(first[k][c][i], r.data->output[k][c][i]));
}

// State: the version word only. Save writes one u32 (1); load accepts 1 and refuses any other version.
struct Buffer {
    uint8_t bytes[64]{};
    uint32_t used = 0;
    uint32_t read_at = 0;
    bool overflow = false;
};
int WS2_CALL buf_write(void *ctx, const void *p, uint32_t n) {
    auto *b = static_cast<Buffer *>(ctx);
    if (b->used + n > sizeof(b->bytes)) { b->overflow = true; return WS2_CAPACITY; }
    std::memcpy(b->bytes + b->used, p, n);
    b->used += n;
    return WS2_OK;
}
int WS2_CALL buf_read(void *ctx, void *p, uint32_t n) {
    auto *b = static_cast<Buffer *>(ctx);
    if (b->read_at + n > b->used) return WS2_INVALID;
    std::memcpy(p, b->bytes + b->read_at, n);
    b->read_at += n;
    return WS2_OK;
}

void test_state_is_version_word_only() {
    Rig r(2);
    Buffer buf;
    ws2_writer w{sizeof(w), &buf, buf_write};
    REQUIRE(r.descriptor->save_state(r.state, &w) == WS2_OK);
    REQUIRE(buf.used == sizeof(uint32_t) && !buf.overflow);
    uint32_t version = 0;
    std::memcpy(&version, buf.bytes, sizeof(version));
    REQUIRE(version == 1u);

    Buffer good = buf;
    good.read_at = 0;
    ws2_reader rd{sizeof(rd), &good, buf_read, good.used};
    REQUIRE(r.descriptor->load_state(r.state, &rd) == WS2_OK);

    Buffer bad;
    const uint32_t v2 = 2;
    std::memcpy(bad.bytes, &v2, sizeof(v2));
    bad.used = sizeof(v2);
    ws2_reader rb{sizeof(rb), &bad, buf_read, bad.used};
    REQUIRE(r.descriptor->load_state(r.state, &rb) == WS2_UNSUPPORTED);
}
} // namespace

int main() {
    test_descriptor();
    test_core_exact_against_reference();
    test_clamp();
    test_core_unconnected_b_product_is_a();
    test_core_non_finite_reads_zero();
    test_process_matches_reference_at_channel_counts();
    test_process_non_finite_reads_zero();
    test_process_unconnected_b_product_is_a();
    test_process_mono_input_broadcasts();
    test_reset_recovers();
    test_state_is_version_word_only();
    std::puts("Arithmetic: descriptor, core maths, clamp, unconnected b, non-finite, reset, state and no allocations PASS");
}

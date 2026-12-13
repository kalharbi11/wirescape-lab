// SPDX-License-Identifier: GPL-3.0-only
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

namespace {
constexpr uint32_t kFrames = 256, kVoices = 16;
constexpr float kPi = 3.14159265358979323846f;
struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<quad_pan::QuadPan>::descriptor();
    void *state = nullptr;
    struct Data {
        float input[kVoices][kFrames]{};
        float output[4][kVoices][kFrames]{};
        float param[2][kVoices][kFrames]{};
    };
    std::unique_ptr<Data> data = std::make_unique<Data>();
    const float *input_rows[kVoices]{};
    float *output_rows[4][kVoices]{};
    const float *param_rows[2][kVoices]{};
    ws2_signal input{};
    ws2_signal_out outputs[4]{};
    ws2_signal params[2]{};
    ws2_process ctx{};

    explicit Rig(uint32_t voices = 1) {
        const ws2_config cfg{sizeof(cfg), 48000, kFrames, kVoices, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t c = 0; c < kVoices; ++c) input_rows[c] = data->input[c];
        input = {sizeof(ws2_signal), input_rows, voices, WS2_CONSTANT}; // unconnected
        for (uint32_t port = 0; port < 4; ++port) {
            for (uint32_t c = 0; c < kVoices; ++c) output_rows[port][c] = data->output[port][c];
            outputs[port] = {sizeof(ws2_signal_out), output_rows[port], voices, 0, kVoices};
        }
        for (uint32_t p = 0; p < 2; ++p) {
            for (uint32_t c = 0; c < kVoices; ++c) param_rows[p][c] = data->param[p][c];
            params[p] = {sizeof(ws2_signal), param_rows[p], 1, WS2_CONSTANT};
        }
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = 48000;
        ctx.channels = voices;
        ctx.input_count = 1;
        ctx.output_count = 4;
        ctx.param_count = 2;
        ctx.inputs = &input;
        ctx.outputs = outputs;
        ctx.params = params;
    }
    ~Rig() { descriptor->destroy(state); }
    // Constant input value on every voice.
    void constant_input(float value) {
        for (auto &row : data->input) row[0] = value;
        input.flags = WS2_CONNECTED | WS2_CONSTANT;
    }
    void set_xy(float x, float y) {
        data->param[0][0][0] = x;
        data->param[1][0][0] = y;
        params[0].channels = params[1].channels = 1;
        params[0].flags = params[1].flags = WS2_CONSTANT;
    }
    void run(uint32_t frames) {
        ctx.frames = frames;
        int code = WS2_INVALID;
        {
            allocation_watch::Scope no_alloc;
            code = descriptor->process(state, &ctx);
            REQUIRE(no_alloc.allocations() == 0);
        }
        REQUIRE(code == WS2_OK);
        for (auto &output : outputs) REQUIRE(output.channels == ctx.channels);
        ctx.frame_position += frames;
    }
    float sample(uint32_t port, uint32_t voice = 0, uint32_t frame = 0) const {
        return data->output[port][voice][(outputs[port].flags & WS2_CONSTANT) ? 0 : frame];
    }
    std::array<float, 4> gains(float x, float y) {
        constant_input(1.f);
        set_xy(x, y);
        run(1);
        return {sample(0), sample(1), sample(2), sample(3)};
    }
};
std::array<float, 4> exact(float x, float y) {
    const float tx = (x + 1) * kPi / 4, ty = (y + 1) * kPi / 4;
    return {std::cos(tx) * std::cos(ty), std::sin(tx) * std::cos(ty), std::cos(tx) * std::sin(ty),
            std::sin(tx) * std::sin(ty)};
}

void test_corners() {
    Rig rig;
    const float corners[4][2]{{-1, -1}, {1, -1}, {-1, 1}, {1, 1}}; // FL, FR, RL, RR
    for (uint32_t k = 0; k < 4; ++k) {
        const auto g = rig.gains(corners[k][0], corners[k][1]);
        for (uint32_t o = 0; o < 4; ++o) REQUIRE(o == k ? std::abs(g[o] - 1.f) <= 1e-6f : std::abs(g[o]) <= 1e-6f);
    }
}
void test_centre() {
    Rig rig;
    const auto g = rig.gains(0, 0);
    for (float v : g) REQUIRE(std::abs(v - .5f) <= 1e-4f);
}
void test_power_and_law() {
    Rig rig;
    for (int i = 0; i <= 40; ++i)
        for (int j = 0; j <= 40; ++j) {
            const float x = -1.f + i / 20.f, y = -1.f + j / 20.f;
            const auto g = rig.gains(x, y);
            const auto e = exact(x, y);
            float power = 0;
            for (uint32_t o = 0; o < 4; ++o) {
                power += g[o] * g[o];
                REQUIRE(std::abs(g[o] - e[o]) <= 1e-4f);
            }
            REQUIRE(std::abs(power - 1.f) <= 1e-4f);
        }
}
void test_linearity_sine() {
    Rig rig;
    rig.set_xy(.3f, -.4f);
    for (uint32_t i = 0; i < kFrames; ++i) rig.data->input[0][i] = std::sin(2 * kPi * 1000.f * float(i) / 48000.f);
    rig.input.flags = WS2_CONNECTED;
    rig.run(kFrames);
    const auto e = exact(.3f, -.4f);
    for (uint32_t o = 0; o < 4; ++o) {
        REQUIRE(!(rig.outputs[o].flags & WS2_CONSTANT));
        for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(std::abs(rig.sample(o, 0, i) - rig.data->input[0][i] * e[o]) <= 1e-4f);
    }
}
void test_per_voice() {
    Rig rig(2);
    rig.constant_input(1.f);
    rig.data->param[0][0][0] = -1.f; // voice 0 hard left
    rig.data->param[0][1][0] = 1.f;  // voice 1 hard right
    rig.data->param[1][0][0] = rig.data->param[1][1][0] = 0.f;
    rig.params[0].channels = 2;
    rig.params[0].flags = WS2_CONSTANT;
    rig.run(16);
    REQUIRE(rig.sample(0, 0) > .7f && rig.sample(2, 0) > .7f);        // voice 0: FL, RL
    REQUIRE(std::abs(rig.sample(1, 0)) <= 1e-6f && std::abs(rig.sample(3, 0)) <= 1e-6f);
    REQUIRE(rig.sample(1, 1) > .7f && rig.sample(3, 1) > .7f);        // voice 1: FR, RR
    REQUIRE(std::abs(rig.sample(0, 1)) <= 1e-6f && std::abs(rig.sample(2, 1)) <= 1e-6f);
}
void test_audio_rate_y() {
    Rig rig;
    rig.constant_input(1.f);
    for (uint32_t i = 0; i < kFrames; ++i) rig.data->param[1][0][i] = -1.f + 2.f * float(i) / float(kFrames - 1);
    rig.params[1].flags = 0; // non-constant row
    rig.run(kFrames);
    REQUIRE(!(rig.outputs[0].flags & WS2_CONSTANT));
    REQUIRE(rig.sample(0, 0, 0) > .7f && std::abs(rig.sample(2, 0, 0)) <= 1e-6f);
    REQUIRE(rig.sample(2, 0, kFrames - 1) > .7f && std::abs(rig.sample(0, 0, kFrames - 1)) <= 1e-6f);
    for (uint32_t i = 1; i < kFrames; ++i) {
        REQUIRE(rig.sample(0, 0, i) <= rig.sample(0, 0, i - 1) + 1e-7f); // front falls
        REQUIRE(rig.sample(2, 0, i) >= rig.sample(2, 0, i - 1) - 1e-7f); // rear rises
    }
}
void test_unconnected() {
    Rig rig;
    rig.set_xy(.2f, .7f);
    rig.run(64);
    for (uint32_t o = 0; o < 4; ++o) {
        REQUIRE(rig.outputs[o].flags & WS2_CONSTANT);
        REQUIRE(rig.sample(o) == 0.f);
    }
}
void test_block_sizes() {
    std::vector<float> reference;
    for (uint32_t block : {1u, 17u, 128u}) {
        Rig rig;
        std::vector<float> got;
        uint32_t done = 0;
        while (done < 1024) {
            const uint32_t n = std::min(block, 1024u - done);
            for (uint32_t i = 0; i < n; ++i) {
                const uint32_t t = done + i;
                rig.data->input[0][i] = std::sin(.05f * float(t));
                rig.data->param[0][0][i] = std::sin(.003f * float(t));
                rig.data->param[1][0][i] = std::cos(.002f * float(t));
            }
            rig.input.flags = WS2_CONNECTED;
            rig.params[0].flags = rig.params[1].flags = 0;
            rig.run(n);
            for (uint32_t i = 0; i < n; ++i)
                for (uint32_t o = 0; o < 4; ++o) got.push_back(rig.sample(o, 0, i));
            done += n;
        }
        if (reference.empty()) reference = got;
        else REQUIRE(got == reference);
    }
}
void test_sixteen_voices() {
    Rig rig(16);
    rig.constant_input(1.f);
    for (uint32_t v = 0; v < 16; ++v) rig.data->param[0][v][0] = -1.f + 2.f * float(v) / 15.f;
    rig.params[0].channels = 16;
    rig.run(32);
    for (uint32_t v = 0; v < 16; ++v) {
        const auto e = exact(-1.f + 2.f * float(v) / 15.f, 0.f);
        for (uint32_t o = 0; o < 4; ++o) REQUIRE(std::abs(rig.sample(o, v) - e[o]) <= 1e-4f);
    }
}
} // namespace

int main() {
    test_corners();
    test_centre();
    test_power_and_law();
    test_linearity_sine();
    test_per_voice();
    test_audio_rate_y();
    test_unconnected();
    test_block_sizes();
    test_sixteen_voices();
    std::puts("quad_pan tests passed");
    return 0;
}

// SPDX-License-Identifier: GPL-3.0-only
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "../../engine/engine2.h"
#include "dsp.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

namespace {
constexpr uint32_t kFrames = 256, kVoices = 16, kPorts = 16;
using Mod = multi_output::MultiOutput;
// Independent reference: a distinct, closed-form value per port, voice and frame.
float ref(uint32_t port, uint32_t voice, uint32_t frame) {
    return float(port + 1) * 0.25f + float(voice) * 0.015625f + float(frame % 7) * 0.5f - 1.f;
}
struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    struct Data {
        float input[kPorts][kVoices][kFrames]{};
        float output[kPorts][kVoices][kFrames]{};
    };
    std::unique_ptr<Data> data = std::make_unique<Data>();
    const float *input_rows[kPorts][kVoices]{};
    float *output_rows[kPorts][kVoices]{};
    ws2_signal inputs[kPorts]{};
    ws2_signal_out outputs[kPorts]{};
    ws2_process ctx{};

    explicit Rig(uint32_t voices = 1) {
        const ws2_config cfg{sizeof(cfg), 48000, kFrames, kVoices, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < kPorts; ++p) {
            for (uint32_t c = 0; c < kVoices; ++c) {
                input_rows[p][c] = data->input[p][c];
                output_rows[p][c] = data->output[p][c];
            }
            inputs[p] = {sizeof(ws2_signal), input_rows[p], voices, WS2_CONSTANT}; // unconnected
            outputs[p] = {sizeof(ws2_signal_out), output_rows[p], voices, 0, kVoices};
        }
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = 48000;
        ctx.channels = voices;
        ctx.input_count = kPorts;
        ctx.output_count = kPorts;
        ctx.param_count = 0;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
    }
    ~Rig() { descriptor->destroy(state); }
    void connect(uint32_t port, uint32_t offset = 0) { // fill per-frame reference values, mark connected
        for (uint32_t c = 0; c < inputs[port].channels; ++c)
            for (uint32_t i = 0; i < kFrames; ++i) data->input[port][c][i] = ref(port, c, i + offset);
        inputs[port].flags = WS2_CONNECTED;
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
        ctx.frame_position += frames;
    }
    float sample(uint32_t port, uint32_t voice, uint32_t frame) const {
        return data->output[port][voice][(outputs[port].flags & WS2_CONSTANT) ? 0 : frame];
    }
};

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(d->input_count == 16 && d->output_count == 16 && d->param_count == 0);
    REQUIRE(!std::strcmp(d->id, "essentials.multi_output"));
    for (uint32_t k = 0; k < 16; ++k) {
        char in[8], out[8], name[8];
        std::snprintf(in, sizeof in, "in%u", k + 1);
        std::snprintf(out, sizeof out, "out%u", k + 1);
        std::snprintf(name, sizeof name, "Ch %u", k + 1);
        REQUIRE(!std::strcmp(d->inputs[k].id, in) && !std::strcmp(d->outputs[k].id, out));
        REQUIRE(!std::strcmp(d->inputs[k].name, name) && !std::strcmp(d->outputs[k].name, name));
        REQUIRE(d->inputs[k].poly == WS2_SUM);
    }
}
void test_passthrough() { // every port, every voice, every frame, bit-exact
    Rig rig(4);
    for (uint32_t p = 0; p < kPorts; ++p) rig.connect(p);
    rig.run(kFrames);
    for (uint32_t p = 0; p < kPorts; ++p) {
        REQUIRE(rig.outputs[p].channels == 4 && !(rig.outputs[p].flags & WS2_CONSTANT));
        for (uint32_t v = 0; v < 4; ++v)
            for (uint32_t i = 0; i < kFrames; ++i) REQUIRE(same_element(rig.sample(p, v, i), ref(p, v, i)));
    }
}
void test_port_independence() { // only connected ports carry signal
    for (uint32_t only = 0; only < kPorts; ++only) {
        Rig rig(2);
        rig.connect(only);
        rig.run(64);
        for (uint32_t p = 0; p < kPorts; ++p)
            for (uint32_t v = 0; v < 2; ++v)
                for (uint32_t i = 0; i < 64; ++i)
                    REQUIRE(p == only ? same_element(rig.sample(p, v, i), ref(p, v, i)) : rig.sample(p, v, i) == 0.f);
    }
}
void test_unconnected() {
    Rig rig;
    rig.run(32);
    for (uint32_t p = 0; p < kPorts; ++p) {
        REQUIRE(rig.outputs[p].flags & WS2_CONSTANT);
        REQUIRE(rig.outputs[p].channels == 1 && rig.sample(p, 0, 0) == 0.f);
    }
}
void test_constant_flag() {
    Rig rig(3);
    for (uint32_t p = 0; p < kPorts; ++p) { // alternate constant / varying ports
        if (p % 2) rig.connect(p);
        else {
            for (uint32_t c = 0; c < 3; ++c) rig.data->input[p][c][0] = ref(p, c, 0);
            rig.inputs[p].flags = WS2_CONNECTED | WS2_CONSTANT;
        }
    }
    rig.run(kFrames);
    for (uint32_t p = 0; p < kPorts; ++p) {
        REQUIRE(bool(rig.outputs[p].flags & WS2_CONSTANT) == (p % 2 == 0));
        for (uint32_t c = 0; c < 3; ++c) REQUIRE(same_element(rig.sample(p, c, 5), p % 2 ? ref(p, c, 5) : ref(p, c, 0)));
    }
}
void test_block_sizes() { // identical output for any block size, and equal to the independent reference
    std::vector<float> reference;
    for (uint32_t block : {1u, 17u, 128u}) {
        Rig rig(2);
        std::vector<float> got(kPorts * 2 * 512);
        uint32_t done = 0;
        while (done < 512) {
            const uint32_t n = std::min(block, 512u - done);
            for (uint32_t p = 0; p < kPorts; ++p) rig.connect(p, done);
            rig.run(n);
            for (uint32_t p = 0; p < kPorts; ++p)
                for (uint32_t v = 0; v < 2; ++v)
                    for (uint32_t i = 0; i < n; ++i) got[(p * 2 + v) * 512 + done + i] = rig.sample(p, v, i);
            done += n;
        }
        for (uint32_t p = 0; p < kPorts; ++p)
            for (uint32_t v = 0; v < 2; ++v)
                for (uint32_t t = 0; t < 512; ++t) REQUIRE(same_element(got[(p * 2 + v) * 512 + t], ref(p, v, t)));
        if (reference.empty()) reference = got;
        else REQUIRE(std::memcmp(got.data(), reference.data(), got.size() * 4) == 0);
    }
}
void test_sixteen_voices() {
    Rig rig(16);
    for (uint32_t p = 0; p < kPorts; ++p) rig.connect(p);
    rig.run(32);
    for (uint32_t p = 0; p < kPorts; ++p) {
        REQUIRE(rig.outputs[p].channels == 16);
        for (uint32_t v = 0; v < 16; ++v)
            for (uint32_t i = 0; i < 32; ++i) REQUIRE(same_element(rig.sample(p, v, i), ref(p, v, i)));
    }
}
void test_state() {
    Rig rig;
    Bytes bytes;
    ws2_writer w{sizeof(w), &bytes, sink};
    REQUIRE(rig.descriptor->save_state(rig.state, &w) == WS2_OK);
    REQUIRE(bytes.size() == 4 && bytes[0] == 1 && bytes[1] == 0 && bytes[2] == 0 && bytes[3] == 0);
    Source src{&bytes, 0};
    ws2_reader r{sizeof(r), &src, source, uint32_t(bytes.size())};
    REQUIRE(rig.descriptor->load_state(rig.state, &r) == WS2_OK);
    Bytes future = bytes;
    future[0] = 99;
    Source fsrc{&future, 0};
    ws2_reader fr{sizeof(fr), &fsrc, source, uint32_t(future.size())};
    REQUIRE(rig.descriptor->load_state(rig.state, &fr) == WS2_UNSUPPORTED);
    Bytes empty;
    Source esrc{&empty, 0};
    ws2_reader er{sizeof(er), &esrc, source, 0};
    REQUIRE(rig.descriptor->load_state(rig.state, &er) == WS2_INVALID);
}

// Engine: route out3 and out5 of a Multi Out to two buses.
template <int Scale> struct BusSource {
    static constexpr ws::Info info{"test.bus", "Bus source", 1};
    static constexpr std::array<ws2_port, 0> inputs{};
    static constexpr std::array outputs{ws::port("audio", "Audio", WS2_AUDIO)};
    static constexpr std::array<ws2_param, 0> params{};
    void prepare(const ws::Setup &) {}
    void reset() {}
    void process(ws::Block &b) {
        b.out(0).set_channels(b.channels());
        b.out(0).mark_constant();
        for (uint32_t c = 0; c < b.channels(); ++c) b.out(0).ch(c)[0] = float((c + 1) * Scale);
    }
};
void bus() {
    wirescape::engine2::Engine e;
    REQUIRE(e.add_node(1, ws::Module<BusSource<1>>::descriptor()));
    REQUIRE(e.add_node(2, ws::Module<BusSource<100>>::descriptor()));
    REQUIRE(e.add_node(3, ws::Module<Mod>::descriptor()));
    REQUIRE(e.set_channels(1, 4));
    REQUIRE(e.set_channels(2, 4));
    REQUIRE(e.connect(1, 0, 3, 2)); // -> in3
    REQUIRE(e.connect(2, 0, 3, 4)); // -> in5
    REQUIRE(e.output(3, 2, 0));     // out3 -> bus 0
    REQUIRE(e.output(3, 4, 1));     // out5 -> bus 1
    REQUIRE(e.prepare());
    float left[17]{}, right[17]{};
    float *out[] = {left, right};
    {
        allocation_watch::Scope watch;
        REQUIRE(e.render(out, 2, 17) == WS2_OK);
        REQUIRE(watch.allocations() == 0);
    }
    for (uint32_t k = 0; k < kPorts; ++k) REQUIRE(Mod::inputs[k].poly == WS2_SUM);
    REQUIRE(e.output_channels(3, 2) == 1 && e.output_channels(3, 4) == 1);
    for (uint32_t i = 0; i < 17; ++i) {
        REQUIRE(left[i] == 10.f);   // 1+2+3+4
        REQUIRE(right[i] == 1000.f); // 100*(1+2+3+4)
    }
}
} // namespace

int main() {
    test_descriptor();
    test_passthrough();
    test_port_independence();
    test_unconnected();
    test_constant_flag();
    test_block_sizes();
    test_sixteen_voices();
    test_state();
    bus();
    std::puts("multi_output tests passed");
    return 0;
}

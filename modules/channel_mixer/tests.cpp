// SPDX-License-Identifier: GPL-3.0-only
// Channel Mixer tests: descriptor, mono and stereo placement against closed-form gains, level law, the level input
// (mono, per voice, paraphonic), the copied-mono case, smoothness, block sizes, readouts, state, no allocation.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "../../engine/engine2.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {
using Mod = channel_mixer::ChannelMixer;
constexpr uint32_t kFrames = 256, kVoices = 16, IN = 24, PARAMS = 18;
constexpr float kPi = 3.14159265358979323846f;
bool near(double a, double b, double tolerance = 1e-4) { return std::abs(a - b) <= tolerance; }

struct Rig {
    Pool pool{};
    ws2_host host{sizeof(host), &pool, allocate};
    const ws2_descriptor *descriptor = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    struct Data {
        float input[IN][kVoices][kFrames]{};
        float output[2][kVoices][kFrames]{};
        float param[PARAMS][kFrames]{};
    };
    std::unique_ptr<Data> data = std::make_unique<Data>();
    const float *input_rows[IN][kVoices]{};
    float *output_rows[2][kVoices]{};
    const float *param_rows[PARAMS]{};
    ws2_signal inputs[IN]{}, params[PARAMS]{};
    ws2_signal_out outputs[2]{};
    float readouts[8]{};
    ws2_process ctx{};
    uint32_t voices;

    explicit Rig(uint32_t voice_count = 1, double rate = 48000.) : voices(voice_count) {
        const ws2_config cfg{sizeof(cfg), rate, kFrames, kVoices, 123, nullptr, 0};
        state = descriptor->create(&host);
        REQUIRE(state && descriptor->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < IN; ++p) {
            for (uint32_t c = 0; c < kVoices; ++c) {
                input_rows[p][c] = data->input[p][c];
                data->input[p][c][0] = Mod::inputs[p].unpatched_value;
            }
            inputs[p] = {sizeof(ws2_signal), input_rows[p], voices, WS2_CONSTANT};
        }
        for (uint32_t p = 0; p < 2; ++p) {
            for (uint32_t c = 0; c < kVoices; ++c) output_rows[p][c] = data->output[p][c];
            outputs[p] = {sizeof(ws2_signal_out), output_rows[p], voices, 0, kVoices};
        }
        for (uint32_t p = 0; p < PARAMS; ++p) {
            data->param[p][0] = Mod::params[p].initial;
            param_rows[p] = data->param[p];
            params[p] = {sizeof(ws2_signal), &param_rows[p], 1, WS2_CONSTANT};
        }
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = rate;
        ctx.channels = voices;
        ctx.input_count = IN;
        ctx.output_count = 2;
        ctx.param_count = PARAMS;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
        ctx.readout_count = 8;
        ctx.readouts = readouts;
    }
    ~Rig() { descriptor->destroy(state); }
    static uint32_t left(uint32_t ch) { return ch * 3; }
    static uint32_t right(uint32_t ch) { return ch * 3 + 1; }
    static uint32_t cv(uint32_t ch) { return ch * 3 + 2; }
    void constant(uint32_t port, float value) {
        for (auto &row : data->input[port]) row[0] = value;
        inputs[port].flags = WS2_CONNECTED | WS2_CONSTANT;
    }
    void unplug(uint32_t port) {
        for (auto &row : data->input[port]) row[0] = Mod::inputs[port].unpatched_value;
        inputs[port].flags = WS2_CONSTANT;
    }
    void level(uint32_t ch, float db) { data->param[ch * 2][0] = db; }
    void pan(uint32_t ch, float p) { data->param[ch * 2 + 1][0] = p; }
    void master(float db) { data->param[16][0] = db; }
    void run(uint32_t frames = kFrames) {
        ctx.frames = frames;
        int code = WS2_INVALID;
        {
            allocation_watch::Scope no_alloc;
            code = descriptor->process(state, &ctx);
            REQUIRE(no_alloc.allocations() == 0);
        }
        REQUIRE(code == WS2_OK);
        REQUIRE(outputs[0].channels == 1 && outputs[1].channels == 1);
        ctx.frame_position += frames;
    }
    void settle() { for (int i = 0; i < 60; ++i) run(); }
    float out(uint32_t side, uint32_t frame = 0) const {
        return data->output[side][0][(outputs[side].flags & WS2_CONSTANT) ? 0 : frame];
    }
    bool gives(double l, double r, double tolerance = 1e-4) const {
        return near(out(0, kFrames - 1), l, tolerance) && near(out(1, kFrames - 1), r, tolerance);
    }
};

void test_descriptor() {
    const auto *d = ws::Module<Mod>::descriptor();
    REQUIRE(!std::strcmp(d->id, "essentials.channel_mixer") && d->version == 1);
    REQUIRE(d->input_count == IN && d->output_count == 2 && d->param_count == PARAMS && d->readout_count == 8);
    for (uint32_t n = 1; n <= 8; ++n) {
        const std::string s = std::to_string(n);
        const uint32_t i = (n - 1) * 3, p = (n - 1) * 2;
        REQUIRE(d->inputs[i].id == "in" + s + "_l" && d->inputs[i + 1].id == "in" + s + "_r");
        REQUIRE(d->inputs[i].stereo_pair == "ch" + s && d->inputs[i + 1].stereo_pair == "ch" + s);
        REQUIRE(d->inputs[i + 2].id == "level" + s + "_cv" && d->inputs[i + 2].unpatched_value == 1.f);
        REQUIRE(d->params[p].id == "level" + s && d->params[p].initial == 0.f && d->params[p].legacy_index == p);
        REQUIRE(d->params[p + 1].id == "pan" + s && d->params[p + 1].legacy_index == p + 1);
        REQUIRE(d->params[p].flags == (WS2_MODULATABLE | WS2_AUTOMATABLE) && d->params[p + 1].flags == d->params[p].flags);
    }
    REQUIRE(!std::strcmp(d->params[16].id, "master") && !std::strcmp(d->params[17].id, "channels"));
    REQUIRE(d->params[17].minimum == 4.f && d->params[17].maximum == 8.f && d->params[17].initial == 4.f);
    REQUIRE(!(d->params[17].flags & WS2_MODULATABLE));
    // The fader taper round-trips, and 0 dB sits high on the travel, as on a console.
    for (double db = -60; db <= 6; db += 1.5) REQUIRE(near(ws::to_plain(d->params[0], ws::to_normal(d->params[0], db)), db, 1e-4));
    for (float db : {-60.f, -20.f, 0.f, 6.f}) REQUIRE(near(channel_mixer::travel_of(db), ws::to_normal(d->params[0], db), 1e-5));
    REQUIRE(ws::to_normal(d->params[0], 0.) > .75 && ws::to_normal(d->params[0], 0.) < .9);
}

void test_nothing_patched() {
    Rig r;
    r.run();
    REQUIRE((r.outputs[0].flags & WS2_CONSTANT) && r.out(0) == 0.f && r.out(1) == 0.f);
}

// One cable, in either jack, is a mono source placed by pan; two cables are stereo.
void test_mono_and_stereo() {
    for (uint32_t ch = 0; ch < 8; ++ch) { // channels 5-8 play whatever the card's channel count says
        for (bool right_jack : {false, true}) {
            Rig r;
            r.constant(right_jack ? Rig::right(ch) : Rig::left(ch), .5f);
            for (float p : {-1.f, -.4f, 0.f, .7f, 1.f}) {
                r.pan(ch, p);
                r.settle();
                const double a = (p + 1) * kPi / 4;
                REQUIRE(r.gives(.5 * std::sqrt(2.) * std::cos(a), .5 * std::sqrt(2.) * std::sin(a)));
            }
            r.pan(ch, 0.f);
            r.settle();
            REQUIRE(r.gives(.5, .5)); // at the centre a patched mono source passes at its own level
        }
        Rig r;
        r.constant(Rig::left(ch), .5f);
        r.constant(Rig::right(ch), -.25f);
        r.run();
        REQUIRE(r.gives(.5, -.25)); // from the first block: no fade-in
        r.pan(ch, -1.f);
        r.settle();
        REQUIRE(r.gives(.5, 0));
        r.pan(ch, 1.f);
        r.settle();
        REQUIRE(r.gives(0, -.25));
        r.pan(ch, 0.f);
        r.unplug(Rig::right(ch)); // back to mono, without a jump
        float last = -.25f, biggest = 0;
        for (int i = 0; i < 60; ++i) {
            r.run();
            for (uint32_t f = 0; f < kFrames; ++f) { biggest = std::max(biggest, std::abs(r.out(1, f) - last)); last = r.out(1, f); }
        }
        REQUIRE(r.gives(.5, .5));
        REQUIRE(biggest < .26f); // .25 is this test pulling the cable at once (the engine fades it); the new side glides in
    }
}

void test_levels_and_sum() {
    Rig r;
    for (float db : {-60.f, -59.f, -40.f, -12.f, 0.f, 6.f}) {
        r.constant(0, .5f);
        r.level(0, db);
        r.settle();
        const double expected = db <= -60 ? 0 : .5 * (std::pow(10., db / 20) - (db < 0 ? .001 * (db / -60) : 0));
        REQUIRE(r.gives(expected, expected, 1e-5));
    }
    r.level(0, 0.f);
    for (uint32_t ch = 0; ch < 8; ++ch) { r.constant(Rig::left(ch), .1f * float(ch + 1)); r.pan(ch, ch % 2 ? 1.f : -1.f); }
    r.settle();
    REQUIRE(r.gives(std::sqrt(2.) * (.1 + .3 + .5 + .7), std::sqrt(2.) * (.2 + .4 + .6 + .8), 1e-3));
    r.master(-60.f);
    r.settle();
    REQUIRE(r.gives(0, 0));
}

void test_level_input() {
    Rig r;
    r.constant(0, .5f);
    for (float cv : {0.f, .25f, 1.f, 3.f, -1.f}) {
        r.constant(Rig::cv(0), cv);
        r.settle();
        const double g = std::min(1.f, std::max(0.f, cv)); // the fader is the top; below zero is closed
        REQUIRE(r.gives(.5 * g, .5 * g));
    }
    r.unplug(Rig::cv(0));
    r.settle();
    REQUIRE(r.gives(.5, .5));
}

void test_polyphony() {
    // A mono cable copied into 16 voices by the host stays at its own level.
    Rig copied(16);
    copied.constant(0, .5f);
    copied.run();
    REQUIRE(copied.gives(.5, .5));
    // A polyphonic source adds its voices, and a polyphonic level input shapes each one.
    Rig poly(4);
    const float audio[4] = {.1f, .2f, .3f, .4f}, cv[4] = {0.f, 1.f, .5f, 0.f};
    poly.constant(0, 0.f);
    for (uint32_t c = 0; c < 4; ++c) poly.data->input[0][c][0] = audio[c];
    poly.run();
    REQUIRE(poly.gives(1., 1.));
    poly.constant(Rig::cv(0), 0.f);
    for (uint32_t c = 0; c < 4; ++c) poly.data->input[2][c][0] = cv[c];
    poly.settle();
    REQUIRE(poly.gives(.35, .35));
    // The same envelopes on a mono source: it follows the most open voice.
    poly.constant(0, .5f);
    poly.settle();
    REQUIRE(poly.gives(.5, .5));
}

// Steps on every control and on the level input arrive as glides.
void test_smooth() {
    auto biggest = [](Rig &r, uint32_t blocks) {
        float last = r.out(0, kFrames - 1), step = 0;
        for (uint32_t i = 0; i < blocks; ++i) {
            r.run();
            for (uint32_t f = 0; f < kFrames; ++f) { step = std::max(step, std::abs(r.out(0, f) - last)); last = r.out(0, f); }
        }
        return step;
    };
    Rig r;
    r.constant(0, 1.f);
    r.run();
    r.level(0, -60.f);
    REQUIRE(biggest(r, 30) < .01f && near(r.out(0, kFrames - 1), 0));
    r.level(0, 0.f);
    REQUIRE(biggest(r, 30) < .01f && near(r.out(0, kFrames - 1), 1));
    r.pan(0, 1.f);
    REQUIRE(biggest(r, 30) < .01f && near(r.out(0, kFrames - 1), 0));
    r.pan(0, 0.f);
    REQUIRE(biggest(r, 30) < .01f);
    r.master(-60.f);
    REQUIRE(biggest(r, 30) < .01f);
    r.master(0.f);
    REQUIRE(biggest(r, 30) < .01f);
    r.constant(Rig::cv(0), 1.f);
    r.run();
    r.constant(Rig::cv(0), 0.f);
    REQUIRE(biggest(r, 30) < .03f);
    // A slow fade by modulation has no corners: the second difference stays tiny (zipper would show here).
    Rig slow;
    slow.constant(0, 1.f);
    slow.params[0].flags = 0;
    double a = 0, b = 0, bend = 0;
    uint32_t t = 0;
    for (uint32_t block = 0; block < 190; ++block) {
        for (uint32_t f = 0; f < kFrames; ++f, ++t) slow.data->param[0][f] = -30.f - 30.f * std::cos(2 * kPi * float(t) / 48000.f);
        slow.run();
        for (uint32_t f = 0; f < kFrames; ++f) {
            const double y = slow.out(0, f);
            if (block > 4) bend = std::max(bend, std::abs(y - 2 * b + a));
            a = b;
            b = y;
        }
    }
    REQUIRE(bend < 2e-6 * 16);
}

void test_block_sizes() {
    std::vector<float> reference;
    for (uint32_t block : {1u, 17u, 128u, 256u}) {
        Rig r;
        std::vector<float> got;
        for (uint32_t done = 0; done < 2048;) {
            const uint32_t n = std::min(block, 2048 - done);
            for (uint32_t i = 0; i < n; ++i) {
                const float t = float(done + i);
                r.data->input[0][0][i] = std::sin(.05f * t);
                r.data->input[2][0][i] = .5f + .5f * std::sin(.004f * t);
                r.data->input[3][0][i] = std::sin(.031f * t);
                r.data->input[4][0][i] = std::cos(.031f * t);
                r.data->param[0][i] = -20.f + 20.f * std::sin(.002f * t);
                r.data->param[3][i] = std::sin(.003f * t);
            }
            for (uint32_t p : {0u, 2u, 3u, 4u}) r.inputs[p].flags = WS2_CONNECTED;
            r.params[0].flags = r.params[3].flags = 0;
            r.run(n);
            for (uint32_t i = 0; i < n; ++i) { got.push_back(r.out(0, i)); got.push_back(r.out(1, i)); }
            done += n;
        }
        if (reference.empty()) reference = got;
        else REQUIRE(got == reference);
    }
}

uint32_t byte_of(float packed, uint32_t i) { return uint32_t(packed) >> (8 * i) & 255; }
void test_readouts() {
    Rig r;
    r.constant(Rig::left(1), .5f);
    r.constant(Rig::right(1), .05f);
    r.constant(Rig::cv(1), .5f);
    r.settle();
    auto code = [](double peak) { return uint32_t(std::lround(255 * (20 * std::log10(peak) + 60) / 72)); };
    REQUIRE(byte_of(r.readouts[0], 0) == 0 && byte_of(r.readouts[0], 1) == 0);  // 1L, 1R
    REQUIRE(byte_of(r.readouts[0], 2) == code(.25));                           // 2L, after its fader and level input
    REQUIRE(byte_of(r.readouts[1], 0) == code(.025));                          // 2R
    REQUIRE(byte_of(r.readouts[5], 1) == code(.25) && byte_of(r.readouts[5], 2) == code(.025)); // OutL, OutR
    const auto fader = uint32_t(r.readouts[6]) >> 6 & 63;
    REQUIRE(fader == uint32_t(std::lround(63 * ws::to_normal(Mod::params[0], 20 * std::log10(.5)))));
    r.unplug(Rig::left(1));
    r.unplug(Rig::right(1));
    for (int i = 0; i < 400; ++i) r.run();
    for (float v : r.readouts) REQUIRE(v == 0.f);
}

void test_state() {
    Rig r;
    Bytes bytes;
    ws2_writer w{sizeof(w), &bytes, sink};
    REQUIRE(r.descriptor->save_state(r.state, &w) == WS2_OK && bytes.size() == 4);
    Source src{&bytes, 0};
    ws2_reader ok{sizeof(ok), &src, source, uint32_t(bytes.size())};
    REQUIRE(r.descriptor->load_state(r.state, &ok) == WS2_OK);
    bytes[0] = 99;
    Source later{&bytes, 0};
    ws2_reader bad{sizeof(bad), &later, source, uint32_t(bytes.size())};
    REQUIRE(r.descriptor->load_state(r.state, &bad) == WS2_UNSUPPORTED);
}

void test_rates() {
    for (double rate : {44100., 96000., 192000.}) {
        Rig r(1, rate);
        r.constant(0, 1.f);
        r.level(0, -20.f);
        for (int i = 0; i < 200; ++i) r.run();
        REQUIRE(near(r.out(0, 3), .1 - .001 / 3, 1e-5));
    }
}

// In the engine: a polyphonic source on channel 1 and a mono source on channel 2 keep their own levels.
template <int Scale> struct Dc {
    static constexpr ws::Info info{"test.dc", "DC", 1};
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
void test_in_engine() {
    wirescape::engine2::Engine e;
    REQUIRE(e.add_node(1, ws::Module<Dc<1>>::descriptor()) && e.add_node(2, ws::Module<Dc<100>>::descriptor()));
    REQUIRE(e.add_node(3, ws::Module<Mod>::descriptor()));
    REQUIRE(e.set_channels(1, 4));
    REQUIRE(e.connect(1, 0, 3, 0) && e.connect(2, 0, 3, 4)); // poly into 1 L, mono into 2 R
    REQUIRE(e.output(3, 0, 0) && e.output(3, 1, 1));
    REQUIRE(e.prepare());
    float left[64]{}, right[64]{};
    float *out[] = {left, right};
    for (int i = 0; i < 100; ++i) {
        allocation_watch::Scope watch;
        REQUIRE(e.render(out, 2, 64) == WS2_OK);
        REQUIRE(watch.allocations() == 0);
    }
    REQUIRE(near(left[63], 110., 1e-2) && near(right[63], 110., 1e-2)); // 1+2+3+4 + 100
}
} // namespace

int main() {
    test_descriptor();
    test_nothing_patched();
    test_mono_and_stereo();
    test_levels_and_sum();
    test_level_input();
    test_polyphony();
    test_smooth();
    test_block_sizes();
    test_readouts();
    test_state();
    test_rates();
    test_in_engine();
    std::puts("channel_mixer tests passed");
    return 0;
}

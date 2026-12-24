// SPDX-License-Identifier: GPL-3.0-only
// Sound Field tests. Kernel, on synthetic recordings: even loudness, where a cloud reads from, pitch, reverse, no
// clicks, the live tape and its record head, silence. Module: descriptor, packed readouts, block-size invariance,
// reset, live recording, extremes and bad input, no allocation; at 44.1, 48, 96 and 192 kHz.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace {
using namespace sound_field;
using Mod = SoundField;
constexpr double kPi = 3.14159265358979;
constexpr double kRates[4] = {44100., 48000., 96000., 192000.};
double db(double v) { return 20 * std::log10(v + 1e-30); }

// ---- kernel ----------------------------------------------------------------------------------------------------
struct Bench {
    std::vector<float> memory;
    std::vector<int16_t> tape_memory;
    std::unique_ptr<Field> field = std::make_unique<Field>();
    LiveTape tape;
    FieldSettings s{};
    double rate;
    std::vector<float> l, r;
    explicit Bench(double sr = 48000, uint64_t seed = 7) : rate(sr) {
        memory.resize(Field::space_floats(sr));
        tape_memory.assign(size_t(LiveTape::frames_for(sr)) * 2, 0);
        tape.attach(tape_memory.data(), LiveTape::frames_for(sr), sr);
        field->prepare(memory.data(), sr, seed);
        field->reset();
        // One cloud in the middle of one centred tile; nothing random, no tone, no space.
        for (auto &c : s.clouds) c = {.5f, .5f, .005f, .5f, 4.f, 0.f, 0.f, 0.f};
        s.clouds[0].level = 1.f;
        s.tiles[0] = {{}, false, .5f, .5f};
        s.drift_rate = .03f;
        s.level = 1.f;
    }
    void load(const std::vector<int16_t> &v, float source_rate = 22050.f) {
        s.tiles[0].view = {v.data(), uint32_t(v.size()), source_rate, 1};
    }
    void render(double seconds) {
        const uint32_t n = uint32_t(seconds * rate);
        l.assign(n, 0.f);
        r.assign(n, 0.f);
        for (uint32_t at = 0; at < n;) {
            const uint32_t m = std::min(field->until_control(), n - at);
            field->render(s, tape, m, l.data() + at, r.data() + at);
            at += m;
        }
    }
    double rms(double from, double to) const {
        double e = 0;
        const size_t a = size_t(from * rate), b = size_t(to * rate);
        for (size_t i = a; i < b; ++i) e += .5 * (double(l[i]) * l[i] + double(r[i]) * r[i]);
        return std::sqrt(e / double(b - a));
    }
    // Level of one frequency in the left channel (Goertzel as a plain correlation).
    double tone(double hz, double from, double to) const {
        double c = 0, q = 0;
        const size_t a = size_t(from * rate), b = size_t(to * rate);
        for (size_t i = a; i < b; ++i) {
            c += l[i] * std::cos(2 * kPi * hz * double(i) / rate);
            q += l[i] * std::sin(2 * kPi * hz * double(i) / rate);
        }
        return 2 * std::sqrt(c * c + q * q) / double(b - a);
    }
};
std::vector<int16_t> soft_noise(size_t n) {
    std::vector<int16_t> v(n);
    Dice d;
    d.seed(3, 1);
    float y = 0;
    for (auto &x : v) x = int16_t((y += .3f * (d.bi() - y)) * 12000.f);
    return v;
}
std::vector<int16_t> sine(size_t n, double hz, double amp, double rate = 22050) {
    std::vector<int16_t> v(n);
    for (size_t i = 0; i < n; ++i) v[i] = int16_t(amp * 32767 * std::sin(2 * kPi * hz * double(i) / rate));
    return v;
}

// Steady noise in, steady noise out: grains must not pump, and more of them must not be louder.
void test_even() {
    const auto noise = soft_noise(22050 * 10);
    double power = 0;
    for (int16_t x : noise) power += double(x) * x / (32768. * 32768.);
    const double source = std::sqrt(power / double(noise.size()));
    for (double rate : kRates)
        for (float density : {3.f, 4.f, 8.f, 12.f}) {
            Bench b(rate);
            b.load(noise);
            b.s.clouds[0].density = density;
            b.s.clouds[0].reach = .025f;
            b.render(8);
            // Centred, so each side carries half the power.
            const double level = db(b.rms(2, 8) / (source * std::sqrt(.5)));
            REQUIRE(std::abs(level) < 1.0);
            for (double t = 2; t < 7.6; t += .2) REQUIRE(std::abs(db(b.rms(t, t + .4) / b.rms(2, 8))) < 3.0);
        }
}

// The place across the tile is the time in the recording; outside every tile is silence.
void test_place() {
    auto v = std::vector<int16_t>(22050 * 10, 0);
    const auto t = sine(22050 * 2, 500, .5);
    std::copy(t.begin(), t.end(), v.begin() + 22050 * 4); // sound from 4 s to 6 s of 10 s
    auto level = [&](float x, float y) {
        Bench b;
        b.load(v);
        b.s.clouds[0].x = x;
        b.s.clouds[0].y = y;
        b.render(3);
        return b.rms(1, 3);
    };
    REQUIRE(level(.5f, .5f) > .1);                    // the middle: 5 s
    REQUIRE(level(.5f - .25f * kTileW, .5f) < 1e-4);  // a quarter in: 2.5 s
    REQUIRE(level(.5f + .25f * kTileW, .5f) < 1e-4);  // three quarters in: 7.5 s
    REQUIRE(level(.5f, .5f + .6f * kTileH) < 1e-6);   // under the tile
    REQUIRE(level(.1f, .5f) < 1e-6);                  // beside it
    const double full = level(.5f, .5f), low = level(.5f, .5f + .33f * kTileH);
    REQUIRE(low < full * .8 && low > full * .2); // fades towards the edge
}

void test_pitch_and_reverse() {
    const auto v = sine(22050 * 10, 441, .4); // whole cycles, so it wraps cleanly
    for (double rate : kRates)
        for (float st : {-12.f, 0.f, 7.f, 12.f})
            for (float reverse : {0.f, 1.f}) {
                Bench b(rate);
                b.load(v);
                b.s.clouds[0].pitch = st;
                b.s.clouds[0].density = 1.f; // one grain at a time: no phase cancellation between grains
                b.s.reverse = reverse;
                b.render(3);
                const double hz = 441 * std::exp2(st / 12.), got = b.tone(hz, 1.0, 1.4);
                REQUIRE(got > 4 * b.tone(hz * 1.0595 * 1.0595, 1.0, 1.4) && got > .02);
            }
}

// A 100 Hz sine can only move so fast. Any chopped edge would move faster.
void test_no_clicks() {
    const auto v = sine(22050 * 4, 100, .5);
    for (double rate : {48000., 96000.}) {
        Bench b(rate);
        b.load(v);
        b.s.scatter = 1;
        b.s.reverse = .5f;
        b.s.drift = 1;
        b.s.drift_rate = .5f;
        auto &c = b.s.clouds[0];
        c.reach = .2f;
        std::vector<float> all;
        Dice d;
        d.seed(11, 2);
        for (int step = 0; step < 80; ++step) { // wild handling, but only of controls that a hand would move
            c.x = .35f + .3f * d.uni();
            c.y = .4f + .2f * d.uni();
            c.size = .06f + 1.5f * d.uni() * d.uni();
            c.density = .25f + 11.75f * d.uni();
            c.spread = d.uni();
            c.level = d.uni();
            b.s.space = step % 4 ? d.uni() : 0.f;
            b.render(.1);
            all.insert(all.end(), b.l.begin(), b.l.end());
        }
        double worst = 0, peak = 0;
        for (size_t i = 1; i < all.size(); ++i) {
            worst = std::max(worst, std::abs(double(all[i]) - all[i - 1]));
            peak = std::max(peak, std::abs(double(all[i])));
        }
        REQUIRE(peak > .1 && peak <= 1.0);
        REQUIRE(worst * rate < 2 * kPi * 100 * 1.0 * 1.6); // amplitude at most 1, and room for the shortest fades
    }
}

// Brute force: however the head behaves, a grain must stay clear of it.
void test_head() {
    Dice d;
    d.seed(5, 9);
    std::vector<int16_t> memory(48000 * 12 * 2);
    LiveTape tape;
    tape.attach(memory.data(), 48000 * 12, 48000);
    for (int take = 0; take < 4; ++take) {
        for (uint32_t i = 0, n = 30000 + d.next() % 400000; i < n; ++i) tape.write(0, 0, true);
        tape.hold();
        for (int k = 0; k < 4000; ++k) {
            const double step = (d.uni() < .5f ? -1 : 1) * std::exp2(d.bi() * 2.0);
            uint32_t length = uint32_t(100 + d.uni() * 8.1 * 48000);
            double start = d.uni() * 48000 * 12;
            tape.keep_clear(start, step, length);
            REQUIRE(length >= 1 && start >= 0 && start < 48000 * 12);
            const double n = 48000 * 12;
            const double ahead = std::fmod(start - tape.head() + n, n);
            for (double head_speed : {0., 1.}) {
                const double end = ahead + (step - head_speed) * length;
                REQUIRE(ahead > 100 && ahead < n - 2 && end > 100 && end < n - 2);
            }
        }
    }
}

// Switching a cloud's level on and off fast must not start extra grains.
void test_gated_level() {
    const auto noise = soft_noise(22050 * 10);
    uint32_t steady = 0;
    for (int hz : {0, 8, 100}) {
        Bench b;
        b.load(noise);
        b.s.clouds[0].size = 2;
        for (int i = 0; i < 2000; ++i) {
            b.s.clouds[0].level = hz && int(i * .005 * hz * 2) % 2 ? 0.f : 1.f;
            b.render(.005);
        }
        const uint32_t grains = b.field->mark(0).count;
        if (!hz) steady = grains;
        REQUIRE(grains >= 15 && grains <= steady + 2);
    }
}

void test_silence() {
    Bench b;
    b.s.space = 1;
    b.render(1);
    for (size_t i = 0; i < b.l.size(); ++i) REQUIRE(std::abs(b.l[i]) < 1e-12f && std::abs(b.r[i]) < 1e-12f);
    const auto noise = soft_noise(22050 * 3);
    b.load(noise);
    b.render(2);
    const double loud = b.rms(1, 2);
    b.s.clouds[0].level = 0;
    b.render(12);
    REQUIRE(b.rms(1, 2) > 1e-4 && b.rms(11, 12) < loud * 1e-3); // the space rings on, then is gone
}

// ---- module ----------------------------------------------------------------------------------------------------
constexpr uint32_t kBlock = 512, IN = INPUTS, OUT = 2, PARAMS = COUNT;
struct Rig {
    struct Store {
        std::vector<unsigned char> bytes = std::vector<unsigned char>(16u << 20);
        size_t used = 0;
    } store;
    static void *WS2_CALL give(void *ctx, size_t bytes, size_t alignment, uint32_t) {
        auto &s = *static_cast<Store *>(ctx);
        const auto base = reinterpret_cast<uintptr_t>(s.bytes.data());
        const size_t at = ((base + s.used + alignment - 1) & ~uintptr_t(alignment - 1)) - base;
        if (at + bytes > s.bytes.size()) return nullptr;
        s.used = at + bytes;
        return s.bytes.data() + at;
    }
    ws2_host host{sizeof(host), &store, give};
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    float input[IN][kBlock]{}, output[OUT][kBlock]{}, values[PARAMS]{}, readouts[8]{};
    const float *input_rows[IN]{}, *param_rows[PARAMS]{};
    float *output_rows[OUT]{};
    ws2_signal inputs[IN]{}, params[PARAMS]{};
    ws2_signal_out outputs[OUT]{};
    ws2_process ctx{};
    double rate;
    std::vector<float> l, r;
    explicit Rig(double sr = 48000) : rate(sr) {
        const ws2_config cfg{sizeof(cfg), sr, kBlock, 1, 123, nullptr, 0};
        state = d->create(&host);
        REQUIRE(state && d->prepare(state, &cfg, &host) == WS2_OK);
        ws2_memory m{};
        m.struct_size = sizeof(m);
        REQUIRE(d->memory_requirements(&cfg, &m) == WS2_OK && store.used <= m.fast_bytes + m.large_bytes + 64);
        for (uint32_t p = 0; p < IN; ++p) {
            input_rows[p] = input[p];
            std::fill_n(input[p], kBlock, Mod::inputs[p].unpatched_value);
            inputs[p] = {sizeof(ws2_signal), &input_rows[p], 1, WS2_CONSTANT};
        }
        for (uint32_t p = 0; p < OUT; ++p) {
            output_rows[p] = output[p];
            outputs[p] = {sizeof(ws2_signal_out), &output_rows[p], 1, 0, 1};
        }
        for (uint32_t p = 0; p < PARAMS; ++p) {
            values[p] = Mod::params[p].initial;
            param_rows[p] = &values[p];
            params[p] = {sizeof(ws2_signal), &param_rows[p], 1, WS2_CONSTANT};
        }
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = sr;
        ctx.channels = 1;
        ctx.input_count = IN;
        ctx.output_count = OUT;
        ctx.param_count = PARAMS;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
        ctx.readout_count = 8;
        ctx.readouts = readouts;
    }
    ~Rig() { d->destroy(state); }
    void run(uint32_t frames) {
        ctx.frames = frames;
        int code = WS2_INVALID;
        {
            allocation_watch::Scope no_alloc;
            code = d->process(state, &ctx);
            REQUIRE(no_alloc.allocations() == 0);
        }
        REQUIRE(code == WS2_OK && outputs[0].channels == 1 && outputs[1].channels == 1);
        ctx.frame_position += frames;
    }
    void render(double seconds, uint32_t block = kBlock) {
        const uint32_t n = uint32_t(seconds * rate);
        l.clear();
        r.clear();
        for (uint32_t at = 0; at < n; at += block) {
            const uint32_t m = std::min(block, n - at);
            run(m);
            l.insert(l.end(), output[0], output[0] + m);
            r.insert(r.end(), output[1], output[1] + m);
        }
    }
    double rms() const {
        double e = 0;
        for (size_t i = 0; i < l.size(); ++i) e += .5 * (double(l[i]) * l[i] + double(r[i]) * r[i]);
        return std::sqrt(e / double(l.size()));
    }
};
struct Packed {
    double x, y;
    uint32_t extra;
};
Packed unpack(float v) {
    const auto n = uint32_t(v);
    REQUIRE(v >= 0 && v <= 16777215.f && float(n) == v);
    return {(n & 2047) / 2047., (n >> 11 & 2047) / 2047., n >> 22};
}

void test_descriptor() {
    const auto *d = ws::Module<Mod>::descriptor();
    REQUIRE(!std::strcmp(d->id, "essentials.sound_field") && !std::strcmp(d->name, "Sound Field") && d->version == 1);
    REQUIRE(d->param_count == 61 && d->readout_count == 8 && d->input_count == 4 && d->output_count == 2);
    const char *ports[6] = {"live_left", "live_right", "record", "level_cv", "left", "right"};
    for (uint32_t i = 0; i < 6; ++i) REQUIRE(!std::strcmp(i < 4 ? d->inputs[i].id : d->outputs[i - 4].id, ports[i]));
    const char *cloud[8] = {"x", "y", "reach", "size", "density", "pitch", "spread", "level"};
    const char *tile[3] = {"source", "x", "y"};
    const char *rest[8] = {"drift", "drift_rate", "scatter", "reverse", "tone", "space", "level", "play"};
    for (uint32_t i = 0; i < 61; ++i) {
        char id[32];
        if (i < 32) std::snprintf(id, sizeof(id), "c%u_%s", i / 8 + 1, cloud[i % 8]);
        else if (i < 53) std::snprintf(id, sizeof(id), "t%u_%s", (i - 32) / 3 + 1, tile[(i - 32) % 3]);
        else std::snprintf(id, sizeof(id), "%s", rest[i - 53]);
        REQUIRE(!std::strcmp(d->params[i].id, id) && d->params[i].legacy_index == i);
        const bool source = (i >= 32 && i < 53 && (i - 32) % 3 == 0) || i == PLAY; // the stepped ones
        REQUIRE(bool(d->params[i].flags & WS2_MODULATABLE) == !source && (d->params[i].step == 1.f) == source);
    }
    REQUIRE(d->params[PLAY].initial == PLAY_TILES); // patches saved before `play` existed must not change
    for (const auto &rec : kRecordings) {
        REQUIRE(rec.frames > rec.rate * 3 && rec.rate == 22050);
        // The end runs into the start, so the wrap is no bigger a step than the recording makes anyway.
        int widest = 0;
        for (uint32_t i = 1; i < rec.frames; ++i) widest = std::max(widest, std::abs(rec.samples[i] - rec.samples[i - 1]));
        REQUIRE(std::abs(rec.samples[0] - rec.samples[rec.frames - 1]) <= widest);
    }
}

// A fresh module plays by itself, in stereo, at a sensible level, at every rate.
void test_fresh() {
    for (double rate : kRates) {
        Rig g(rate);
        g.render(8);
        const double level = db(g.rms());
        REQUIRE(level > -36 && level < -14);
        double side = 0;
        for (size_t i = 0; i < g.l.size(); ++i) side += std::abs(g.l[i] - g.r[i]);
        REQUIRE(side > 0);
    }
}

// `play` = Always: wherever the clouds are, they sound, from the start, with nothing patched.
void test_always() {
    struct Place {
        float x, y;
    };
    for (double rate : {48000., 96000.})
        for (const Place at : {Place{.40f, .36f}, Place{.78f, .84f}, Place{0, 1}, Place{1, 0}, Place{.5f, .84f}, Place{.22f, .24f}}) {
            Rig g(rate), tiles(rate);
            for (Rig *r : {&g, &tiles}) {
                for (uint32_t k = 0; k < kClouds; ++k) {
                    r->values[CLOUD + k * C_COUNT + C_X] = at.x;
                    r->values[CLOUD + k * C_COUNT + C_Y] = at.y;
                }
                for (uint32_t t : {0u, 1u, 2u, 5u}) r->values[TILE + t * T_COUNT] = 5.f; // the steady waterfall
                r->values[SPACE] = 0;
            }
            g.values[PLAY] = PLAY_ALWAYS;
            g.render(.25);
            REQUIRE(db(g.rms()) > -40);
            for (int i = 0; i < 40; ++i) {
                g.render(.5);
                REQUIRE(db(g.rms()) > -38);
            }
        }
    // Tiles keeps its silent places. This was the silence the owner met: a gap, and a Live tile with nothing recorded.
    for (const Place at : {Place{.40f, .36f}, Place{.78f, .84f}}) {
        Rig g;
        for (uint32_t k = 0; k < 2; ++k) {
            g.values[CLOUD + k * C_COUNT + C_X] = at.x;
            g.values[CLOUD + k * C_COUNT + C_Y] = at.y;
            g.values[CLOUD + k * C_COUNT + C_REACH] = .01f;
        }
        g.values[DRIFT] = 0;
        g.render(10);
        REQUIRE(g.rms() < 1e-9);
    }
    {
        Rig g; // a patched but silent live input is no sound either; once it plays, the cloud returns to it
        for (uint32_t k = 0; k < 2; ++k) {
            g.values[CLOUD + k * C_COUNT + C_X] = .78f;
            g.values[CLOUD + k * C_COUNT + C_Y] = .84f;
        }
        g.values[DRIFT] = 0;
        g.values[PLAY] = PLAY_ALWAYS;
        g.inputs[LIVE_L].flags = WS2_CONNECTED;
        g.render(3);
        REQUIRE(db(g.rms()) > -45 && unpack(g.readouts[0]).x < .7);
        for (uint32_t i = 0; i < kBlock; ++i) g.input[LIVE_L][i] = i % 32 < 16 ? .3f : -.3f;
        g.render(12);
        REQUIRE(unpack(g.readouts[0]).x > .65 && unpack(g.readouts[0]).y > .65);
    }
    {
        Rig g; // an empty field has nothing to play
        for (uint32_t t = 0; t < kTiles; ++t) g.values[TILE + t * T_COUNT] = 0;
        g.values[PLAY] = PLAY_ALWAYS;
        g.render(2);
        REQUIRE(g.rms() < 1e-9);
    }
}

// Off fades out without a click, and back on starts at once.
void test_play_switch() {
    const auto tone = sine(22050 * 4, 100, .5);
    Bench b;
    b.load(tone);
    b.s.always = true;
    auto &c = b.s.clouds[0];
    c.size = 3;
    std::vector<float> all;
    const auto keep = [&] { all.insert(all.end(), b.l.begin(), b.l.end()); };
    for (int round = 0; round < 6; ++round) {
        b.s.playing = true;
        b.render(.3);
        keep();
        REQUIRE(b.rms(.15, .3) > .02); // a 3 s grain alone would still be almost silent here
        b.s.playing = false;
        b.render(round % 2 ? 4. : .4);
        keep();
        REQUIRE(b.rms(.35, .4) < 1e-4);
    }
    double worst = 0;
    for (size_t i = 1; i < all.size(); ++i) worst = std::max(worst, std::abs(double(all[i]) - all[i - 1]));
    REQUIRE(worst * 48000 < 2 * kPi * 100 * 1.6);
}

void test_level_cv() {
    Rig a, b;
    a.render(3);
    b.inputs[LEVEL_CV].flags = WS2_CONNECTED;
    b.render(3);
    REQUIRE(a.l == b.l && a.r == b.r); // 1 is unity, exactly
    const auto hold = [&](float v) {
        std::fill_n(b.input[LEVEL_CV], kBlock, v);
        b.render(.05);
        a.render(.05);
        a.render(.5);
        b.render(.5);
    };
    hold(.25f);
    for (size_t i = 0; i < a.l.size(); ++i) REQUIRE(std::abs(a.l[i] * .25f - b.l[i]) < 1e-5f);
    hold(0);
    REQUIRE(b.rms() == 0);
    hold(-1); // the lower half of a bipolar LFO is silence, not inverted sound
    REQUIRE(b.rms() == 0);
    hold(5);
    REQUIRE(a.l == b.l);
}

void test_blocks_and_reset() {
  for (const float play : {float(PLAY_TILES), float(PLAY_ALWAYS)}) {
    Rig a, b, c;
    a.values[PLAY] = b.values[PLAY] = c.values[PLAY] = play;
    a.render(3, 512);
    b.render(3, 37);
    c.render(3, 64);
    // Same grains at the same places; only the order in which floats are summed may differ.
    for (size_t i = 0; i < a.l.size(); ++i)
        REQUIRE(std::abs(a.l[i] - b.l[i]) < 1e-5f && std::abs(a.r[i] - b.r[i]) < 1e-5f && std::abs(a.l[i] - c.l[i]) < 1e-5f);
    b.d->reset(b.state);
    b.render(3, 512);
    REQUIRE(a.l == b.l && a.r == b.r);
  }
}

void test_readouts() {
    Rig g;
    g.values[DRIFT] = 0;
    uint32_t last = 4, changes = 0;
    for (int i = 0; i < 400; ++i) {
        g.run(512);
        const auto p = unpack(g.readouts[4]), grain = unpack(g.readouts[0]);
        REQUIRE(std::abs(p.x - .22) < .001 && std::abs(p.y - .24) < .001);
        if (grain.extra != last) {
            last = grain.extra;
            ++changes;
            REQUIRE(std::hypot(grain.x - .22, (grain.y - .24) / 1.5) < .072);
        }
        REQUIRE(unpack(g.readouts[2]).extra == 0); // cloud 3 is silent
    }
    REQUIRE(changes >= 5 && changes <= 12); // 4.3 s at one grain per 0.55 s
    g.values[DRIFT] = 1;
    g.values[DRIFT_RATE] = .5f;
    double far = 0;
    for (int i = 0; i < 400; ++i) {
        g.run(512);
        far = std::max(far, std::abs(unpack(g.readouts[4]).x - .22));
    }
    REQUIRE(far > .03 && far < .25);
}

void test_live() {
    // Cloud 1 on the live tile, everything else quiet.
    auto setup = [](Rig &g) {
        g.values[CLOUD + C_X] = .78f;
        g.values[CLOUD + C_Y] = .84f;
        g.values[CLOUD + C_REACH] = .1f;
        g.values[CLOUD + C_SIZE] = .3f;
        g.values[CLOUD + C_COUNT + C_LEVEL] = 0;
        g.values[DRIFT] = 0;
        g.values[SPACE] = 0;
    };
    double at = 0;
    auto feed = [&](Rig &g, double seconds, float gate) {
        double e = 0;
        uint32_t n = 0;
        for (double t = 0; t < seconds; t += kBlock / g.rate) {
            for (uint32_t i = 0; i < kBlock; ++i, at += 1) {
                g.input[LIVE_L][i] = float(.4 * std::sin(2 * kPi * 300 * at / g.rate));
                g.input[RECORD][i] = gate;
            }
            g.run(kBlock);
            for (uint32_t i = 0; i < kBlock; ++i, ++n) e += double(g.output[0][i]) * g.output[0][i];
        }
        return std::sqrt(e / n);
    };
    {
        Rig g; // nothing patched: an empty tape
        setup(g);
        REQUIRE(feed(g, 2, 0) < 1e-9 && unpack(g.readouts[4]).extra == 0);
    }
    {
        Rig g; // patched, with Record unpatched: always recording
        setup(g);
        g.inputs[LIVE_L].flags = WS2_CONNECTED;
        feed(g, 12.5, 0);
        REQUIRE(feed(g, 3, 0) > .02 && unpack(g.readouts[4]).extra == 3);
    }
    {
        Rig a, b; // recording and playing at once doesn't depend on the block size either
        for (Rig *g : {&a, &b}) {
            setup(*g);
            g->inputs[LIVE_L].flags = WS2_CONNECTED;
            for (uint32_t i = 0; i < kBlock; ++i) g->input[LIVE_L][i] = .3f;
        }
        a.render(4, 512);
        b.render(4, 37);
        for (size_t i = 0; i < a.l.size(); ++i) REQUIRE(std::abs(a.l[i] - b.l[i]) < 1e-5f);
    }
    {
        Rig g; // gated: record, stop, keep playing; the head stays; reset forgets
        setup(g);
        g.inputs[LIVE_L].flags = g.inputs[RECORD].flags = WS2_CONNECTED;
        REQUIRE(feed(g, 1, 0) < 1e-9 && unpack(g.readouts[4]).extra == 0);
        feed(g, 9, 1);
        REQUIRE(feed(g, 3, 0) > .02 && unpack(g.readouts[4]).extra == 2);
        const uint32_t head = unpack(g.readouts[5]).extra | unpack(g.readouts[6]).extra << 2 | unpack(g.readouts[7]).extra << 4;
        REQUIRE(head == 48); // 9 s of 12
        g.d->reset(g.state);
        REQUIRE(feed(g, 1, 0) < 1e-9 && unpack(g.readouts[4]).extra == 0);
    }
}

void test_extremes() {
    Dice dice;
    dice.seed(99, 4);
    const float bad[4] = {NAN, INFINITY, -INFINITY, 1e30f};
    for (double rate : kRates) {
        Rig g(rate);
        for (uint32_t p = 0; p < IN; ++p) g.inputs[p].flags = WS2_CONNECTED;
        for (int round = 0; round < 250; ++round) {
            for (uint32_t p = 0; p < PARAMS; ++p) {
                const uint32_t pick = dice.next() % 8;
                const auto &q = Mod::params[p];
                g.values[p] = pick < 3 ? q.minimum : pick < 6 ? q.maximum : pick == 6 ? q.initial : bad[dice.next() % 4];
            }
            for (uint32_t p = 0; p < IN; ++p)
                for (uint32_t i = 0; i < kBlock; ++i) g.input[p][i] = dice.next() % 50 ? dice.bi() * 2 : bad[dice.next() % 4];
            g.run(1 + dice.next() % kBlock);
            for (uint32_t i = 0; i < g.ctx.frames; ++i)
                REQUIRE(std::abs(g.output[0][i]) <= 1.f && std::abs(g.output[1][i]) <= 1.f);
        }
    }
}
} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    test_descriptor();
    test_even();
    test_place();
    test_pitch_and_reverse();
    test_no_clicks();
    test_head();
    test_gated_level();
    test_silence();
    test_fresh();
    test_always();
    test_play_switch();
    test_level_cv();
    test_blocks_and_reset();
    test_readouts();
    test_live();
    test_extremes();
    std::puts("sound_field: descriptor, even grains, place, pitch, reverse, no clicks, record head, silence, always playing, play switch, level CV, readouts, "
              "live tape, block invariance, reset, extremes, no allocations PASS");
}

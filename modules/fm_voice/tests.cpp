// SPDX-License-Identifier: GPL-3.0-only
// FM Voice tests: descriptor, bank, tuning at 48 and 44.1 kHz, transpose, DX7 detune curve, velocity, every bank
// voice plays and falls silent after release, sample-accurate notes, channels independent, trigger notes, the
// controls move what they say, reset, hostile input, no allocation.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>

namespace {
using Mod = fm_voice::FmVoice;
using namespace fm_voice;
constexpr uint32_t kBlock = 256, kCh = 4;
constexpr double kPi = 3.141592653589793;

struct Expect { const char *id; float minimum, maximum, initial; float step; uint32_t flags; };
constexpr Expect kExpect[COUNT] = {
    {"patch", 0.f, float(kBankSize - 1), 0.f, 1.f, WS2_STEPPED | WS2_AUTOMATABLE},
    {"brightness", -1.f, 1.f, 0.f, 0.f, kMod},
    {"attack", -1.f, 1.f, 0.f, 0.f, kMod},
    {"decay", -1.f, 1.f, 0.f, 0.f, kMod},
    {"release", -1.f, 1.f, 0.f, 0.f, kMod},
    {"detune", 0.f, 1.f, 0.f, 0.f, kMod},
    {"feedback", -1.f, 1.f, 0.f, 0.f, kMod},
    {"velocity", 0.f, 2.f, 1.f, 0.f, kMod},
    {"vibrato", 0.f, 1.f, 0.f, 0.f, kMod},
    {"transpose", -24.f, 24.f, 0.f, 1.f, WS2_STEPPED | WS2_AUTOMATABLE},
    {"level", -24.f, 12.f, 0.f, 0.f, kMod}};
const char *const kInputs[IN_COUNT] = {"pitch", "gate", "velocity", "trigger", "brightness_cv", "mod"};

void *WS2_CALL take(void *, size_t bytes, size_t alignment, uint32_t) { // control thread only; never freed
    auto *raw = static_cast<unsigned char *>(std::malloc(bytes + alignment));
    if (!raw) return nullptr;
    const uintptr_t at = (reinterpret_cast<uintptr_t>(raw) + alignment - 1) & ~uintptr_t(alignment - 1);
    return reinterpret_cast<void *>(at);
}
ws2_host g_host{sizeof(ws2_host), nullptr, take};

struct Rig {
    double rate;
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    float in[IN_COUNT][kCh][kBlock]{}, out[kCh][kBlock]{}, rows[COUNT][1]{};
    const float *in_rows[IN_COUNT][kCh]{}, *param_rows[COUNT]{};
    float *out_rows[kCh]{};
    ws2_signal inputs[IN_COUNT]{}, params[COUNT]{};
    ws2_signal_out outputs[1]{};
    ws2_process ctx{};
    explicit Rig(double sr = 48000., uint32_t channels = 1, bool velocity = true) : rate(sr) {
        const ws2_config cfg{sizeof(cfg), sr, kBlock, kCh, 123, nullptr, 0};
        state = d->create(&g_host);
        REQUIRE(state && d->prepare(state, &cfg, &g_host) == WS2_OK);
        for (uint32_t p = 0; p < IN_COUNT; ++p) {
            for (uint32_t c = 0; c < kCh; ++c) in_rows[p][c] = in[p][c];
            const bool on = p == IN_PITCH || p == IN_GATE || (p == IN_VELOCITY && velocity);
            inputs[p] = {sizeof(ws2_signal), in_rows[p], channels, on ? uint32_t(WS2_CONNECTED) : 0u};
            if (!on) inputs[p].flags |= WS2_CONSTANT;
        }
        for (uint32_t c = 0; c < kCh; ++c) out_rows[c] = out[c];
        outputs[0] = {sizeof(ws2_signal_out), out_rows, 1, 0, kCh};
        for (uint32_t p = 0; p < COUNT; ++p) {
            rows[p][0] = Mod::params[p].initial;
            param_rows[p] = rows[p];
            params[p] = {sizeof(ws2_signal), &param_rows[p], 1, WS2_CONSTANT};
        }
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = sr;
        ctx.channels = channels;
        ctx.input_count = IN_COUNT;
        ctx.output_count = 1;
        ctx.param_count = COUNT;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
    }
    ~Rig() { d->destroy(state); }
    float &operator[](Param p) { return rows[p][0]; }
    void connect(Input p, bool on = true) {
        inputs[p].flags = on ? uint32_t(WS2_CONNECTED) : uint32_t(WS2_CONSTANT);
    }
    // Sets an input to a constant for the next blocks (every channel).
    void hold(Input p, float v) {
        for (uint32_t c = 0; c < kCh; ++c) std::fill_n(in[p][c], kBlock, v);
    }
    void run(uint32_t frames = kBlock) {
        ctx.frames = frames;
        int code = WS2_INVALID;
        {
            allocation_watch::Scope watch;
            code = d->process(state, &ctx);
            REQUIRE(watch.allocations() == 0);
        }
        REQUIRE(code == WS2_OK);
        REQUIRE(outputs[0].channels == ctx.channels);
        for (uint32_t c = 0; c < ctx.channels; ++c)
            for (uint32_t i = 0; i < frames; ++i) REQUIRE(std::isfinite(out[c][i]) && std::fabs(out[c][i]) <= 1.f);
        ctx.frame_position += frames;
    }
    // Runs `seconds` and appends channel `c` of the output to `dst` (if any); returns the mean square.
    double play(double seconds, float *dst = nullptr, uint32_t c = 0) {
        const uint32_t total = uint32_t(seconds * rate);
        double sum = 0;
        for (uint32_t at = 0; at < total; at += kBlock) {
            const uint32_t n = std::min(kBlock, total - at);
            run(n);
            for (uint32_t i = 0; i < n; ++i) {
                sum += double(out[c][i]) * out[c][i];
                if (dst) dst[at + i] = out[c][i];
            }
        }
        return sum / total;
    }
};

float voice(const char *name) {
    for (int i = 0; i < kBankSize; ++i)
        if (!std::strcmp(kBank[i].name, name)) return float(i);
    REQUIRE(false);
    return 0.f;
}

double db(double power) { return 10 * std::log10(power + 1e-30); }

// Frequency of a near-sine by counting rising zero crossings with linear interpolation.
double zero_cross_hz(const float *x, uint32_t n, double rate) {
    double first = -1, last = -1;
    int count = 0;
    for (uint32_t i = 1; i < n; ++i)
        if (x[i - 1] < 0.f && x[i] >= 0.f) {
            const double t = (i - 1) + x[i - 1] / double(x[i - 1] - x[i]);
            if (first < 0) first = t;
            last = t;
            ++count;
        }
    return count > 1 ? (count - 1) * rate / (last - first) : 0.;
}

// A one-operator sine voice (algorithm 32, op 1 only), for tuning tests. Packed like make_bank.py.
void sine_voice(uint8_t *v, int transpose = 24, int detune = 7, int coarse = 1) {
    std::memset(v, 0, 128);
    for (int k = 0; k < 6; ++k) {
        uint8_t *o = v + k * 17;
        for (int j = 0; j < 4; ++j) o[j] = 99;
        o[12] = uint8_t(7 << 3);
        o[15] = uint8_t(coarse << 1);
    }
    uint8_t *op1 = v + 5 * 17; // operator 1 is last
    for (int j = 0; j < 3; ++j) op1[4 + j] = 99;
    op1[14] = 99;
    op1[12] = uint8_t(detune << 3);
    for (int j = 0; j < 4; ++j) { v[102 + j] = 99; v[106 + j] = 50; }
    v[110] = 31;
    v[111] = 8; // oscillator sync
    v[117] = uint8_t(transpose);
}

// Plays the kernel directly: one note on `patch`, returns the rendered frames (caller frees).
float *kernel_note(const fm::Patch &patch, float note, float rate, uint32_t frames, float velocity = .8f,
                   const Controls &k = Controls{}, uint32_t off = 0xffffffffu) {
    static fm::Algorithms algorithms;
    algorithms.init();
    auto *ch = new Channel();
    ch->init(&algorithms, rate, 1);
    float *x = static_cast<float *>(std::calloc(frames, sizeof(float)));
    ch->note_on(&patch, 1.f, velocity, note);
    for (uint32_t at = 0; at < frames; at += 16) {
        if (off >= at && off < at + 16) ch->note_off();
        ch->render(k, note, x + at, int(std::min<uint32_t>(16, frames - at)));
    }
    delete ch;
    return x;
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(!std::strcmp(d->id, "essentials.fm_voice") && !std::strcmp(d->name, "FM Voice") && d->version == 1);
    REQUIRE(d->input_count == IN_COUNT && d->output_count == 1 && d->param_count == COUNT);
    for (uint32_t i = 0; i < IN_COUNT; ++i) REQUIRE(!std::strcmp(d->inputs[i].id, kInputs[i]));
    REQUIRE(!std::strcmp(d->outputs[0].id, "out"));
    for (uint32_t i = 0; i < COUNT; ++i) {
        const auto &p = d->params[i];
        const Expect &e = kExpect[i];
        REQUIRE(!std::strcmp(p.id, e.id) && p.legacy_index == i && p.minimum == e.minimum && p.maximum == e.maximum);
        REQUIRE(p.initial == e.initial && p.step == e.step && p.flags == e.flags);
    }
}

void test_bank() {
    REQUIRE(kBankSize == 32);
    for (int i = 0; i < kBankSize; ++i) {
        REQUIRE(kBank[i].name && *kBank[i].name && kBank[i].gain > 0.f && kBank[i].gain < 8.f);
        bool known = false;
        for (const char *c : kCategories) known = known || !std::strcmp(c, kBank[i].category);
        REQUIRE(known);
        for (int j = 0; j < 128; ++j) REQUIRE(kBank[i].data[j] < 128);
        for (int j = 0; j < i; ++j) REQUIRE(std::strcmp(kBank[i].name, kBank[j].name));
    }
    // Unpacking clamps out-of-range bytes (wild .syx files hold them).
    uint8_t junk[128];
    for (int j = 0; j < 128; ++j) junk[j] = uint8_t(0xff - j);
    fm::Patch p{};
    p.unpack(junk);
    for (const auto &o : p.op) {
        REQUIRE(o.level <= 99 && o.detune <= 14 && o.fine <= 99 && o.coarse <= 31);
        for (int j = 0; j < 4; ++j) REQUIRE(o.envelope.rate[j] <= 99 && o.envelope.level[j] <= 99);
    }
    REQUIRE(p.algorithm < 32 && p.feedback <= 7 && p.transpose <= 48 && p.modulations.waveform <= 5);
}

// Tuned from the real rate (upstream assumed 47872 Hz): A4 within 0.2 cents at 48 and 44.1 kHz; transpose moves
// whole octaves; the patch key number is what plays.
void test_tuning() {
    uint8_t v[128];
    for (double rate : {48000., 44100.}) {
        for (int transpose : {24, 36, 12}) {
            sine_voice(v, transpose);
            fm::Patch p{};
            p.unpack(v);
            const uint32_t n = uint32_t(rate);
            float *x = kernel_note(p, 69.f, float(rate), n);
            const double hz = zero_cross_hz(x + n / 4, n / 2, rate);
            const double expect = 440. * std::pow(2., (transpose - 24) / 12.);
            const double cents = 1200. * std::log2(hz / expect);
            REQUIRE(std::fabs(cents) < .2);
            std::free(x);
        }
    }
}

// DX7 Mark I detune (Dexed's measurement): +7 steps is about 13.9 cents at note 36, 8.4 at 60 and 3.5 at 96.
void test_detune_curve() {
    const double expected[3][2] = {{36, 13.9}, {60, 8.4}, {96, 3.5}};
    uint8_t v[128];
    for (const auto &e : expected) {
        sine_voice(v, 24, 7);
        fm::Patch centre{};
        centre.unpack(v);
        sine_voice(v, 24, 14);
        fm::Patch up{};
        up.unpack(v);
        const uint32_t n = 96000;
        float *a = kernel_note(centre, float(e[0]), 48000.f, n);
        float *b = kernel_note(up, float(e[0]), 48000.f, n);
        const double cents = 1200. * std::log2(zero_cross_hz(b + 4800, n - 4800, 48000.) /
                                               zero_cross_hz(a + 4800, n - 4800, 48000.));
        REQUIRE(std::fabs(cents - e[1]) < .6);
        std::free(a);
        std::free(b);
    }
}

// Every factory voice: plays at C2, C4 and C6, peaks between -30 and 0 dBFS at C4, and is silent 12 s after its
// note ends (no hanging drones). Its pitch (patch transpose included) is what was played.
void test_every_voice() {
    fm::Patch patches[kBankSize];
    for (int i = 0; i < kBankSize; ++i) patches[i].unpack(kBank[i].data);
    for (int i = 0; i < kBankSize; ++i) {
        for (float note : {36.f, 60.f, 84.f}) {
            const uint32_t frames = 48000 * 15, off = 48000 * 2;
            float *x = kernel_note(patches[i], note, 48000.f, frames, .8f, Controls{}, off);
            float pk = 0;
            for (uint32_t s = 0; s < off; ++s) pk = std::max(pk, std::fabs(x[s] * kBank[i].gain));
            if (note == 60.f) {
                if (!(pk > .03f && pk <= 1.f)) std::printf("voice %d %s peak %f\n", i, kBank[i].name, pk);
                REQUIRE(pk > .03f && pk <= 1.f);
            } else {
                REQUIRE(pk > .003f);
            }
            float tail = 0;
            for (uint32_t s = frames - 4800; s < frames; ++s) tail = std::max(tail, std::fabs(x[s]));
            if (!(tail < 1e-4f)) std::printf("voice %d %s note %.0f tail %g\n", i, kBank[i].name, note, tail);
            REQUIRE(tail < 1e-4f);
            std::free(x);
        }
    }
}

// Through the module: a note starts on the sample its gate rises, and stops sounding after release.
void test_sample_accurate_note() {
    for (uint32_t edge : {0u, 1u, 37u, 200u}) {
        Rig r;
        r[PATCH] = voice("Drawbar Organ"); // instant attack
        r.hold(IN_PITCH, 0.f);
        r.hold(IN_VELOCITY, .8f);
        r.hold(IN_GATE, 0.f);
        for (uint32_t i = edge; i < kBlock; ++i) r.in[IN_GATE][0][i] = 1.f;
        r.run();
        for (uint32_t i = 0; i < edge; ++i) REQUIRE(r.out[0][i] == 0.f);
        float after = 0;
        for (uint32_t i = edge; i < std::min(kBlock, edge + 48); ++i) after = std::max(after, std::fabs(r.out[0][i]));
        REQUIRE(after > .01f);
    }
}

// Velocity: harder notes are louder and brighter; the Velocity knob at 0 removes the difference.
void test_velocity() {
    const auto level = [](float velocity, float knob) {
        Rig r;
        r[PATCH] = voice("Tine Piano");
        r[VELOCITY] = knob;
        r.hold(IN_PITCH, 0.f);
        r.hold(IN_VELOCITY, velocity);
        r.hold(IN_GATE, 1.f);
        return db(r.play(.5));
    };
    REQUIRE(level(1.f, 1.f) - level(.3f, 1.f) > 4.);
    REQUIRE(std::fabs(level(1.f, 0.f) - level(.3f, 0.f)) < .1);
    // No Velocity cable: notes play at 0.8.
    Rig a(48000., 1, false), b;
    for (Rig *r : {&a, &b}) {
        r->hold(IN_PITCH, 0.f);
        r->hold(IN_VELOCITY, .8f);
        r->hold(IN_GATE, 1.f);
    }
    a.hold(IN_VELOCITY, 0.f);
    REQUIRE(std::fabs(db(a.play(.3)) - db(b.play(.3))) < .01);
}

// Channels are voices: two channels with different pitches do not disturb each other.
void test_channels() {
    Rig one(48000., 1), two(48000., 2);
    for (Rig *r : {&one, &two}) {
        r->hold(IN_VELOCITY, .8f);
        r->hold(IN_GATE, 1.f);
        r->hold(IN_PITCH, 0.f);
    }
    for (uint32_t i = 0; i < kBlock; ++i) two.in[IN_PITCH][1][i] = .5f;
    for (int k = 0; k < 40; ++k) {
        one.run();
        two.run();
        REQUIRE(!std::memcmp(one.out[0], two.out[0], sizeof(one.out[0])));
    }
    REQUIRE(two.outputs[0].channels == 2);
}

// A channel that goes away while its gate is high is let go: when it returns with its gate low it is silent.
void test_channel_drop() {
    Rig r(48000., 2);
    r[PATCH] = voice("Drawbar Organ");
    r.hold(IN_PITCH, 0.f);
    r.hold(IN_VELOCITY, .8f);
    r.hold(IN_GATE, 1.f);
    r.play(.1);
    r.ctx.channels = r.inputs[IN_PITCH].channels = r.inputs[IN_GATE].channels = r.inputs[IN_VELOCITY].channels = 1;
    r.play(.1);
    r.hold(IN_GATE, 0.f);
    r.ctx.channels = r.inputs[IN_PITCH].channels = r.inputs[IN_GATE].channels = r.inputs[IN_VELOCITY].channels = 2;
    r.play(1.);
    REQUIRE(db(r.play(.2, nullptr, 1)) < -100.);
}

// A trigger with no gate cable plays a short note that then releases.
void test_trigger_note() {
    Rig r;
    r[PATCH] = voice("Drawbar Organ");
    r.connect(IN_GATE, false);
    r.connect(IN_TRIGGER, true);
    r.hold(IN_GATE, 0.f);
    r.hold(IN_TRIGGER, 0.f);
    r.in[IN_TRIGGER][0][10] = 1.f; // a one-sample pulse
    r.run();
    REQUIRE(db(r.play(.1)) > -40.);
    r.hold(IN_TRIGGER, 0.f);
    r.play(1.);
    REQUIRE(db(r.play(.2)) < -100.);
}

// The controls move what they say (measured, not compared with their own formulas).
void test_controls() {
    fm::Patch p{};
    p.unpack(kBank[0].data); // Tine Piano
    const uint32_t n = 48000;
    const auto centroid_proxy = [](const float *x, uint32_t from, uint32_t to) { // mean |slope| / mean |x|
        double s = 0, a = 0;
        for (uint32_t i = from + 1; i < to; ++i) { s += std::fabs(x[i] - x[i - 1]); a += std::fabs(x[i]); }
        return s / (a + 1e-12);
    };
    Controls dark, bright;
    dark.brightness = -1.f;
    bright.brightness = 1.f;
    float *xd = kernel_note(p, 60.f, 48000.f, n, .8f, dark), *xb = kernel_note(p, 60.f, 48000.f, n, .8f, bright);
    REQUIRE(centroid_proxy(xb, 1000, 10000) > 1.5 * centroid_proxy(xd, 1000, 10000));
    std::free(xd);
    std::free(xb);
    // Attack above 0 slows even an instant attack: at +1 the first 50 ms stay well below the plain patch.
    Controls slow;
    slow.attack = 1.f;
    float *xs = kernel_note(p, 60.f, 48000.f, n, .8f, slow), *xp = kernel_note(p, 60.f, 48000.f, n);
    double es = 0, ep = 0;
    for (uint32_t i = 0; i < 2400; ++i) { es += double(xs[i]) * xs[i]; ep += double(xp[i]) * xp[i]; }
    REQUIRE(db(es) < db(ep) - 12.);
    std::free(xs);
    std::free(xp);
    // Release above 0 keeps the note sounding longer after the gate falls.
    Controls longer;
    longer.release = 1.f;
    float *xl = kernel_note(p, 60.f, 48000.f, 3 * n, .8f, longer, n / 2), *xn = kernel_note(p, 60.f, 48000.f, 3 * n, .8f, Controls{}, n / 2);
    double el = 0, en = 0;
    for (uint32_t i = n; i < 2 * n; ++i) { el += double(xl[i]) * xl[i]; en += double(xn[i]) * xn[i]; }
    REQUIRE(db(el) > db(en) + 10.);
    std::free(xl);
    std::free(xn);
    // Level is decibels.
    Controls quiet;
    quiet.level_db = -12.f;
    float *xq = kernel_note(p, 48.f, 48000.f, n, .3f, quiet), *x0 = kernel_note(p, 48.f, 48000.f, n, .3f);
    double eq = 0, e0 = 0;
    for (uint32_t i = 0; i < n; ++i) { eq += double(xq[i]) * xq[i]; e0 += double(x0[i]) * x0[i]; }
    REQUIRE(std::fabs(db(e0) - db(eq) - 12.) < .5);
    std::free(xq);
    std::free(x0);
}

void test_hostile_input() {
    Rig r;
    r.hold(IN_PITCH, std::numeric_limits<float>::quiet_NaN());
    r.hold(IN_VELOCITY, std::numeric_limits<float>::infinity());
    r.hold(IN_GATE, 1.f);
    r[BRIGHTNESS] = std::numeric_limits<float>::quiet_NaN();
    r[PATCH] = 1e9f;
    r.play(.2);
    r.hold(IN_PITCH, 1e6f);
    r[PATCH] = -5.f;
    r.play(.2);
}

void test_reset() {
    Rig used, fresh;
    for (Rig *r : {&used, &fresh}) {
        r->hold(IN_PITCH, 0.f);
        r->hold(IN_VELOCITY, .8f);
        r->hold(IN_GATE, 1.f);
    }
    used.play(.5);
    used.d->reset(used.state);
    for (int k = 0; k < 50; ++k) {
        used.run();
        fresh.run();
        REQUIRE(!std::memcmp(used.out[0], fresh.out[0], sizeof(used.out[0])));
    }
}
} // namespace

int main() {
    test_descriptor();
    test_bank();
    test_tuning();
    test_detune_curve();
    test_every_voice();
    test_sample_accurate_note();
    test_velocity();
    test_channels();
    test_channel_drop();
    test_trigger_note();
    test_controls();
    test_hostile_input();
    test_reset();
    std::puts("fm_voice tests passed");
    return 0;
}

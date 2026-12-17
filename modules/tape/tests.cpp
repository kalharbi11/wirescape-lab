// SPDX-License-Identifier: GPL-3.0-only
// Tape tests: descriptor, unity path, where pulls land and how they come back, tuned speeds, gate and Hold,
// timing (How Often, clock, React), echo time and loop gain, wear, block-size invariance, reset and state,
// extremes, no allocation; at 44.1, 48, 96 and 192 kHz.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace {
using Mod = tape::Tape;
using namespace tape;
constexpr uint32_t kBlock = 256, IN = 4, OUT = 4, PARAMS = 22;
constexpr double kRates[4] = {44100., 48000., 96000., 192000.};
struct PortExpect { const char *id; uint32_t hint, poly; const char *pair; };
struct ParamExpect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; };
constexpr PortExpect kIn[IN] = {{"left", WS2_AUDIO, WS2_SUM, "stereo"}, {"right", WS2_AUDIO, WS2_SUM, "stereo"},
                                {"pull", WS2_GATE, WS2_FIRST, nullptr}, {"clock", WS2_TRIGGER, WS2_FIRST, nullptr}};
constexpr PortExpect kOut[OUT] = {{"left", WS2_AUDIO, WS2_POLY, "stereo"}, {"right", WS2_AUDIO, WS2_POLY, "stereo"},
                                  {"pulled", WS2_GATE, WS2_POLY, nullptr}, {"speed", WS2_CV_BI, WS2_POLY, nullptr}};
constexpr ParamExpect kParams[PARAMS] = {
    {"often", 0, 60, 8, WS2_EXP, 0},       {"pull", .03f, 4, .5f, WS2_LOG, 0},   {"motion", 0, 1, .5f, WS2_LINEAR, 0},
    {"weight", 0, 1, .4f, WS2_LINEAR, 0},  {"catch_up", 0, 1, .5f, WS2_LINEAR, 0}, {"tuning", 0, 2, 0, WS2_LINEAR, 1},
    {"snag", 0, 1, .15f, WS2_LINEAR, 0},   {"vary", 0, 1, .5f, WS2_LINEAR, 0},   {"react", -1, 1, .5f, WS2_LINEAR, 0},
    {"hold", 0, 1, 0, WS2_LINEAR, 1},      {"drive", 0, 24, 4, WS2_LINEAR, 0},   {"age", 0, 1, .25f, WS2_LINEAR, 0},
    {"wear", 0, 1, .2f, WS2_LINEAR, 0},    {"wow", 0, 1, .3f, WS2_LINEAR, 0},    {"flutter", 0, 1, .2f, WS2_LINEAR, 0},
    {"time", .04f, 4, .6f, WS2_LOG, 0},    {"repeats", 0, 1.1f, .4f, WS2_LINEAR, 0}, {"smear", 0, 1, .4f, WS2_LINEAR, 0},
    {"echo", 0, 1, .3f, WS2_LINEAR, 0},    {"spread", 0, 1, .5f, WS2_LINEAR, 0}, {"output", -24, 12, 0, WS2_LINEAR, 0},
    {"mix", 0, 1, 1, WS2_LINEAR, 0}};

void same_pair(const char *a, const char *b) {
    REQUIRE((a == nullptr) == (b == nullptr));
    if (a) REQUIRE(std::strcmp(a, b) == 0);
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(std::strcmp(d->id, "essentials.tape") == 0 && std::strcmp(d->name, "Tape") == 0 && d->version == 1);
    REQUIRE(d->input_count == IN && d->output_count == OUT && d->param_count == PARAMS && d->readout_count == 5);
    for (uint32_t i = 0; i < IN; ++i) {
        REQUIRE(std::strcmp(d->inputs[i].id, kIn[i].id) == 0 && d->inputs[i].hint == kIn[i].hint && d->inputs[i].poly == kIn[i].poly);
        same_pair(d->inputs[i].stereo_pair, kIn[i].pair);
    }
    for (uint32_t i = 0; i < OUT; ++i) {
        REQUIRE(std::strcmp(d->outputs[i].id, kOut[i].id) == 0 && d->outputs[i].hint == kOut[i].hint && d->outputs[i].poly == kOut[i].poly);
        same_pair(d->outputs[i].stereo_pair, kOut[i].pair);
    }
    for (uint32_t i = 0; i < PARAMS; ++i) {
        const auto &p = d->params[i];
        const uint32_t flags = WS2_MODULATABLE | WS2_AUTOMATABLE | (kParams[i].step > 0 ? uint32_t(WS2_STEPPED) : 0u);
        REQUIRE(std::strcmp(p.id, kParams[i].id) == 0 && p.legacy_index == i && p.flags == flags);
        REQUIRE(p.minimum == kParams[i].minimum && p.maximum == kParams[i].maximum && p.initial == kParams[i].initial);
        REQUIRE(p.taper == kParams[i].taper && p.step == kParams[i].step);
    }
}

// Host arena sized by what the module asks for.
struct Arena { std::unique_ptr<unsigned char[]> bytes; size_t size = 0, used = 0; };
void *WS2_CALL arena_alloc(void *ctx, size_t bytes, size_t alignment, uint32_t) {
    auto &a = *static_cast<Arena *>(ctx);
    const uintptr_t base = reinterpret_cast<uintptr_t>(a.bytes.get());
    const size_t at = ((base + a.used + alignment - 1) & ~(uintptr_t(alignment) - 1)) - base;
    if (at + bytes > a.size) return nullptr;
    a.used = at + bytes;
    return a.bytes.get() + at;
}

struct Rig {
    Arena arena;
    ws2_host host{};
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    float input[IN][kBlock]{}, output[OUT][kBlock]{}, values[PARAMS]{}, readouts[5]{};
    const float *input_rows[IN]{}, *param_rows[PARAMS]{};
    float *output_rows[OUT]{};
    ws2_signal inputs[IN]{}, params[PARAMS]{};
    ws2_signal_out outputs[OUT]{};
    ws2_process ctx{};
    double rate;

    explicit Rig(double sr = 48000., uint64_t seed = 123) : rate(sr) {
        const ws2_config cfg{sizeof(cfg), sr, kBlock, 1, seed, nullptr, 0};
        ws2_memory m{};
        m.struct_size = sizeof(m);
        REQUIRE(d->memory_requirements(&cfg, &m) == WS2_OK);
        arena.size = m.fast_bytes + m.large_bytes + 64; // exactly what it declares, plus alignment
        arena.bytes = std::make_unique<unsigned char[]>(arena.size);
        host = {sizeof(host), &arena, arena_alloc};
        state = d->create(&host);
        REQUIRE(state && d->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < IN; ++p) {
            input_rows[p] = input[p];
            inputs[p] = {sizeof(ws2_signal), &input_rows[p], 1, 0};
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
        connect(IN_LEFT);
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = sr;
        ctx.channels = 1;
        ctx.input_count = IN;
        ctx.output_count = OUT;
        ctx.param_count = PARAMS;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
        ctx.readout_count = 5;
        ctx.readouts = readouts;
    }
    Rig(const Rig &) = delete;
    ~Rig() { d->destroy(state); }
    static constexpr uint32_t IN_LEFT = Mod::IN_LEFT;
    void connect(uint32_t port) { inputs[port].flags = WS2_CONNECTED; }
    // The transport alone: no automatic pulls, no randomness, no colour.
    void plain() {
        for (int p : {P_OFTEN, P_SNAG, P_VARY, P_REACT, P_DRIVE, P_AGE, P_WEAR, P_WOW, P_FLUTTER, P_REPEATS, P_SMEAR, P_ECHO, P_SPREAD})
            values[p] = 0.f;
    }
    void run(uint32_t frames) {
        ctx.frames = frames;
        int code = WS2_INVALID;
        {
            allocation_watch::Scope no_alloc;
            code = d->process(state, &ctx);
            REQUIRE(no_alloc.allocations() == 0);
        }
        REQUIRE(code == WS2_OK);
        ctx.frame_position += frames;
    }
    uint32_t at(double seconds) const { return uint32_t(seconds * rate); }
};

// gen(port, frame) -> input; sink(frame, rig, i) sees frame i of the block just run.
template <class Gen, class Sink> void stream(Rig &r, uint32_t total, Gen gen, Sink sink, uint32_t block = kBlock) {
    for (uint32_t n0 = 0; n0 < total; n0 += block) {
        const uint32_t frames = std::min(block, total - n0);
        for (uint32_t i = 0; i < frames; ++i)
            for (uint32_t p = 0; p < IN; ++p) r.input[p][i] = gen(p, n0 + i);
        r.run(frames);
        for (uint32_t i = 0; i < frames; ++i) sink(n0 + i, r, i);
    }
}
double tone(double rate, double amp, double hz, uint32_t n) { return amp * std::sin(2 * 3.14159265358979 * hz * double(n) / rate); }
double db(double v) { return 20 * std::log10(v + 1e-12); }

void test_unity() {
    for (double rate : kRates) {
        Rig r(rate);
        r.plain();
        double in2 = 0, out2 = 0;
        stream(r, r.at(1.), [&](uint32_t p, uint32_t n) { return p == 0 ? float(tone(rate, .2, 500, n)) : 0.f; },
               [&](uint32_t n, Rig &q, uint32_t i) {
                   if (n < r.at(.5)) return;
                   in2 += std::pow(tone(rate, .2, 500, n), 2);
                   out2 += q.output[0][i] * q.output[0][i];
                   REQUIRE(q.output[2][i] == 0.f && q.output[3][i] == 0.f); // not pulled, normal speed
                   REQUIRE(q.output[0][i] == q.output[1][i]);               // an unpatched right reads left
               });
        REQUIRE(std::fabs(.5 * db(out2 / in2)) < .15);
        // Mix 0 is the dry input, exactly.
        Rig dry(rate);
        dry.values[P_MIX] = 0.f;
        stream(dry, 2000, [&](uint32_t p, uint32_t n) { return p == 0 ? float(tone(rate, .5, 300, n)) : 0.f; },
               [](uint32_t, Rig &q, uint32_t i) { REQUIRE(q.output[0][i] == q.input[0][i]); });
    }
}

struct Trip { double deepest = 0, slowest = 9, fastest = -9, back = 0; int starts = 0; double end = 0; };
// One pull by gate at 0.25 s; the lag is the integral of (1 - speed), computed here from the Speed output.
Trip pull(Rig &r, double gate_seconds, double total) {
    Trip t;
    double lag = 0;
    bool was = false;
    r.connect(Mod::IN_PULL);
    stream(r, r.at(total), [&](uint32_t p, uint32_t n) {
               if (p == 0) return float(tone(r.rate, .2, 400, n));
               return p == 2 && n >= r.at(.25) && n < r.at(.25 + gate_seconds) ? 1.f : 0.f;
           },
           [&](uint32_t n, Rig &q, uint32_t i) {
               const double s = 1 + q.output[3][i];
               lag += (1 - s) / r.rate;
               t.deepest = std::max(t.deepest, lag);
               t.slowest = std::min(t.slowest, s);
               t.fastest = std::max(t.fastest, s);
               const bool on = q.output[2][i] > .5f;
               if (on && !was) ++t.starts;
               was = on;
               if (on) t.back = double(n) / r.rate;
           });
    t.end = lag;
    return t;
}

void test_pulls_land_and_return() {
    for (double rate : kRates)
        for (float distance : {.3f, 1.2f})
            for (float motion : {.2f, .5f}) { // drags and stops: the Speed output is not clipped there
                Rig r(rate);
                r.plain();
                r.values[P_PULL] = distance;
                r.values[P_MOTION] = motion;
                r.values[P_WEIGHT] = .2f;
                r.values[P_CATCH] = 1.f;
                const Trip t = pull(r, .01, 9.);
                REQUIRE(t.starts == 1);
                REQUIRE(std::fabs(t.deepest - distance) < .08 * distance + .02);
                REQUIRE(std::fabs(t.slowest - .82 * (1 - 2 * motion)) < .06);
                REQUIRE(t.fastest > 1.5 * distance && t.fastest < 2.001);
                REQUIRE(t.back < 8.5 && std::fabs(t.end) < .004);
            }
}

void test_rewind_and_tuning() {
    // A rewind plays the past backwards: ramp in, falling ramp out. Uses the readout for the true speed.
    for (int tuning = 0; tuning < 3; ++tuning) {
        Rig r;
        r.plain();
        r.values[P_PULL] = 2.f;
        r.values[P_MOTION] = .8f;
        r.values[P_WEIGHT] = 0.f;
        r.values[P_CATCH] = 1.f;
        r.values[P_TUNING] = float(tuning);
        r.connect(Mod::IN_PULL);
        double lo = 9, hi = -9;
        uint32_t at_top = 0;
        stream(r, r.at(6.), [&](uint32_t p, uint32_t n) { return p == 0 ? float(tone(r.rate, .2, 400, n)) : p == 2 && n == r.at(1.) ? 1.f : 0.f; },
               [&](uint32_t, Rig &q, uint32_t i) {
                   if (i) return;
                   const double s = q.readouts[1];
                   lo = std::min(lo, s);
                   hi = std::max(hi, s);
                   if (std::fabs(s - (tuning == 2 ? 1.5 : 2.)) < .003) ++at_top;
               });
        REQUIRE(std::fabs(lo - (tuning ? -1. : -1.5)) < .01);
        REQUIRE(std::fabs(hi - (tuning == 2 ? 1.5 : 2.)) < .01);
        if (tuning) REQUIRE(at_top > 100); // it holds the interval instead of sliding off it
    }
}

void test_hold() {
    // A held gate keeps the tape back at most 8 s, and it returns once let go. Hold does the same by hand.
    for (int by_param = 0; by_param < 2; ++by_param) {
        Rig r;
        r.plain();
        r.values[P_PULL] = .1f;
        r.values[P_MOTION] = .5f;
        r.values[P_WEIGHT] = 0.f;
        r.values[P_CATCH] = 1.f;
        r.connect(Mod::IN_PULL);
        float deepest = 0, end = 9;
        const uint32_t on = r.at(.5), off = r.at(10.5);
        stream(r, r.at(22.), [&](uint32_t p, uint32_t n) {
                   if (p == 0 && by_param) r.values[P_HOLD] = n >= on && n < off ? 1.f : 0.f;
                   return p == 2 && !by_param && n >= on && n < off ? 1.f : p == 0 ? float(tone(r.rate, .2, 400, n)) : 0.f;
               },
               [&](uint32_t n, Rig &q, uint32_t) {
                   deepest = std::max(deepest, q.readouts[0]);
                   if (n < off && n > r.at(9.5)) REQUIRE(q.readouts[0] > 7.9f);
                   end = q.readouts[0];
               });
        REQUIRE(deepest < 8.1f && end < .01f);
    }
}

void test_when() {
    const auto count = [](float often, float vary, double seconds, bool sound) {
        Rig r;
        r.plain();
        r.values[P_OFTEN] = often;
        r.values[P_VARY] = vary;
        r.values[P_PULL] = .03f;
        r.values[P_MOTION] = .5f;
        r.values[P_WEIGHT] = 0.f;
        r.values[P_CATCH] = 1.f;
        bool was = false;
        int n = 0;
        stream(r, r.at(seconds), [&](uint32_t p, uint32_t k) { return p == 0 && sound ? float(tone(r.rate, .2, 400, k)) : 0.f; },
               [&](uint32_t, Rig &q, uint32_t i) {
                   const bool on = q.output[2][i] > .5f;
                   if (on && !was) ++n;
                   was = on;
               });
        return n;
    };
    REQUIRE(count(0.f, .5f, 20., true) == 0);
    REQUIRE(count(60.f, .5f, 20., false) == 0); // nothing to pull on a silent tape
    const int steady = count(30.f, 0.f, 20., true), loose = count(60.f, 1.f, 60., true);
    REQUIRE(steady >= 9 && steady <= 10); // every 2 s
    REQUIRE(loose > 35 && loose < 75);

    // With a clock patched, automatic pulls start on its edges.
    Rig c;
    c.plain();
    c.values[P_OFTEN] = 60.f;
    c.values[P_PULL] = .05f;
    c.values[P_CATCH] = 1.f;
    c.connect(Mod::IN_CLOCK);
    const uint32_t period = c.at(.5);
    bool was = false;
    int hits = 0;
    stream(c, c.at(20.), [&](uint32_t p, uint32_t n) { return p == 0 ? float(tone(c.rate, .2, 400, n)) : p == 3 && n % period < 50 ? 1.f : 0.f; },
           [&](uint32_t n, Rig &q, uint32_t i) {
               const bool on = q.output[2][i] > .5f;
               if (on && !was) { REQUIRE(n % period <= uint32_t(kTick)); ++hits; }
               was = on;
           });
    REQUIRE(hits >= 8);

    // React +1 waits for a note; React -1 waits for the phrase to fall away.
    for (float react : {1.f, -1.f}) {
        Rig r;
        r.plain();
        r.values[P_REACT] = react;
        r.values[P_OFTEN] = 60.f;
        r.values[P_PULL] = .05f;
        r.values[P_CATCH] = 1.f;
        const uint32_t phrase = r.at(4.), note = r.at(2.);
        bool before = false;
        int good = 0, all = 0;
        stream(r, r.at(40.), [&](uint32_t p, uint32_t n) { return p == 0 && n % phrase < note ? float(tone(r.rate, .3, 400, n)) : 0.f; },
               [&](uint32_t n, Rig &q, uint32_t i) {
                   const bool on = q.output[2][i] > .5f;
                   if (on && !before) {
                       const double into = double(n % phrase) / r.rate;
                       ++all;
                       if (react > 0 ? into < .05 : into > 2. && into < 2.6) ++good;
                   }
                   before = on;
               });
        REQUIRE(all >= 5 && good >= all - 2);
    }
}

void test_echo_and_loop() {
    for (double rate : kRates)
        for (float smear : {0.f, .5f}) {
            Rig r(rate);
            r.plain();
            r.values[P_ECHO] = 1.f;
            r.values[P_TIME] = .5f;
            r.values[P_SMEAR] = smear;
            r.values[P_REPEATS] = 1.f;
            r.values[P_DRIVE] = 6.f;
            // Energy and centre of each half second after a short burst.
            double e[17]{}, m[17]{};
            const uint32_t burst = r.at(.05);
            stream(r, r.at(8.), [&](uint32_t p, uint32_t n) { return p == 0 && n < burst ? float(tone(rate, .1, 600, n)) : 0.f; },
                   [&](uint32_t n, Rig &q, uint32_t i) {
                       const double t = double(n) / rate + .2, v = double(q.output[0][i]) * q.output[0][i] + double(q.output[1][i]) * q.output[1][i];
                       const int k = int(t / .5);
                       e[k] += v;
                       m[k] += v * (t - .2);
                   });
            REQUIRE(std::fabs(m[1] / e[1] - m[0] / e[0] - .5) < (smear > 0 ? .06 : .003)); // the smear keeps the time
            REQUIRE(std::fabs(10 * std::log10(e[14] / e[2])) < 6.);                        // 12 passes: neither dies nor grows
        }
    // Past 1 it sings, and stays bounded.
    Rig r;
    r.values[P_REPEATS] = 1.1f;
    r.values[P_ECHO] = 1.f;
    r.values[P_DRIVE] = 24.f;
    r.values[P_TIME] = .1f;
    float top = 0;
    stream(r, r.at(30.), [&](uint32_t p, uint32_t n) { return p == 0 && n < r.at(1.) ? float(tone(r.rate, .9, 200, n)) : 0.f; },
           [&](uint32_t, Rig &q, uint32_t i) { top = std::max(top, std::max(std::fabs(q.output[0][i]), std::fabs(q.output[1][i]))); });
    REQUIRE(top < 4.f);
}

void test_wear() {
    // More wear: quieter on average and uneven. No wear: steady.
    double spread[2]{}, mean[2]{};
    for (int w = 0; w < 2; ++w) {
        Rig r;
        r.plain();
        r.values[P_WEAR] = float(w);
        double e = 0, lo = 1e9, hi = 0, sum = 0;
        int k = 0;
        stream(r, r.at(12.), [&](uint32_t p, uint32_t n) { return p == 0 ? float(tone(r.rate, .2, 1000, n)) : 0.f; },
               [&](uint32_t n, Rig &q, uint32_t i) {
                   e += q.output[0][i] * q.output[0][i];
                   if ((n + 1) % 2400 == 0) {
                       if (n > 4800) { lo = std::min(lo, e); hi = std::max(hi, e); sum += e; ++k; }
                       e = 0;
                   }
               });
        spread[w] = 10 * std::log10(hi / lo);
        mean[w] = sum / k;
    }
    REQUIRE(spread[0] < .05 && spread[1] > 6. && mean[1] < mean[0]);
}

constexpr uint32_t kWatch = 60000;
void render(Rig &r, float *dst, uint32_t block) {
    uint32_t seed = 7;
    for (uint32_t p = 0; p < IN; ++p) r.connect(p);
    r.values[P_OFTEN] = 60.f;
    r.values[P_SNAG] = .5f;
    r.values[P_WEAR] = .6f;
    stream(r, kWatch, [&](uint32_t p, uint32_t n) {
               if (p < 2) { seed = seed * 1664525u + 1013904223u; return .3f * (float(seed >> 8) / 8388608.f - 1.f); }
               return p == 2 ? (n == 20001 ? 1.f : 0.f) : (n % 9000 < 9 ? 1.f : 0.f);
           },
           [&](uint32_t n, Rig &q, uint32_t i) { for (uint32_t p = 0; p < OUT; ++p) dst[OUT * n + p] = q.output[p][i]; }, block);
}
struct Bytes { unsigned char data[16]; uint32_t size = 0, pos = 0; };
int WS2_CALL sink(void *ctx, const void *p, uint32_t n) {
    auto &b = *static_cast<Bytes *>(ctx);
    if (b.size + n > sizeof(b.data)) return WS2_CAPACITY;
    std::memcpy(b.data + b.size, p, n);
    b.size += n;
    return WS2_OK;
}
int WS2_CALL source(void *ctx, void *p, uint32_t n) {
    auto &b = *static_cast<Bytes *>(ctx);
    if (b.pos + n > b.size) return WS2_INVALID;
    std::memcpy(p, b.data + b.pos, n);
    b.pos += n;
    return WS2_OK;
}

void test_blocks_reset_state() {
    auto a = std::make_unique<float[]>(kWatch * OUT), b = std::make_unique<float[]>(kWatch * OUT);
    const size_t bytes = kWatch * OUT * sizeof(float);
    for (double rate : {48000., 96000.}) {
        Rig first(rate);
        render(first, a.get(), kBlock);
        for (uint32_t block : {1u, 7u, 100u}) {
            Rig other(rate);
            render(other, b.get(), block);
            REQUIRE(std::memcmp(a.get(), b.get(), bytes) == 0);
        }
        first.d->reset(first.state);
        render(first, b.get(), kBlock);
        REQUIRE(std::memcmp(a.get(), b.get(), bytes) == 0);
        // Loading state gives blank tape; unknown versions and short data are refused.
        Bytes saved;
        const ws2_writer w{sizeof(w), &saved, sink};
        REQUIRE(first.d->save_state(first.state, &w) == WS2_OK && saved.size == 4);
        ws2_reader rd{sizeof(rd), &saved, source, saved.size};
        REQUIRE(first.d->load_state(first.state, &rd) == WS2_OK);
        render(first, b.get(), kBlock);
        REQUIRE(std::memcmp(a.get(), b.get(), bytes) == 0);
        REQUIRE(first.d->load_state(first.state, &rd) == WS2_INVALID);
        saved.data[0] = 9;
        saved.pos = 0;
        REQUIRE(first.d->load_state(first.state, &rd) == WS2_UNSUPPORTED);
        Rig sibling(rate, 124); // another instance in the patch wanders on its own
        render(sibling, b.get(), kBlock);
        REQUIRE(std::memcmp(a.get(), b.get(), bytes) != 0);
    }
}

void test_extremes() {
    for (double rate : kRates) {
        const float nan = std::nanf(""), inf = INFINITY;
        const float bad[] = {nan, inf, -inf, 1e30f, -1e38f, 1e-40f, 0.f};
        uint32_t seed = 5;
        Rig r(rate);
        for (uint32_t p = 0; p < IN; ++p) r.connect(p);
        const auto noisy = [&](uint32_t p, uint32_t n) {
            seed = seed * 1664525u + 1013904223u;
            return n % 11 == p ? bad[(seed >> 16) % 7] : float(seed >> 8) / 8388608.f - 1.f;
        };
        const auto finite = [](uint32_t, Rig &q, uint32_t i) {
            for (uint32_t p = 0; p < OUT; ++p) REQUIRE(std::isfinite(q.output[p][i]) && std::fabs(q.output[p][i]) < 400.f);
        };
        for (int k = 0; k < 300; ++k) { // random corners
            for (uint32_t p = 0; p < PARAMS; ++p) {
                seed = seed * 1664525u + 1013904223u;
                r.values[p] = seed >> 31 ? Mod::params[p].maximum : Mod::params[p].minimum;
            }
            stream(r, 1500, noisy, finite);
        }
        for (float v : {nan, inf, -inf, 1e9f, -1e9f}) {
            for (float &x : r.values) x = v;
            stream(r, 3000, noisy, finite);
        }
        Rig quiet(rate); // blank tape is silent
        stream(quiet, 5000, [](uint32_t, uint32_t) { return 0.f; },
               [](uint32_t, Rig &q, uint32_t i) { REQUIRE(q.output[0][i] == 0.f && q.output[1][i] == 0.f); });
    }
}
} // namespace

int main() {
    test_descriptor();
    test_unity();
    test_pulls_land_and_return();
    test_rewind_and_tuning();
    test_hold();
    test_when();
    test_echo_and_loop();
    test_wear();
    test_blocks_reset_state();
    test_extremes();
    std::puts("Tape: descriptor, unity, pulls, rewind and tuning, hold, timing, echo loop, wear, blocks, reset, state, extremes, "
              "no allocations PASS");
}

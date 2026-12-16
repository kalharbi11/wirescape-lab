// SPDX-License-Identifier: GPL-3.0-only
// Lush Reverb tests: descriptor, values computed by the upstream reverb, dry path, block-size independence under
// modulation, freeze, endless decay, silence, reset, hostile input, no allocation.
// The full comparison with upstream is offline: app/local/lush-reverb/build_oracle.sh.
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
using Mod = lush_reverb::LushReverb;
using namespace lush_reverb;
constexpr uint32_t kBlock = 512;
constexpr uint32_t kMods = WS2_MODULATABLE | WS2_AUTOMATABLE;
struct Expect { const char *id; float minimum, maximum, initial; uint32_t taper; float step; uint32_t flags; };
constexpr Expect kExpect[COUNT] = {
    {"space", 0.f, 5.f, 0.f, WS2_LINEAR, 1.f, WS2_STEPPED | WS2_AUTOMATABLE},
    {"size", 20.f, 1000.f, 96.f, WS2_LOG, 0.f, kMods},
    {"decay", .1f, 300.f, 4.8f, WS2_LOG, 0.f, kMods},
    {"smear", -1.f, 1.f, 0.f, WS2_LINEAR, 0.f, kMods},
    {"bloom", 0.f, 1.f, 0.f, WS2_LINEAR, 0.f, kMods},
    {"motion", 0.f, 4.f, 1.f, WS2_LINEAR, 0.f, kMods},
    {"rate", .1f, 4.f, 1.f, WS2_LOG, 0.f, kMods},
    {"predelay", 0.f, 1000.f, 0.f, WS2_LINEAR, 0.f, kMods},
    {"low_cut", 20.f, 1000.f, 340.f, WS2_LOG, 0.f, kMods},
    {"high_cut", 400.f, 20000.f, 20000.f, WS2_LOG, 0.f, kMods},
    {"low_damp", -20.f, 0.f, 0.f, WS2_LINEAR, 0.f, kMods},
    {"high_damp", -20.f, 0.f, -4.6f, WS2_LINEAR, 0.f, kMods},
    {"damp_freq", 400.f, 20000.f, 4500.f, WS2_LOG, 0.f, kMods},
    {"width", 0.f, 2.f, 1.f, WS2_LINEAR, 0.f, kMods},
    {"freeze", 0.f, 1.f, 0.f, WS2_LINEAR, 1.f, WS2_STEPPED | kMods},
    {"level", -24.f, 12.f, 0.f, WS2_LINEAR, 0.f, kMods},
    {"mix", 0.f, 1.f, .35f, WS2_LINEAR, 0.f, kMods}};

struct Heap { // the module asks for megabytes; filled with garbage to catch reads of memory it never wrote
    unsigned char *base = nullptr;
    size_t size = 0, used = 0;
    explicit Heap(size_t n) : base(static_cast<unsigned char *>(std::malloc(n))), size(n) {
        REQUIRE(base);
        std::memset(base, 0x7f, n);
    }
    ~Heap() { std::free(base); }
};
void *WS2_CALL take(void *ctx, size_t bytes, size_t alignment, uint32_t) {
    auto &h = *static_cast<Heap *>(ctx);
    const uintptr_t at = (reinterpret_cast<uintptr_t>(h.base) + h.used + alignment - 1) & ~uintptr_t(alignment - 1);
    const size_t end = size_t(at - reinterpret_cast<uintptr_t>(h.base)) + bytes;
    if (end > h.size) return nullptr;
    h.used = end;
    return reinterpret_cast<void *>(at);
}

struct Rig {
    double rate;
    Heap heap;
    ws2_host host{sizeof(host), &heap, take};
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    float in[2][kBlock]{}, out[2][kBlock]{}, rows[COUNT][kBlock]{};
    const float *in_rows[2]{in[0], in[1]}, *param_rows[COUNT]{};
    float *out_rows[2]{out[0], out[1]};
    ws2_signal inputs[2]{}, params[COUNT]{};
    ws2_signal_out outputs[2]{};
    ws2_process ctx{};
    explicit Rig(double sr = 48000.) : rate(sr), heap(lush::Kernel::floats(sr) * sizeof(float) + (1 << 20)) {
        const ws2_config cfg{sizeof(cfg), sr, kBlock, 1, 123, nullptr, 0};
        state = d->create(&host);
        REQUIRE(state && d->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < 2; ++p) {
            inputs[p] = {sizeof(ws2_signal), &in_rows[p], 1, WS2_CONNECTED};
            outputs[p] = {sizeof(ws2_signal_out), &out_rows[p], 1, 0, 1};
        }
        for (uint32_t p = 0; p < COUNT; ++p) {
            rows[p][0] = Mod::params[p].initial;
            param_rows[p] = rows[p];
            params[p] = {sizeof(ws2_signal), &param_rows[p], 1, WS2_CONSTANT};
        }
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = sr;
        ctx.channels = 1;
        ctx.input_count = ctx.output_count = 2;
        ctx.param_count = COUNT;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
    }
    ~Rig() { d->destroy(state); }
    float &operator[](Param p) { return rows[p][0]; }
    void run(uint32_t frames) {
        ctx.frames = frames;
        int code = WS2_INVALID;
        {
            allocation_watch::Scope watch;
            code = d->process(state, &ctx);
            REQUIRE(watch.allocations() == 0);
        }
        REQUIRE(code == WS2_OK);
        REQUIRE(outputs[0].channels == 1 && outputs[1].channels == 1);
        ctx.frame_position += frames;
    }
    // Runs `seconds`, feeding input(channel, frame); returns the mean square of both outputs, checks the bound.
    template <class F> double play(double seconds, F input, double limit = 1e9) {
        const uint32_t total = uint32_t(seconds * rate);
        double sum = 0;
        for (uint32_t at = 0; at < total; at += kBlock) {
            const uint32_t n = std::min(kBlock, total - at);
            for (uint32_t i = 0; i < n; ++i)
                for (uint32_t c = 0; c < 2; ++c) in[c][i] = input(c, at + i);
            run(n);
            for (uint32_t i = 0; i < n; ++i)
                for (uint32_t c = 0; c < 2; ++c) {
                    REQUIRE(std::isfinite(out[c][i]) && std::fabs(out[c][i]) <= limit);
                    sum += double(out[c][i]) * out[c][i];
                }
        }
        return sum / (2. * total);
    }
};
struct Noise {
    uint32_t seed = 77;
    float level = .5f;
    float operator()(uint32_t, uint32_t) {
        seed = seed * 1664525u + 1013904223u;
        return level * (float(seed >> 8) / 8388608.f - 1.f);
    }
};
float nothing(uint32_t, uint32_t) { return 0.f; }
double db(double power_ratio) { return 10 * std::log10(power_ratio + 1e-30); }

void dark_plate(Rig &r) { // presets.json, "Dark Plate"
    r[SIZE] = 96.07970695517862f;
    r[DECAY] = 4.798645331313447f;
    r[LOW_CUT] = 339.9423401711934f;
    r[HIGH_DAMP] = -4.639999866485596f;
    r[DAMP_FREQ] = 4517.836431243559f;
    r[MIX] = 1.f;
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(!std::strcmp(d->id, "essentials.lush_reverb") && !std::strcmp(d->name, "Lush Reverb") && d->version == 1);
    REQUIRE(d->input_count == 2 && d->output_count == 2 && d->param_count == COUNT);
    for (uint32_t c = 0; c < 2; ++c) {
        const char *id = c ? "right" : "left";
        REQUIRE(!std::strcmp(d->inputs[c].id, id) && !std::strcmp(d->outputs[c].id, id));
        REQUIRE(!std::strcmp(d->inputs[c].stereo_pair, "stereo") && !std::strcmp(d->outputs[c].stereo_pair, "stereo"));
    }
    for (uint32_t i = 0; i < COUNT; ++i) {
        const auto &p = d->params[i];
        const Expect &e = kExpect[i];
        REQUIRE(!std::strcmp(p.id, e.id) && p.legacy_index == i && p.minimum == e.minimum && p.maximum == e.maximum);
        REQUIRE(p.initial == e.initial && p.taper == e.taper && p.step == e.step && p.flags == e.flags);
    }
}

// Peaks of the upstream reverb's answer to one unit sample on both inputs: Dark Plate, wet only, 48 kHz, taken from
// the pinned commit by the offline oracle. Upstream's late gain of -10.16 dB is included.
struct Golden { uint32_t frame, channel; float value; };
constexpr Golden kGolden[] = {
    {5835, 0, -0.00164106814f}, {5982, 1, -0.00206688745f}, {8848, 0, 0.0015134475f}, {11997, 1, -0.00131543551f},
    {17958, 0, -0.00107309304f}, {21230, 1, 0.000950147863f}, {28704, 0, -0.00092968822f}, {31249, 1, -0.000829232507f},
    {39740, 0, -0.000733214663f}, {35789, 1, 0.000677208416f}, {44330, 0, 0.000520501169f}, {41399, 1, -0.000579418265f},
    {52162, 0, -0.000528201519f}, {51045, 1, -0.000555099337f}, {59436, 0, -0.000505394128f}, {59964, 1, -0.000435305381f},
    {66940, 0, -0.000447935512f}, {68406, 1, 0.000399835262f}, {74257, 0, -0.00035639081f}, {80717, 1, -0.000328799098f},
    {82561, 0, -0.000315753918f}, {82563, 1, -0.000285828748f}, {91141, 0, -0.000239711226f}, {91899, 1, -0.000274161546f}};
void test_matches_upstream() {
    Rig r;
    dark_plate(r);
    const float late = std::pow(10.f, float(-30 + 0.6613999605178833 * 30) / 20.f);
    uint32_t checked = 0;
    for (uint32_t at = 0; at < 6 * 16384; at += kBlock) {
        r.in[0][0] = r.in[1][0] = at == 0 ? 1.f : 0.f;
        r.run(kBlock);
        for (const Golden &g : kGolden)
            if (g.frame >= at && g.frame < at + kBlock) {
                REQUIRE(std::fabs(late * r.out[g.channel][g.frame - at] - g.value) < 1e-6f);
                ++checked;
            }
    }
    REQUIRE(checked == sizeof(kGolden) / sizeof(kGolden[0]));
}

void test_dry_path() {
    Rig r;
    r[MIX] = 0.f;
    Noise noise;
    for (int k = 0; k < 20; ++k) {
        for (uint32_t i = 0; i < kBlock; ++i)
            for (uint32_t c = 0; c < 2; ++c) r.in[c][i] = noise(c, i);
        r.run(kBlock);
        for (uint32_t c = 0; c < 2; ++c) REQUIRE(!std::memcmp(r.in[c], r.out[c], sizeof(r.in[c])));
    }
    // An unpatched right input follows the left one.
    Rig mono, both;
    mono.inputs[1] = {sizeof(ws2_signal), &mono.in_rows[1], 1, WS2_CONSTANT};
    for (int k = 0; k < 40; ++k) {
        for (uint32_t i = 0; i < kBlock; ++i) mono.in[0][i] = both.in[0][i] = both.in[1][i] = noise(0, i);
        mono.run(kBlock);
        both.run(kBlock);
        for (uint32_t c = 0; c < 2; ++c) REQUIRE(!std::memcmp(mono.out[c], both.out[c], sizeof(mono.out[c])));
    }
}

void test_block_size_independence() {
    constexpr uint32_t total = 48000 * 2;
    const auto a = std::make_unique<float[]>(total * 2), b = std::make_unique<float[]>(total * 2);
    const auto render = [&](float *to, uint32_t block) {
        Rig r;
        Noise noise;
        r[SPACE] = 1.f;
        r[MIX] = .7f;
        const Param moving[] = {SIZE, SMEAR, BLOOM, DECAY, PREDELAY, LOW_CUT, HIGH_DAMP, WIDTH, FREEZE};
        for (Param p : moving) r.params[p].flags = 0;
        for (uint32_t at = 0; at < total; at += block) {
            const uint32_t n = std::min(block, total - at);
            for (uint32_t i = 0; i < n; ++i) {
                const float t = float(at + i) / 48000.f, s = std::sin(5.f * t);
                r.rows[SIZE][i] = 300.f + 200.f * s;
                r.rows[SMEAR][i] = s;
                r.rows[BLOOM][i] = .5f + .5f * s;
                r.rows[DECAY][i] = 5.f + 4.f * s;
                r.rows[PREDELAY][i] = 100.f + 100.f * s;
                r.rows[LOW_CUT][i] = 300.f + 280.f * s;
                r.rows[HIGH_DAMP][i] = -5.f + 5.f * s;
                r.rows[WIDTH][i] = 1.f + s;
                r.rows[FREEZE][i] = t > 1.2f && t < 1.5f ? 1.f : 0.f;
                r.in[0][i] = noise(0, i);
                r.in[1][i] = noise(1, i);
            }
            r.run(n);
            for (uint32_t i = 0; i < n; ++i)
                for (uint32_t c = 0; c < 2; ++c) to[2 * (at + i) + c] = r.out[c][i];
        }
    };
    render(a.get(), 512);
    for (uint32_t block : {1u, 7u, 32u, 100u}) {
        render(b.get(), block);
        REQUIRE(!std::memcmp(a.get(), b.get(), total * 2 * sizeof(float)));
    }
}

void test_freeze() {
    for (int space = 0; space < kSpaces; ++space) {
        Rig r;
        Noise noise;
        r[SPACE] = float(space);
        r[SIZE] = 200.f;
        r[MIX] = 1.f;
        r.play(2, noise);
        r[FREEZE] = 1.f;
        r.play(2, nothing);
        const double early = r.play(4, nothing);
        r[SIZE] = 600.f; // waits for the release
        r[SPACE] = float((space + 1) % kSpaces);
        r[SMEAR] = 1.f;
        r.play(20, noise); // new sound doesn't get in
        const double late = r.play(4, nothing);
        REQUIRE(std::fabs(db(late / early)) < 1.5);
        r[FREEZE] = 0.f;
        r[DECAY] = .5f;
        r.play(12, nothing);
        REQUIRE(r.play(1, nothing) < late * 1e-6);
    }
    // Freeze on an empty reverb stays silent, even if it is on from the start.
    Rig r;
    Noise noise;
    r[FREEZE] = 1.f;
    r[MIX] = 1.f;
    REQUIRE(r.play(3, noise) < 1e-9);
}

// What is played while held must not wait in the pre-delay or the bloom taps and come out after the release.
void test_freeze_keeps_new_notes_out() {
    for (Param p : {BLOOM, PREDELAY}) {
        Rig r;
        Noise noise;
        r[p] = p == BLOOM ? .8f : 1000.f;
        r[MIX] = 1.f;
        r[FREEZE] = 1.f;
        r.play(2, noise);
        r[FREEZE] = 0.f;
        REQUIRE(r.play(3, nothing) < 1e-12);
    }
}

// Motion changed while held: releasing must not jerk the moving tap. Largest second difference of a held sine.
void test_freeze_release_is_smooth() {
    const auto roughness = [](float from, float to) {
        Rig r;
        r[MIX] = 1.f;
        r[LOW_CUT] = 20.f;
        r[MOTION] = from;
        double worst = 0, a = 0, b = 0;
        uint32_t at = 0;
        const auto run = [&](double seconds, bool sound, bool watch) {
            for (const uint32_t end = at + uint32_t(seconds * r.rate); at < end;) {
                for (uint32_t i = 0; i < kBlock; ++i)
                    r.in[0][i] = r.in[1][i] = sound ? .3f * std::sin(float(std::fmod(double(at + i) * 110. / r.rate, 1.) * 6.283185307)) : 0.f;
                r.run(kBlock);
                for (uint32_t i = 0; i < kBlock; ++i) {
                    const double y = r.out[0][i];
                    if (watch) worst = std::max(worst, std::fabs(y - 2 * a + b));
                    b = a;
                    a = y;
                }
                at += kBlock;
            }
        };
        run(3, true, false);
        r[FREEZE] = 1.f;
        run(2, false, false);
        r[MOTION] = to;
        run(1, false, false);
        r[FREEZE] = 0.f;
        run(.3, false, true);
        return worst;
    };
    REQUIRE(roughness(1.f, 4.f) < .005);
    REQUIRE(roughness(4.f, 0.f) < .005);
}

// Upstream's low cut keeps a negative state through digital silence and lets it out as a step.
void test_filters_empty_in_silence() {
    for (bool high : {false, true}) {
        lush::OnePole f;
        f.set(340., 48000.f);
        for (int i = 0; i < 360 + 480; ++i) {
            const float x = -.5f * std::sin(float(i) * 6.2831853f * 100.f / 48000.f);
            high ? f.lowpass(x) : f.highpass(x);
            if (i > 480 && f.low < -.2f) break;
        }
        REQUIRE(f.low < -.1f);
        const float first = high ? f.lowpass(0.f) : 0.f;
        REQUIRE(!high || first < -.05f); // no cut to zero either
        for (int i = 0; i < 48000; ++i) high ? f.lowpass(0.f) : f.highpass(0.f);
        REQUIRE(std::fabs(f.low) <= 1e-6f);
    }
}

// Rates the app doesn't offer: the damping corner can lie above half of them.
void test_low_rates() {
    for (double rate : {8000., 22050., 32000., 40000.}) {
        Rig r(rate);
        Noise noise;
        r[DAMP_FREQ] = 20000.f;
        r[MIX] = 1.f;
        r.play(3, noise, 2.);
        r[DECAY] = .2f;
        r.play(20, nothing, 2.);
        REQUIRE(r.play(1, nothing) < 1e-12);
    }
}

void test_endless_is_bounded() {
    for (double rate : {44100., 192000.})
        for (int space = 0; space < kSpaces; ++space) {
            Rig r(rate);
            Noise noise;
            noise.level = 1.f;
            r[SPACE] = float(space);
            r[DECAY] = 300.f;
            r[HIGH_DAMP] = 0.f;
            r[LOW_CUT] = 20.f;
            r[SMEAR] = 1.f;
            r[MOTION] = 4.f;
            r[RATE] = 4.f;
            r[LEVEL] = 12.f;
            r[MIX] = 1.f;
            r.play(rate > 100000 ? 6 : 20, noise, 2.);
            const double loud = r.play(2, nothing, 2.);
            REQUIRE(loud > 1e-3);
        }
}

void test_decay_and_silence() {
    Rig r;
    Noise noise;
    r[MIX] = 1.f;
    REQUIRE(r.play(1, nothing) == 0.);
    r[DECAY] = .3f;
    r.play(1, noise);
    r.play(60, nothing);
    REQUIRE(r.play(1, nothing) < 1e-20); // it does end
    // Longer decay, longer tail.
    double last = 0;
    for (float decay : {.5f, 2.f, 8.f, 40.f}) {
        Rig q;
        Noise again;
        q[MIX] = 1.f;
        q[DECAY] = decay;
        q.play(1, again);
        q.play(2, nothing);
        const double tail = q.play(1, nothing);
        REQUIRE(tail > 1.5 * last);
        last = tail;
    }
}

void test_predelay() {
    for (double rate : {44100., 48000., 96000.}) {
        const auto first = [rate](float ms) {
            Rig r(rate);
            r[PREDELAY] = ms;
            r[MIX] = 1.f;
            r[SIZE] = 20.f;
            for (uint32_t at = 0;; at += kBlock) {
                REQUIRE(at < rate * 2);
                r.in[0][0] = r.in[1][0] = 0.f;
                r.in[0][100] = r.in[1][100] = at == 0 ? 1.f : 0.f;
                r.run(kBlock);
                for (uint32_t i = 0; i < kBlock; ++i)
                    if (std::fabs(r.out[0][i]) > 1e-4f) return double(at + i) / rate * 1000.;
            }
        };
        REQUIRE(std::fabs(first(700.f) - first(0.f) - 700.) < .2);
    }
}

void test_hostile_input() {
    Rig r;
    Noise noise;
    r[MIX] = 1.f;
    const float bad[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -1e30f, 1e-39f};
    r.play(1, [&](uint32_t, uint32_t n) { return n % 97 == 0 ? bad[(n / 97) % 4] : noise(0, n); }, 2.);
    r[DECAY] = .2f;
    r.play(30, nothing, 2.);
    REQUIRE(r.play(1, nothing) < 1e-12);
}

void test_reset() {
    Rig used, fresh;
    Noise noise;
    used.play(2, noise);
    used.d->reset(used.state);
    Noise a, b;
    for (int k = 0; k < 100; ++k) {
        for (uint32_t i = 0; i < kBlock; ++i)
            for (uint32_t c = 0; c < 2; ++c) {
                used.in[c][i] = a(c, i);
                fresh.in[c][i] = b(c, i);
            }
        used.run(kBlock);
        fresh.run(kBlock);
        for (uint32_t c = 0; c < 2; ++c) REQUIRE(!std::memcmp(used.out[c], fresh.out[c], sizeof(used.out[c])));
    }
}
} // namespace

int main() {
    test_descriptor();
    test_matches_upstream();
    test_dry_path();
    test_block_size_independence();
    test_freeze();
    test_freeze_keeps_new_notes_out();
    test_freeze_release_is_smooth();
    test_filters_empty_in_silence();
    test_low_rates();
    test_endless_is_bounded();
    test_decay_and_silence();
    test_predelay();
    test_hostile_input();
    test_reset();
    std::puts("lush_reverb tests passed");
    return 0;
}

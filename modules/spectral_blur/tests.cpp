// SPDX-License-Identifier: GPL-3.0-only
// Spectral Blur tests: descriptor, exact input at Blur 0, level over the sweep, the wash against its spectrum, Tone and
// Spread, input offset, no clicks under a square LFO, freeze by gate and knob, fade-out to constant silence, patching cases, block-size
// invariance, reset, extremes and no allocation in process; at 44.1, 48, 88.2, 96 and 192 kHz.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace {
using Mod = spectral_blur::SpectralBlur;
constexpr uint32_t kBlock = 512, IN = 3, OUT = 2, PARAMS = 7;
enum P { BLUR, TIME, SPREAD, TONE, WIDTH, FREEZE, MIX };
constexpr double kTau = 6.283185307179586;

struct Arena { // process memory is several MB, too large for the shared Pool
    std::unique_ptr<unsigned char[]> bytes;
    size_t used = 0, size = 0;
};
void *WS2_CALL arena_alloc(void *ctx, size_t bytes, size_t alignment, uint32_t) {
    auto &a = *static_cast<Arena *>(ctx);
    const size_t base = reinterpret_cast<size_t>(a.bytes.get()), at = ((base + a.used + alignment - 1) & ~(alignment - 1)) - base;
    if (at + bytes > a.size) return nullptr;
    a.used = at + bytes;
    return a.bytes.get() + at;
}

struct Rig {
    Arena arena;
    ws2_host host{sizeof(host), &arena, arena_alloc};
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    void *state = nullptr;
    struct Data { float in[IN][kBlock]{}, out[OUT][kBlock]{}, param[PARAMS][kBlock]{}; };
    std::unique_ptr<Data> data = std::make_unique<Data>();
    const float *in_rows[IN]{}, *param_rows[PARAMS]{};
    float *out_rows[OUT]{};
    ws2_signal inputs[IN]{}, params[PARAMS]{};
    ws2_signal_out outputs[OUT]{};
    ws2_process ctx{};
    double rate;
    uint64_t at = 0;
    explicit Rig(double sr) : rate(sr) {
        const ws2_config cfg{sizeof(cfg), sr, kBlock, 1, 123, nullptr, 0};
        // Exactly the declared memory, plus alignment slack: a wrong declaration fails here.
        arena.size = Mod::memory_requirements(cfg).large_bytes + sizeof(Mod) + 1024;
        arena.bytes = std::make_unique<unsigned char[]>(arena.size);
        state = d->create(&host);
        REQUIRE(state && d->prepare(state, &cfg, &host) == WS2_OK);
        for (uint32_t p = 0; p < IN; ++p) { in_rows[p] = data->in[p]; inputs[p] = {sizeof(ws2_signal), &in_rows[p], 1, WS2_CONSTANT}; }
        for (uint32_t p = 0; p < OUT; ++p) { out_rows[p] = data->out[p]; outputs[p] = {sizeof(ws2_signal_out), &out_rows[p], 1, 0, 1}; }
        for (uint32_t p = 0; p < PARAMS; ++p) {
            data->param[p][0] = Mod::params[p].initial;
            param_rows[p] = data->param[p];
            params[p] = {sizeof(ws2_signal), &param_rows[p], 1, WS2_CONSTANT};
        }
        ctx.struct_size = sizeof(ctx); ctx.sample_rate = sr; ctx.channels = 1;
        ctx.input_count = IN; ctx.output_count = OUT; ctx.param_count = PARAMS;
        ctx.inputs = inputs; ctx.outputs = outputs; ctx.params = params;
    }
    ~Rig() { d->destroy(state); }
    float &set(P p) { return data->param[p][0]; }
    void run(uint32_t frames) {
        ctx.frames = frames;
        allocation_watch::Scope no_alloc;
        REQUIRE(d->process(state, &ctx) == WS2_OK);
        REQUIRE(no_alloc.allocations() == 0);
        REQUIRE(outputs[0].channels == 1 && outputs[1].channels == 1);
        ctx.frame_position += frames;
    }
    // source(port, n) fills connected ports; sink(n, left, right) sees every output sample.
    template <class Source, class Sink> void stream(uint64_t frames, Source source, Sink &&sink, uint32_t block = kBlock) {
        for (const uint64_t end = at + frames; at < end;) {
            const uint32_t m = uint32_t(end - at < block ? end - at : block);
            for (uint32_t p = 0; p < IN; ++p)
                if (inputs[p].flags & WS2_CONNECTED)
                    for (uint32_t i = 0; i < m; ++i) data->in[p][i] = source(p, at + i);
            run(m);
            const bool l = outputs[0].flags & WS2_CONSTANT, r = outputs[1].flags & WS2_CONSTANT;
            for (uint32_t i = 0; i < m; ++i) sink(at + i, data->out[0][l ? 0 : i], data->out[1][r ? 0 : i]);
            at += m;
        }
    }
    void connect(uint32_t p) { inputs[p].flags = WS2_CONNECTED; }
    uint64_t seconds(double s) const { return uint64_t(s * rate); }
};
void ignore(uint64_t, float, float) {}
double db(double power_ratio) { return 10 * std::log10(power_ratio + 1e-30); }
struct Power { double l = 0, r = 0, n = 0; void operator()(uint64_t, float a, float b) { l += double(a) * a; r += double(b) * b; ++n; } double left() const { return l / n; } double right() const { return r / n; } };
// A small chord, different on each side.
auto chord(double rate) {
    return [rate](uint32_t p, uint64_t n) {
        const double t = double(n) / rate, f = p ? 1.5 : 1.0;
        return p > 1 ? 0.f : float(.1 * (std::sin(kTau * 220 * f * t) + std::sin(kTau * 277 * f * t) + std::sin(kTau * 660 * f * t)));
    };
}

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    REQUIRE(!std::strcmp(d->id, "fx.spectral_blur") && !std::strcmp(d->name, "Spectral Blur") && d->version == 1);
    REQUIRE(d->input_count == IN && d->output_count == OUT && d->param_count == PARAMS);
    const char *in[IN] = {"left", "right", "freeze"}, *out[OUT] = {"left", "right"};
    for (uint32_t i = 0; i < IN; ++i) REQUIRE(!std::strcmp(d->inputs[i].id, in[i]) && d->inputs[i].hint == uint32_t(i < 2 ? WS2_AUDIO : WS2_GATE));
    for (uint32_t i = 0; i < OUT; ++i) REQUIRE(!std::strcmp(d->outputs[i].id, out[i]) && !std::strcmp(d->outputs[i].stereo_pair, "stereo"));
    struct Expect { const char *id; float lo, hi, initial; } want[PARAMS] = {{"blur", 0, 1, .5f}, {"time", 1, 60, 12}, {"spread", 0, 1, .1f}, {"tone", -1, 1, -.15f}, {"width", 0, 1, .7f}, {"freeze", 0, 1, 0}, {"mix", 0, 1, 1}};
    for (uint32_t i = 0; i < PARAMS; ++i) {
        const auto &p = d->params[i];
        REQUIRE(!std::strcmp(p.id, want[i].id) && p.minimum == want[i].lo && p.maximum == want[i].hi && p.initial == want[i].initial && p.legacy_index == i);
        REQUIRE((p.flags & (WS2_MODULATABLE | WS2_AUTOMATABLE)) == (WS2_MODULATABLE | WS2_AUTOMATABLE));
        REQUIRE(bool(p.flags & WS2_STEPPED) == (i == FREEZE) && p.taper == uint32_t(i == TIME ? WS2_LOG : WS2_LINEAR));
    }
}

void test_untouched(double rate) { // Blur 0 (any Mix) and Mix 0 (any Blur) return the input, with no delay
    for (int which = 0; which < 3; ++which) {
        Rig r(rate);
        r.connect(0); r.connect(1);
        r.set(BLUR) = which == 2 ? 1.f : 0.f;
        r.set(MIX) = which == 0 ? 1.f : which == 1 ? .4f : 0.f;
        auto x = chord(rate);
        r.stream(r.seconds(2), x, [&](uint64_t n, float a, float b) {
            if (which == 1) REQUIRE(std::fabs(a - x(0, n)) < 1e-6f && std::fabs(b - x(1, n)) < 1e-6f);
            else REQUIRE(a == x(0, n) && b == x(1, n));
        });
    }
}

void test_level(double rate) { // the sweep keeps its loudness, on each side
    for (const float blur : {.25f, .5f, .75f, 1.f})
        for (const float mix : {.5f, 1.f}) {
            if (mix < 1 && blur != .5f) continue;
            Rig r(rate);
            r.connect(0); r.connect(1);
            r.set(BLUR) = blur; r.set(MIX) = mix; r.set(TONE) = 0; r.set(TIME) = 4;
            Power out;
            r.stream(r.seconds(4), chord(rate), ignore);
            r.stream(r.seconds(12), chord(rate), out);
            REQUIRE(std::fabs(db(out.left() / .015)) < 2 && std::fabs(db(out.right() / .015)) < 2);
        }
}

void test_wash_keeps_pitch_and_loses_waveform(double rate) {
    Rig r(rate);
    r.connect(0);
    r.set(BLUR) = 1; r.set(SPREAD) = 0; r.set(TONE) = 0; r.set(WIDTH) = 1;
    auto x = [rate](uint32_t, uint64_t n) { return float(.3 * std::sin(kTau * 440 * double(n) / rate)); };
    r.stream(r.seconds(5), x, ignore);
    // Energy within 6 Hz of the note, from half-second correlations: most of it stays there; the far side of 60 Hz away has none.
    double near = 0, far = 0, total = 0, lr = 0;
    const uint64_t half = r.seconds(.5);
    double c[4]{}; uint64_t k = 0;
    r.stream(half * 20, x, [&](uint64_t n, float a, float b) {
        const double w = .5 - .5 * std::cos(kTau * double(k) / double(half)), p = kTau * 440 * double(n) / rate, q = kTau * 500 * double(n) / rate;
        c[0] += w * a * std::cos(p); c[1] += w * a * std::sin(p); c[2] += w * a * std::cos(q); c[3] += w * a * std::sin(q);
        total += double(a) * a; lr += double(a) * b;
        if (++k == half) { near += c[0] * c[0] + c[1] * c[1]; far += c[2] * c[2] + c[3] * c[3]; for (double &v : c) v = 0; k = 0; }
    });
    REQUIRE(near > 1e5 * far);
    REQUIRE(std::fabs(lr) < .7 * total); // sides drift apart at full Width
}

// Power near f Hz on the left, from Hann-windowed half-second correlations.
template <class Source> void bands(Rig &r, Source x, const double *f, double *power, int count) {
    const uint64_t half = r.seconds(.5);
    for (int seg = 0; seg < 16; ++seg) {
        double c[8]{}; uint64_t k = 0;
        r.stream(half, x, [&](uint64_t n, float a, float) {
            const double w = .5 - .5 * std::cos(kTau * double(k++) / double(half));
            for (int j = 0; j < count; ++j) { const double p = kTau * f[j] * double(n) / r.rate; c[2 * j] += w * a * std::cos(p); c[2 * j + 1] += w * a * std::sin(p); }
        });
        for (int j = 0; j < count; ++j) power[j] += c[2 * j] * c[2 * j] + c[2 * j + 1] * c[2 * j + 1];
    }
}
void test_tone_and_spread(double rate) {
    double tilt[3]{};
    for (int k = 0; k < 3; ++k) { // equal tones at 250 and 2000 Hz, Tone -1, 0, 1
        Rig r(rate);
        r.connect(0);
        r.set(BLUR) = 1; r.set(SPREAD) = 0; r.set(TONE) = float(k - 1);
        auto x = [rate](uint32_t, uint64_t n) { return float(.1 * (std::sin(kTau * 250 * double(n) / rate) + std::sin(kTau * 2000 * double(n) / rate))); };
        r.stream(r.seconds(4), x, ignore);
        const double f[2] = {250, 2000};
        double p[2]{};
        bands(r, x, f, p, 2);
        tilt[k] = db(p[1] / p[0]);
    }
    REQUIRE(std::fabs(tilt[1]) < 5 && tilt[0] < tilt[1] - 12 && tilt[2] > tilt[1] + 12); // 3 octaves at 6 dB each, +-18 dB
    for (const float amount : {0.f, 1.f}) { // a semitone away: empty at Spread 0, filled at 1
        Rig r(rate);
        r.connect(0);
        r.set(BLUR) = 1; r.set(SPREAD) = amount; r.set(TONE) = 0;
        auto x = [rate](uint32_t, uint64_t n) { return float(.2 * std::sin(kTau * 1000 * double(n) / rate)); };
        r.stream(r.seconds(4), x, ignore);
        const double f[2] = {1000, 1059.46};
        double p[2]{};
        bands(r, x, f, p, 2);
        REQUIRE(amount > 0 ? db(p[1] / p[0]) > -10 : db(p[1] / p[0]) < -50);
    }
}
void test_offset(double rate) { // a DC offset adds nothing to the wash, even with the lows tilted up
    Rig r(rate);
    r.connect(0);
    r.set(BLUR) = 1; r.set(TONE) = -1;
    auto x = [rate](uint32_t, uint64_t n) { return float(.1 + .1 * std::sin(kTau * 500 * double(n) / rate)); };
    r.stream(r.seconds(4), x, ignore);
    Power out;
    r.stream(r.seconds(8), x, out);
    REQUIRE(std::fabs(db(out.left() / .005)) < 2.5);
}

void test_no_clicks(double rate) { // a square LFO on Blur and a toggling freeze: no sample step beyond the glide's
    Rig r(rate);
    r.connect(0); r.connect(2);
    r.params[BLUR].flags = WS2_CONNECTED;
    const uint64_t half = r.seconds(.125);
    auto x = [&](uint32_t p, uint64_t n) { return p == 2 ? float((n / r.seconds(.4)) & 1) : float(.5 * std::sin(kTau * 110 * double(n) / rate)); };
    float last = 0, worst = 0;
    for (int block = 0; block < int(6 * rate / kBlock); ++block) {
        for (uint32_t i = 0; i < kBlock; ++i) r.data->param[BLUR][i] = float(((r.at + i) / half) & 1);
        r.stream(kBlock, x, [&](uint64_t n, float a, float) { if (n > r.seconds(1)) worst = std::max(worst, std::fabs(a - last)); last = a; });
    }
    REQUIRE(worst < .5 * kTau * 110 / rate * 4 + 1.5 / (.008 * rate));
}

void test_freeze(double rate) {
    for (const bool by_gate : {true, false}) {
        Rig r(rate);
        r.connect(0);
        if (by_gate) r.connect(2);
        r.set(BLUR) = 1; r.set(TIME) = 1;
        const uint64_t held = r.seconds(3);
        auto x = [&](uint32_t p, uint64_t n) { return p == 2 ? float(n >= held) : n < r.seconds(3.2) ? chord(rate)(0, n) : 0.f; };
        r.stream(held, x, ignore);
        if (!by_gate) r.set(FREEZE) = 1;
        r.stream(r.seconds(2), x, ignore);
        Power early, late;
        r.stream(r.seconds(8), x, early);
        r.stream(r.seconds(10), x, ignore);
        r.stream(r.seconds(8), x, late);
        REQUIRE(early.left() > .003 && std::fabs(db(late.left() / early.left())) < 2); // still there long after a 1 s Time
        if (by_gate) r.inputs[2].flags = WS2_CONSTANT, r.data->in[2][0] = 0;
        else r.set(FREEZE) = 0;
        r.stream(r.seconds(6), x, ignore);
        Power after;
        r.stream(r.seconds(1), x, after);
        REQUIRE(after.left() < 1e-6);
    }
}

void test_silence(double rate) {
    Rig r(rate);
    r.set(BLUR) = .7f; r.set(TIME) = 1;
    r.stream(r.seconds(1), chord(rate), [](uint64_t, float a, float b) { REQUIRE(a == 0 && b == 0); });
    REQUIRE((r.outputs[0].flags & WS2_CONSTANT) && (r.outputs[1].flags & WS2_CONSTANT));
    r.connect(0);
    r.stream(r.seconds(1), chord(rate), ignore);
    r.inputs[0].flags = WS2_CONSTANT; r.data->in[0][0] = 0;
    r.stream(r.seconds(12), chord(rate), ignore);
    REQUIRE((r.outputs[0].flags & WS2_CONSTANT) && r.data->out[0][0] == 0); // tail ends in exact silence
}

void test_patching(double rate) { // one side patched feeds both
    for (const uint32_t side : {0u, 1u}) {
        Rig r(rate);
        r.connect(side);
        r.set(BLUR) = 0;
        r.stream(r.seconds(.2), chord(rate), [&](uint64_t n, float a, float b) { REQUIRE(a == b && a == chord(rate)(side, n)); });
    }
    Rig w(rate); // a hard-left source stays left at Width 0.5, and is centred at Width 0
    w.connect(0); w.connect(1);
    w.set(BLUR) = 1; w.set(WIDTH) = .5f;
    auto left = [&](uint32_t p, uint64_t n) { return p ? 0.f : chord(rate)(0, n); };
    Power wide, mono;
    w.stream(w.seconds(3), left, wide);
    REQUIRE(wide.left() > 1e-4 && wide.right() < 1e-10 * wide.left());
    w.set(WIDTH) = 0;
    w.stream(w.seconds(2), left, ignore);
    w.stream(w.seconds(3), left, [&](uint64_t n, float a, float b) { REQUIRE(std::fabs(a - b) < 1e-5f); mono(n, a, b); });
    REQUIRE(mono.right() > 1e-4);
}

void test_block_invariance_and_reset(double rate) {
    const uint32_t blocks[3] = {kBlock, 1, 37};
    const uint64_t frames = uint64_t(1.5 * rate);
    auto reference = std::make_unique<float[]>(2 * frames);
    for (int k = 0; k < 3; ++k) {
        Rig r(rate);
        r.connect(0); r.connect(1);
        r.set(BLUR) = .6f; r.set(SPREAD) = .5f;
        for (int pass = 0; pass < (k == 0 ? 2 : 1); ++pass) {
            r.at = 0;
            r.stream(frames, chord(rate), [&](uint64_t n, float a, float b) {
                if (k == 0 && pass == 0) { reference[2 * n] = a; reference[2 * n + 1] = b; }
                else REQUIRE(a == reference[2 * n] && b == reference[2 * n + 1]);
            }, blocks[k]);
            r.d->reset(r.state);
        }
    }
}

void test_extremes(double rate) {
    Rig r(rate);
    r.connect(0); r.connect(1);
    const float bad[6] = {NAN, INFINITY, -INFINITY, 1e30f, -1e30f, 1e-40f};
    for (int k = 0; k < 40; ++k) {
        for (uint32_t p = 0; p < PARAMS; ++p) r.set(P(p)) = k < 6 ? bad[k] : (k + p) % 2 ? Mod::params[p].maximum : Mod::params[p].minimum;
        r.stream(r.seconds(.2), [&](uint32_t, uint64_t n) { return n % 97 == 0 ? bad[(n / 97) % 6] : n % 2 ? 1.f : -1.f; },
                 [](uint64_t, float a, float b) { REQUIRE(std::isfinite(a) && std::isfinite(b) && std::fabs(a) < 2000 && std::fabs(b) < 2000); });
    }
    // and it recovers: normal input, normal level
    for (uint32_t p = 0; p < PARAMS; ++p) r.set(P(p)) = Mod::params[p].initial;
    r.set(BLUR) = 1; r.set(TIME) = 1; r.set(TONE) = 0;
    r.stream(r.seconds(8), chord(rate), ignore);
    Power out;
    r.stream(r.seconds(8), chord(rate), out);
    REQUIRE(std::fabs(db(out.left() / .015)) < 2.5);
}
} // namespace

int main() {
    test_descriptor();
    for (const double rate : {44100., 48000., 88200., 96000., 192000.}) {
        test_untouched(rate);
        test_silence(rate);
        test_patching(rate);
        test_block_invariance_and_reset(rate);
        if (rate != 48000 && rate != 96000) continue; // the long runs
        test_level(rate);
        test_wash_keeps_pitch_and_loses_waveform(rate);
        test_tone_and_spread(rate);
        test_offset(rate);
        test_no_clicks(rate);
        test_freeze(rate);
        test_extremes(rate);
    }
    std::puts("Spectral Blur: PASS");
}

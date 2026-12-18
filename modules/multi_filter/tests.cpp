// SPDX-License-Identifier: GPL-3.0-only
// essentials.multi_filter tests: descriptor, response of every mode and slope against closed-form curves, resonance and
// drive bounds, clickless switching and sweeps, voices, stereo and its one-sided shortcut, key tracking, spread, drift,
// sleep, block-size independence, reset, hostile input, no allocation. All through the ABI descriptor.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <vector>

namespace {
using namespace multi_filter;
using Vec = std::vector<float>;
using Params = std::array<float, P_COUNT>;
constexpr double kTau = 2. * kPi;

Params defaults() {
    Params p{};
    for (int i = 0; i < P_COUNT; ++i) p[i] = MultiFilter::params[i].initial;
    return p;
}
// Clean and flat: no drive, no resonance.
Params plain(int mode, int slope, double hz) {
    auto p = defaults();
    p[P_MODE] = float(mode); p[P_SLOPE] = float(slope); p[P_CUTOFF] = float(hz);
    p[P_RESONANCE] = 0.f; p[P_DRIVE] = 0.f;
    return p;
}

struct Run {
    double rate = 48000.;
    uint32_t voices = 1;
    uint32_t block = 64;
    size_t frames = 48000;
    Params base = defaults();
    uint64_t seed = 5;
    std::function<float(uint32_t, size_t)> left, right, pitch; // empty: unpatched
    std::function<void(size_t, Params &)> change;              // called before every block
    std::function<float(uint32_t, size_t)> cutoff;             // per-sample cutoff, per voice
};
struct Out {
    std::vector<Vec> l, r;
    size_t constant_blocks = 0;
};

struct Inst {
    const ws2_descriptor *d = ws::Module<MultiFilter>::descriptor();
    std::vector<std::max_align_t> bytes = std::vector<std::max_align_t>(1 << 14);
    size_t used = 0;
    static void *WS2_CALL alloc(void *ctx, size_t n, size_t align, uint32_t) {
        auto &a = *static_cast<Inst *>(ctx);
        const uintptr_t base = reinterpret_cast<uintptr_t>(a.bytes.data());
        const uintptr_t next = (base + a.used + align - 1) & ~(uintptr_t(align) - 1);
        if (next - base + n > a.bytes.size() * sizeof(std::max_align_t)) return nullptr;
        a.used = next - base + n;
        return reinterpret_cast<void *>(next);
    }
    ws2_host host{sizeof(host), this, alloc};
    void *state = nullptr;
    Inst(double rate, uint64_t seed) {
        const ws2_config cfg{sizeof(cfg), rate, 1024, 16, seed, nullptr, 0};
        state = d->create(&host);
        REQUIRE(state && d->prepare(state, &cfg, &host) == WS2_OK);
    }
    ~Inst() { d->destroy(state); }

    Out run(const Run &s) {
        Out out;
        out.l.resize(s.voices); out.r.resize(s.voices);
        std::vector<Vec> in[3], cut(16, Vec(1024)), ol(16, Vec(1024)), orr(16, Vec(1024));
        for (auto &x : in) x.assign(16, Vec(1024));
        float zero = 0.f;
        const float *zrow = &zero;
        Params p = s.base;
        for (size_t at = 0; at < s.frames; at += s.block) {
            const uint32_t n = uint32_t(std::min<size_t>(s.block, s.frames - at));
            if (s.change) s.change(at, p);
            const std::function<float(uint32_t, size_t)> *src[3] = {&s.left, &s.right, &s.pitch};
            const float *rows[3][16];
            ws2_signal inputs[3]{};
            for (int k = 0; k < 3; ++k) {
                if (!*src[k]) { inputs[k] = {sizeof(ws2_signal), &zrow, 1, WS2_CONSTANT}; continue; }
                for (uint32_t c = 0; c < s.voices; ++c) {
                    for (uint32_t i = 0; i < n; ++i) in[k][c][i] = (*src[k])(c, at + i);
                    rows[k][c] = in[k][c].data();
                }
                inputs[k] = {sizeof(ws2_signal), rows[k], s.voices, WS2_CONNECTED};
            }
            const float *prow[P_COUNT], *crow[16];
            ws2_signal ps[P_COUNT]{};
            for (int k = 0; k < P_COUNT; ++k) { prow[k] = &p[k]; ps[k] = {sizeof(ws2_signal), &prow[k], 1, WS2_CONSTANT}; }
            if (s.cutoff) {
                for (uint32_t c = 0; c < s.voices; ++c) {
                    for (uint32_t i = 0; i < n; ++i) cut[c][i] = s.cutoff(c, at + i);
                    crow[c] = cut[c].data();
                }
                ps[P_CUTOFF] = {sizeof(ws2_signal), crow, s.voices, 0};
            }
            float *lrow[16], *rrow[16];
            for (int c = 0; c < 16; ++c) { lrow[c] = ol[c].data(); rrow[c] = orr[c].data(); }
            ws2_signal_out outs[2] = {{sizeof(ws2_signal_out), lrow, 1, 0, 16}, {sizeof(ws2_signal_out), rrow, 1, 0, 16}};
            ws2_process ctx{};
            ctx.struct_size = sizeof(ctx);
            ctx.sample_rate = s.rate;
            ctx.channels = s.voices;
            ctx.input_count = 3; ctx.output_count = 2; ctx.param_count = P_COUNT;
            ctx.inputs = inputs; ctx.outputs = outs; ctx.params = ps;
            ctx.frames = n; ctx.frame_position = at;
            int code;
            {
                allocation_watch::Scope watch;
                code = d->process(state, &ctx);
                REQUIRE(watch.allocations() == 0);
            }
            REQUIRE(code == WS2_OK && outs[0].channels == s.voices && outs[1].channels == s.voices);
            const bool constant = outs[0].flags & WS2_CONSTANT;
            REQUIRE(constant == bool(outs[1].flags & WS2_CONSTANT));
            out.constant_blocks += constant;
            for (uint32_t c = 0; c < s.voices; ++c)
                for (uint32_t i = 0; i < n; ++i) {
                    out.l[c].push_back(ol[c][constant ? 0 : i]);
                    out.r[c].push_back(orr[c][constant ? 0 : i]);
                }
        }
        return out;
    }
};
Out render(const Run &s) { return Inst(s.rate, s.seed).run(s); }

auto sine(double hz, double rate, double amp) {
    return [=](uint32_t, size_t i) { return float(amp * std::sin(kTau * hz * double(i) / rate)); };
}
float noise(uint32_t c, size_t i) {
    uint64_t x = (uint64_t(i) + 1) * 0x9E3779B97F4A7C15ull ^ (uint64_t(c + 1) * 0xBF58476D1CE4E5B9ull);
    x ^= x >> 31; x *= 0x94D049BB133111EBull; x ^= x >> 29;
    return float(double(x >> 11) * (1. / 4503599627370496.) - 1.) * .5f;
}
double amplitude(const Vec &v, double hz, double rate, size_t from) {
    std::complex<double> sum = 0;
    // whole periods only
    const size_t n = size_t(std::floor(double(v.size() - from) * hz / rate) * rate / hz);
    for (size_t i = 0; i < n; ++i) sum += double(v[from + i]) * std::polar(1., -kTau * hz * double(from + i) / rate);
    return 2. * std::abs(sum) / double(n);
}
double db(double x) { return 20. * std::log10(std::max(x, 1e-12)); }
double rms(const Vec &v, size_t from, size_t to) {
    double s = 0;
    for (size_t i = from; i < to; ++i) s += double(v[i]) * v[i];
    return std::sqrt(s / double(to - from));
}
double peak(const Vec &v, size_t from = 0) {
    double m = 0;
    for (size_t i = from; i < v.size(); ++i) m = std::max(m, std::abs(double(v[i])));
    return m;
}

void test_descriptor() {
    const auto *d = ws::Module<MultiFilter>::descriptor();
    REQUIRE(!std::strcmp(d->id, "essentials.multi_filter") && d->version == 1);
    REQUIRE(d->input_count == 3 && d->output_count == 2 && d->param_count == P_COUNT);
    const char *ids[] = {"mode", "cutoff", "resonance", "slope", "drive", "spread", "drift", "track"};
    for (uint32_t i = 0; i < P_COUNT; ++i) REQUIRE(!std::strcmp(d->params[i].id, ids[i]) && d->params[i].legacy_index == i);
    const char *in[] = {"left", "right", "pitch"};
    for (int i = 0; i < 3; ++i) REQUIRE(!std::strcmp(d->inputs[i].id, in[i]) && d->inputs[i].poly == WS2_POLY);
    for (int i = 0; i < 2; ++i) REQUIRE(!std::strcmp(d->outputs[i].id, in[i]) && !std::strcmp(d->outputs[i].stereo_pair, "stereo"));
}

// Butterworth magnitudes written down directly, with the frequency axis prewarped the way the bilinear transform does.
double expected(int mode, int slope, double f, double fc, double rate) {
    const double w = std::tan(kPi * f / rate) / std::tan(kPi * fc / rate);
    const std::complex<double> s(0., w);
    const auto section = [&](double damping) {
        const auto den = s * s + damping * s + 1.;
        return std::abs((mode == 0 ? std::complex<double>(1.) : mode == 1 ? damping * s : s * s) / den);
    };
    return slope ? section(2. * std::cos(kPi / 8.)) * section(2. * std::sin(kPi / 8.)) : section(std::sqrt(2.));
}
void test_response() {
    for (double rate : {44100., 48000., 96000., 192000.})
        for (int mode = 0; mode < 3; ++mode)
            for (int slope = 0; slope < 2; ++slope)
                for (double fc : {150., 1000., 6000.})
                    for (double octave : {-2., -1., 0., 1.}) {
                        const double f = fc * std::pow(2., octave);
                        Run s;
                        s.rate = rate; s.base = plain(mode, slope, fc); s.left = sine(f, rate, .5);
                        s.frames = size_t(rate * .5);
                        const double got = db(amplitude(render(s).l[0], f, rate, size_t(rate * .25)) / .5);
                        const double want = db(expected(mode, slope, f, fc, rate));
                        if (std::abs(got - want) > .1)
                            std::printf("rate %g mode %d slope %d fc %g f %g: %.3f want %.3f\n", rate, mode, slope, fc, f, got, want);
                        REQUIRE(std::abs(got - want) < .1);
                    }
}

void test_resonance_and_drive() {
    for (int slope = 0; slope < 2; ++slope) {
        // A quiet tone at the cutoff rings up by the Q; a loud one is held back.
        auto gain = [&](double amp, float res) {
            Run s;
            s.base = plain(0, slope, 500.); s.base[P_RESONANCE] = res; s.left = sine(500., 48000., amp); s.frames = 96000;
            return db(amplitude(render(s).l[0], 500., 48000., 48000) / amp);
        };
        REQUIRE(gain(.001, .5f) > gain(.001, 0.f) + 10.);
        REQUIRE(gain(.001, 1.f) > 22. && gain(.001, 1.f) < 30.);
        REQUIRE(gain(.5, 1.f) < 14.);
        // The bass below the peak stays where it was.
        Run s;
        s.base = plain(0, slope, 2000.); s.base[P_RESONANCE] = .9f; s.left = sine(80., 48000., .3);
        REQUIRE(std::abs(db(amplitude(render(s).l[0], 80., 48000., 24000) / .3)) < .2);
        // It rings but never keeps singing on its own.
        s.base[P_RESONANCE] = 1.f; s.base[P_CUTOFF] = 60.f; s.frames = 48000 * 8;
        s.left = [](uint32_t, size_t i) { return i < 4800 ? noise(0, i) : 0.f; };
        const auto tail = render(s).l[0];
        REQUIRE(peak(tail, 48000 * 6) < 1e-4);
    }
    // Drive: level stays close at a normal level, harmonics come in, and loud input is held.
    double level[2], third[2];
    for (int k = 0; k < 2; ++k) {
        Run s;
        s.base = plain(0, 0, 15000.); s.base[P_DRIVE] = float(k); s.left = sine(200., 48000., .5);
        const auto o = render(s).l[0];
        level[k] = db(rms(o, 24000, 48000)); third[k] = db(amplitude(o, 600., 48000., 24000));
    }
    REQUIRE(std::abs(level[1] - level[0]) < 3.5 && third[0] < -100. && third[1] > -30.);
    // Aliasing of a driven 5 kHz tone: its 7th harmonic folds to 13 kHz and must stay well below the tone.
    Run s;
    s.base = plain(0, 0, 20000.); s.base[P_DRIVE] = .5f; s.left = sine(5000., 48000., .5);
    const auto o = render(s).l[0];
    REQUIRE(db(amplitude(o, 13000., 48000., 24000) / amplitude(o, 5000., 48000., 24000)) < -45.);
}

// A click is energy far above everything the sound contains: filter a low tone, then look above 8 kHz.
double splash(const Vec &v, size_t from, size_t to) {
    double m = 0;
    for (size_t i = from + 4; i < to; ++i) // fourth difference: +24 dB/oct high-pass
        m = std::max(m, std::abs(double(v[i]) - 4. * v[i - 1] + 6. * v[i - 2] - 4. * v[i - 3] + v[i - 4]));
    return m;
}
void test_switching_is_smooth() {
    for (int from = 0; from < 3; ++from)
        for (int to = 0; to < 3; ++to)
            for (int slopes = 0; slopes < 4; ++slopes) {
                if (from == to && (slopes == 0 || slopes == 3)) continue;
                Run s;
                s.base = plain(from, slopes & 1, 300.); s.base[P_RESONANCE] = .5f; s.block = 37;
                s.left = sine(220., 48000., .5);
                s.change = [&](size_t at, Params &p) {
                    if (at >= 24000) { p[P_MODE] = float(to); p[P_SLOPE] = float(slopes >> 1); }
                };
                const auto o = render(s).l[0];
                const double before = peak(Vec(o.begin() + 12000, o.begin() + 24000)), clicks = splash(o, 23900, 30000);
                // A hard switch of these signals jumps by about 0.5, which reads as 1.5 or more here.
                if (clicks > .002) std::printf("switch %d->%d slopes %d: %.5f (peak %.3f)\n", from, to, slopes, clicks, before);
                REQUIRE(clicks < .002 && peak(o, 24000) < 4.);
            }
    // Control steps and a slow deep cutoff sweep, at high resonance.
    for (int p : {P_RESONANCE, P_DRIVE, P_SPREAD, P_DRIFT}) {
        Run s;
        s.base = plain(0, 1, 400.); s.base[P_RESONANCE] = .3f; s.left = sine(110., 48000., .5);
        s.change = [&](size_t at, Params &v) { if (at >= 24000) v[p] = 1.f; };
        const auto o = render(s);
        const double c = std::max(splash(o.l[0], 23900, 30000), splash(o.r[0], 23900, 30000));
        if (c > .01) std::printf("step of %d: %.5f\n", p, c);
        REQUIRE(c < .01);
    }
    Run s;
    s.base = plain(0, 1, 400.); s.base[P_RESONANCE] = .6f; s.left = sine(110., 48000., .5); s.frames = 96000;
    s.cutoff = [](uint32_t, size_t i) { return float(600. * std::exp2(2. * std::sin(kTau * .5 * double(i) / 48000.))); };
    REQUIRE(splash(render(s).l[0], 24000, 96000) < .002);
}

void test_voices_and_sides() {
    // Each voice has its own pitch, cutoff and input: 5 voices together equal 5 separate runs.
    const auto f = [](uint32_t c, size_t i) { return noise(c, i); };
    const auto cut = [](uint32_t c, size_t i) { return float(300. * (c + 1) * (1.2 + std::sin(double(i) * .0004 * (c + 1)))); };
    Run s;
    s.voices = 5; s.frames = 6000; s.left = f; s.cutoff = cut;
    const auto all = render(s);
    for (uint32_t v = 0; v < 5; ++v) {
        Run one = s;
        one.voices = 1;
        one.left = [&](uint32_t, size_t i) { return f(v, i); };
        one.cutoff = [&](uint32_t, size_t i) { return cut(v, i); };
        const auto o = render(one);
        REQUIRE(o.l[0] == all.l[v] && all.l[v] == all.r[v]); // a lone left cable gives the same sound on both sides
    }
    // The one-sided shortcut is only a shortcut: patching the same signal into right gives the same samples.
    for (int p : {-1, int(P_SPREAD), int(P_DRIFT)}) {
        Run a;
        a.left = f; a.frames = 60000; a.block = 100;
        a.change = [p](size_t at, Params &v) { if (p >= 0) v[p] = at >= 9600 && at < 24000 ? .8f : 0.f; };
        Run b = a;
        b.right = f;
        const auto x = render(a), y = render(b);
        for (size_t i = 0; i < a.frames; ++i) REQUIRE(std::abs(x.l[0][i] - y.l[0][i]) < 1e-6 && std::abs(x.r[0][i] - y.r[0][i]) < 1e-6);
        if (p >= 0) REQUIRE(peak(x.l[0]) > 0 && x.l[0] != x.r[0]);
    }
    // Stereo in: the sides don't leak into each other.
    Run t;
    t.left = [](uint32_t, size_t) { return 0.f; }; t.right = f;
    const auto o = render(t);
    REQUIRE(peak(o.l[0]) == 0. && peak(o.r[0]) > .05);
}

void test_tracking_spread_drift() {
    // Key tracking: one octave up moves the corner one octave; half tracking half of that; none leaves it.
    for (float track : {0.f, .5f, 1.f}) {
        const double corner = 500. * std::exp2(double(track));
        Run s;
        s.base = plain(0, 0, 500.); s.base[P_TRACK] = track; s.pitch = [](uint32_t, size_t) { return 1.f; };
        s.left = sine(corner, 48000., .5);
        REQUIRE(std::abs(db(amplitude(render(s).l[0], corner, 48000., 24000) / .5) + 3.01) < .1);
    }
    // Spread: left half the distance down, right half up.
    Run s;
    s.base = plain(0, 0, 1000.); s.base[P_SPREAD] = 2.f;
    for (int side = 0; side < 2; ++side) {
        const double corner = side ? 2000. : 500.;
        s.left = sine(corner, 48000., .5);
        const auto o = render(s);
        REQUIRE(std::abs(db(amplitude(side ? o.r[0] : o.l[0], corner, 48000., 24000) / .5) + 3.01) < .1);
    }
    // Drift: the level of a tone on the slope wanders slowly, differently per voice, side and instance.
    Run d;
    d.base = plain(0, 1, 800.); d.base[P_DRIFT] = 1.f; d.voices = 2; d.frames = 48000 * 30; d.block = 512; d.left = sine(1500., 48000., .5);
    const auto a = render(d);
    d.seed = 6;
    const auto b = render(d);
    const auto path = [](const Vec &v) {
        std::vector<double> p;
        for (size_t i = 0; i + 4800 <= v.size(); i += 4800) p.push_back(db(rms(v, i, i + 4800)));
        return p;
    };
    const auto span = [](const std::vector<double> &p) { return *std::max_element(p.begin() + 5, p.end()) - *std::min_element(p.begin() + 5, p.end()); };
    const auto p = path(a.l[0]);
    REQUIRE(span(p) > 6. && span(p) < 60.);
    for (size_t i = 6; i < p.size(); ++i) REQUIRE(std::abs(p[i] - p[i - 1]) < 3.); // slow
    REQUIRE(a.l[0] != a.l[1] && a.l[0] != a.r[0] && a.l[0] != b.l[0]);
}

void test_streaming() {
    // Same samples for any block size, with everything moving.
    Run s;
    s.voices = 3; s.frames = 20000; s.left = noise;
    s.right = [](uint32_t c, size_t i) { return noise(c + 7, i); };
    s.pitch = [](uint32_t c, size_t i) { return float(c) * .5f + (i / 3000 % 2 ? .25f : 0.f); };
    s.cutoff = [](uint32_t, size_t i) { return float(900. + 700. * std::sin(double(i) * .003)); };
    s.base[P_SPREAD] = .5f; s.base[P_DRIFT] = .7f; s.base[P_RESONANCE] = .7f; s.base[P_DRIVE] = .5f;
    s.block = 1;
    const auto one = render(s);
    for (uint32_t n : {17u, 64u, 256u, 1000u}) {
        s.block = n;
        const auto o = render(s);
        REQUIRE(o.l == one.l && o.r == one.r);
    }
    // Reset gives a fresh instance.
    Inst i(48000., s.seed);
    const auto first = i.run(s);
    REQUIRE(i.d->reset);
    i.d->reset(i.state);
    const auto again = i.run(s);
    REQUIRE(first.l == again.l && first.r == again.r);
    // Goes to sleep after the tail, and silence is exactly silent.
    Run q;
    q.frames = 48000 * 3;
    Inst z(48000., 1);
    q.left = noise;
    (void)z.run(q);
    q.left = nullptr; // unplugged: constant zero
    const auto tail = z.run(q);
    REQUIRE(tail.constant_blocks > 1000 && peak(tail.l[0], 48000 * 2) == 0.);
    q.left = noise;
    REQUIRE(peak(z.run(q).l[0]) > .05); // and wakes up
}

void test_extremes() {
    for (double rate : {44100., 192000.})
        for (int mode = 0; mode < 3; ++mode)
            for (int slope = 0; slope < 2; ++slope)
                for (int corner = 0; corner < 8; ++corner) {
                    Run s;
                    s.rate = rate; s.frames = 12000; s.block = 128;
                    s.base = plain(mode, slope, corner & 1 ? 20000. : 20.);
                    s.base[P_RESONANCE] = corner & 2 ? 1.f : 0.f;
                    s.base[P_DRIVE] = s.base[P_SPREAD] = s.base[P_DRIFT] = corner & 4 ? 1.f : 0.f;
                    s.pitch = [](uint32_t, size_t i) { return i % 2000 < 1000 ? 40.f : -40.f; };
                    s.left = [](uint32_t c, size_t i) {
                        if (i == 500) return std::numeric_limits<float>::quiet_NaN();
                        if (i == 501) return std::numeric_limits<float>::infinity();
                        return i < 6000 ? 20.f * noise(c, i) : (i / 50 % 2 ? 1.f : -1.f);
                    };
                    // The cutoff flips across its whole range every sample: far harsher than any cable.
                    if (corner == 7) s.cutoff = [](uint32_t, size_t i) { return i & 1 ? 20.f : 20000.f; };
                    const auto o = render(s);
                    for (float v : o.l[0]) REQUIRE(std::isfinite(v) && std::abs(v) < 400.f);
                }
}
} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    test_descriptor();
    test_response();
    test_resonance_and_drive();
    test_switching_is_smooth();
    test_voices_and_sides();
    test_tracking_spread_drift();
    test_streaming();
    test_extremes();
    std::puts("multi_filter: ok");
}

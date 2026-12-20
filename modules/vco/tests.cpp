// SPDX-License-Identifier: GPL-3.0-only
// essentials.vco tests: version 2 compatibility (Audio is the same sine bit for bit), every waveform's
// level, DC and pitch, anti-aliasing against naive waves, octave and fine, exponential FM, through-zero
// linear FM, hard sync, sub octaves, pulse width, block-size independence, state (format 1 and 2),
// hostile input, no allocation. All through the ABI descriptor.
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "dsp.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

namespace {
using Vco = ws2ports::Vco;
using Vec = std::vector<float>;
using Fn = std::function<float(size_t)>;
using namespace wirescape::analog_vco;
constexpr double kRate = 48000.;
constexpr uint32_t kIns = Vco::inputs.size(), kOuts = Vco::outputs.size();
enum Out { O_AUDIO, O_SINE, O_TRI, O_SAW, O_SQUARE, O_EVEN, O_SUB };

struct Run {
    uint32_t block = 64;
    size_t frames = 48000;
    std::array<float, Vco::P_COUNT> p{};
    std::array<Fn, kIns> in{};  // empty: unpatched
    Run() { for (uint32_t k = 0; k < Vco::P_COUNT; ++k) p[k] = Vco::params[k].initial; }
};

struct Inst {
    const ws2_descriptor *d = ws::Module<Vco>::descriptor();
    std::vector<std::max_align_t> bytes = std::vector<std::max_align_t>(1 << 12);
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
    size_t at = 0;
    explicit Inst(uint64_t seed = 3) {
        const ws2_config cfg{sizeof(cfg), kRate, 1024, 16, seed, nullptr, 0};
        state = d->create(&host);
        REQUIRE(state && d->prepare(state, &cfg, &host) == WS2_OK);
    }
    ~Inst() { d->destroy(state); }

    std::array<Vec, kOuts> run(const Run &s) {
        std::array<Vec, kOuts> out;
        std::vector<Vec> in(kIns, Vec(1024)), o(kOuts, Vec(1024)), spare(16, Vec(1024));
        float zero = 0.f;
        const float *zrow = &zero;
        for (size_t done = 0; done < s.frames; done += s.block) {
            const uint32_t n = uint32_t(std::min<size_t>(s.block, s.frames - done));
            const float *rows[kIns];
            ws2_signal inputs[kIns]{};
            for (uint32_t k = 0; k < kIns; ++k) {
                if (!s.in[k]) { inputs[k] = {sizeof(ws2_signal), &zrow, 1, WS2_CONSTANT}; continue; }
                for (uint32_t i = 0; i < n; ++i) in[k][i] = s.in[k](at + i);
                rows[k] = in[k].data();
                inputs[k] = {sizeof(ws2_signal), &rows[k], 1, WS2_CONNECTED};
            }
            const float *prow[Vco::P_COUNT];
            ws2_signal ps[Vco::P_COUNT]{};
            for (uint32_t k = 0; k < Vco::P_COUNT; ++k) { prow[k] = &s.p[k]; ps[k] = {sizeof(ws2_signal), &prow[k], 1, WS2_CONSTANT}; }
            float *orow[kOuts][16];
            ws2_signal_out outs[kOuts];
            for (uint32_t k = 0; k < kOuts; ++k) {
                for (int c = 0; c < 16; ++c) orow[k][c] = c ? spare[c].data() : o[k].data();
                outs[k] = {sizeof(ws2_signal_out), orow[k], 1, 0, 16};
            }
            ws2_process ctx{};
            ctx.struct_size = sizeof(ctx);
            ctx.sample_rate = kRate;
            ctx.channels = 1;
            ctx.input_count = kIns; ctx.output_count = kOuts; ctx.param_count = Vco::P_COUNT;
            ctx.inputs = inputs; ctx.outputs = outs; ctx.params = ps;
            ctx.frames = n; ctx.frame_position = at;
            int code;
            {
                allocation_watch::Scope watch;
                code = d->process(state, &ctx);
                REQUIRE(watch.allocations() == 0);
            }
            REQUIRE(code == WS2_OK);
            for (uint32_t k = 0; k < kOuts; ++k) {
                REQUIRE(outs[k].channels == 1 && !(outs[k].flags & WS2_CONSTANT));
                out[k].insert(out[k].end(), o[k].begin(), o[k].begin() + n);
            }
            at += n;
        }
        return out;
    }
    Bytes save() { Bytes b; ws2_writer w{sizeof(w), &b, sink}; REQUIRE(d->save_state(state, &w) == WS2_OK); return b; }
    int load(const Bytes &b) { Source s{&b, 0}; ws2_reader r{sizeof(r), &s, source, uint32_t(b.size())}; return d->load_state(state, &r); }
};

std::array<Vec, kOuts> render(const Run &s) { Inst i; return i.run(s); }

// Rising zero crossings per second, from sample `from` on.
double frequency(const Vec &x, size_t from = 4800) {
    double first = -1, last = -1; int count = 0;
    for (size_t i = from + 1; i < x.size(); ++i)
        if (x[i - 1] <= 0.f && x[i] > 0.f) {
            const double t = double(i - 1) + x[i - 1] / double(x[i - 1] - x[i]);
            if (first < 0) first = t; else ++count;
            last = t;
        }
    return count ? count * kRate / (last - first) : 0.;
}
double mean(const Vec &x, size_t from, size_t n) { double s = 0; for (size_t i = from; i < from + n; ++i) s += x[i]; return s / double(n); }
double peak(const Vec &x) { double m = 0; for (float v : x) { REQUIRE(std::isfinite(v)); m = std::max(m, double(std::abs(v))); } return m; }
bool near(double a, double b, double tol) { return std::abs(a - b) <= tol; }

// Energy outside the harmonics of f0 over N samples, relative to the total, in dB. f0 and N are chosen so
// every harmonic lands on a bin; aliases from above Nyquist land between them.
double alias_db(const Vec &x, size_t from, size_t n, double f0) {
    double total = 0, harmonic = 0;
    for (size_t i = from; i < from + n; ++i) total += double(x[i]) * x[i];
    for (int h = 1; h * f0 < kRate / 2; ++h) {
        double re = 0, im = 0;
        const double w = kTau * h * f0 / kRate;
        for (size_t i = 0; i < n; ++i) { re += x[from + i] * std::cos(w * double(i)); im += x[from + i] * std::sin(w * double(i)); }
        harmonic += 2. * (re * re + im * im) / double(n);
    }
    return 10. * std::log10(std::max(total - harmonic, 1e-30) / total);
}

void version2_sine_is_unchanged() {
    // The old loop: out = sin(phase), then phase += tau * hz / rate, wrapped once.
    for (float hz : {220.f, 1.f, 3333.3f, 19000.f}) {
        Run s; s.p[Vco::P_FREQUENCY] = hz; s.frames = 9000; s.block = 37;
        const auto out = render(s);
        double phase = 0;
        for (size_t i = 0; i < s.frames; ++i) {
            REQUIRE(out[O_AUDIO][i] == static_cast<float>(std::sin(phase)));
            REQUIRE(out[O_SINE][i] == out[O_AUDIO][i]);
            phase += kTau * double(hz) / kRate;
            if (phase >= kTau) phase -= kTau;
        }
    }
    // Pitch cable (1 V/oct, 0 = C4 at 220) and the additive FM input, clamped at 0 Hz, as before.
    Run s; s.frames = 4800;
    s.in[Vco::I_PITCH] = [](size_t) { return 1.f; };
    s.in[Vco::I_FM] = [](size_t i) { return i < 2400 ? 100.f : -5000.f; };
    const auto out = render(s);
    double phase = 0;
    for (size_t i = 0; i < s.frames; ++i) {
        REQUIRE(out[O_AUDIO][i] == static_cast<float>(std::sin(phase)));
        const double hz = std::clamp(261.6255653005986 * std::pow(2., 1.) * (220. / 220.) + (i < 2400 ? 100. : -5000.), 0., kRate * .49);
        phase += kTau * hz / kRate;
        if (phase >= kTau) phase -= kTau;
    }
}

void every_wave_is_bounded_centred_and_in_tune() {
    for (float hz : {55.f, 440.f, 3000.f}) {
        Run s; s.p[Vco::P_FREQUENCY] = hz; s.frames = 96000;
        const auto out = render(s);
        for (int w = O_SINE; w <= O_EVEN; ++w) {
            REQUIRE(peak(out[w]) < 1.15);
            REQUIRE(peak(out[w]) > .6);
            REQUIRE(std::abs(mean(out[w], 4800, 86400)) < .01);
            if (w != O_EVEN) REQUIRE(near(frequency(out[w]), hz, hz * 1e-3));  // Even crosses 0 twice a cycle
        }
        REQUIRE(near(frequency(out[O_SUB]), hz / 2, hz * 1e-3));
    }
}

void blep_waves_alias_far_less_than_naive() {
    // f0 on 10 Hz bins of a 4800-sample window: harmonics on bins, aliases off them. Measured 2026-12-17:
    // at 4970 Hz saw -22.1 dB (naive -8.7), square -22.2 (-10.0), triangle -36.1 (-26.4).
    for (const double f0 : {4970., 1010.}) {
        Run s; s.p[Vco::P_FREQUENCY] = float(f0); s.frames = 9600;
        const auto out = render(s);
        Vec naive_saw(9600), naive_sq(9600), naive_tri(9600);
        for (size_t i = 0; i < 9600; ++i) {
            double p = f0 * double(i) / kRate; p -= std::floor(p);
            naive_saw[i] = float(saw(p)); naive_sq[i] = p < .5 ? 1.f : -1.f; naive_tri[i] = float(tri(p));
        }
        const struct { int w; const Vec *naive; double gain, ceiling; } cases[] = {
            {O_SAW, &naive_saw, 12, -20}, {O_SQUARE, &naive_sq, 11, -20}, {O_TRI, &naive_tri, 8, -34}};
        for (const auto &c : cases) {
            const double ours = alias_db(out[c.w], 4800, 4800, f0), naive = alias_db(*c.naive, 4800, 4800, f0);
            std::fprintf(stderr, "%.0f Hz wave %d: aliasing %.1f dB (naive %.1f dB)\n", f0, c.w, ours, naive);
            REQUIRE(ours < naive - c.gain);
            REQUIRE(ours < c.ceiling);
        }
    }
}

void octave_fine_and_exp_fm_move_the_pitch() {
    Run s; s.p[Vco::P_FREQUENCY] = 220; s.p[Vco::P_OCTAVE] = 1; s.p[Vco::P_FINE] = 100;
    REQUIRE(near(frequency(render(s)[O_SAW]), 440. * std::pow(2., 1. / 12.), .5));
    s.p[Vco::P_OCTAVE] = -2; s.p[Vco::P_FINE] = 0;
    REQUIRE(near(frequency(render(s)[O_SAW]), 55., .1));
    Run e; e.p[Vco::P_FREQUENCY] = 220; e.p[Vco::P_EXP_FM] = 2;
    e.in[Vco::I_EXP_FM] = [](size_t) { return .5f; };  // half a unit at 2 oct per unit: up 1 octave
    REQUIRE(near(frequency(render(e)[O_SAW]), 440., .5));
}

void through_zero_fm_runs_backwards() {
    // Lin FM at -2 with index 1: the carrier at -220 Hz. The sine runs backwards, the saw falls.
    Run s; s.p[Vco::P_FREQUENCY] = 220; s.p[Vco::P_LIN_FM] = 1; s.frames = 4800;
    s.in[Vco::I_LIN_FM] = [](size_t) { return -2.f; };
    const auto out = render(s);
    for (size_t i = 0; i < 4800; i += 7) REQUIRE(near(out[O_SINE][i], -std::sin(kTau * 220. * double(i) / kRate), 1e-3));
    int falls = 0;
    for (size_t i = 1; i < 4800; ++i) falls += out[O_SAW][i] < out[O_SAW][i - 1];
    REQUIRE(falls > 4500);
    REQUIRE(peak(out[O_SAW]) < 1.15 && peak(out[O_SQUARE]) < 1.15 && peak(out[O_SUB]) < 1.15);
    // Audio-rate through-zero FM stays bounded and finite on every wave.
    Run a; a.p[Vco::P_FREQUENCY] = 330; a.p[Vco::P_LIN_FM] = 2;
    a.in[Vco::I_LIN_FM] = [](size_t i) { return float(std::sin(kTau * 220. * double(i) / kRate)); };
    const auto fm = render(a);
    for (int w = O_AUDIO; w <= O_SUB; ++w) REQUIRE(peak(fm[w]) < 1.3);
}

void hard_sync_locks_to_the_master() {
    // A 100 Hz master syncs a 337 Hz slave: every wave repeats at 100 Hz.
    Run s; s.p[Vco::P_FREQUENCY] = 337;
    s.in[Vco::I_SYNC] = [](size_t i) { return float(std::sin(kTau * 100. * double(i) / kRate + .3)); };
    const auto out = render(s);
    for (int w = O_SINE; w <= O_EVEN; ++w) {
        double diff = 0;
        for (size_t i = 9600; i < 19200; ++i) diff = std::max(diff, double(std::abs(out[w][i] - out[w][i + 480])));
        REQUIRE(diff < .05);
        REQUIRE(peak(out[w]) < 1.3);
    }
}

void sub_and_width() {
    Run s; s.p[Vco::P_FREQUENCY] = 400; s.p[Vco::P_SUB_OCTAVE] = 1;
    REQUIRE(near(frequency(render(s)[O_SUB]), 100., .2));
    // Width 20 %: high a fifth of the time, no DC.
    Run w; w.p[Vco::P_FREQUENCY] = 100; w.p[Vco::P_WIDTH] = 20;
    const auto out = render(w);
    size_t high = 0;
    for (size_t i = 4800; i < 48000; ++i) high += out[O_SQUARE][i] > 0.f;
    REQUIRE(near(double(high) / 43200., .2, .01));
    REQUIRE(std::abs(mean(out[O_SQUARE], 4800, 43200)) < .01);
}

void wave_choice_and_sub_mix_drive_audio() {
    for (int w = 0; w <= 4; ++w) {
        Run s; s.p[Vco::P_FREQUENCY] = 300; s.p[Vco::P_WAVE] = float(w); s.frames = 4800;
        const auto out = render(s);
        for (size_t i = 0; i < 4800; ++i) REQUIRE(out[O_AUDIO][i] == out[O_SINE + w][i]);
        s.p[Vco::P_SUB] = .5f;
        const auto mixed = render(s);
        for (size_t i = 0; i < 4800; ++i) REQUIRE(mixed[O_AUDIO][i] == out[O_SINE + w][i] + .5f * out[O_SUB][i]);
    }
}

void drift_wanders_gently() {
    Run s; s.p[Vco::P_FREQUENCY] = 440; s.p[Vco::P_DRIFT] = 1; s.frames = 48000 * 8;
    const auto out = render(s);
    double lo = 1e9, hi = 0;
    for (size_t at = 0; at + 48000 <= s.frames; at += 48000) {
        Vec part(out[O_SAW].begin() + at, out[O_SAW].begin() + at + 48000);
        const double f = frequency(part, 0);
        lo = std::min(lo, f); hi = std::max(hi, f);
    }
    REQUIRE(hi > lo);  // it moves
    REQUIRE(1200. * std::log2(hi / 440.) < 15.5 && 1200. * std::log2(lo / 440.) > -15.5);
}

void block_size_and_state() {
    Run s; s.p[Vco::P_FREQUENCY] = 777; s.p[Vco::P_WAVE] = 2; s.p[Vco::P_SUB] = .3f;
    s.in[Vco::I_SYNC] = [](size_t i) { return float(std::sin(kTau * 123. * double(i) / kRate)); };
    s.in[Vco::I_LIN_FM] = [](size_t i) { return float(std::sin(kTau * 50. * double(i) / kRate)); };
    s.frames = 9000;
    Run t = s; t.block = 17;
    const auto a = render(s), b = render(t);
    for (int w = 0; w < int(kOuts); ++w) for (size_t i = 0; i < s.frames; ++i) REQUIRE(same_element(a[w][i], b[w][i]));
    // Format 2 round-trips; a fresh instance continues the same phase.
    Inst x; x.run(s);
    const Bytes saved = x.save();
    Inst y; REQUIRE(y.load(saved) == WS2_OK);
    REQUIRE(y.save() == saved);
    Run plain; plain.p[Vco::P_FREQUENCY] = 500; plain.frames = 64;
    Inst x2; x2.run(s); const Bytes saved2 = x2.save(); Inst y2; REQUIRE(y2.load(saved2) == WS2_OK);
    const auto ox = x2.run(plain), oy = y2.run(plain);
    for (size_t i = 1; i < 64; ++i) REQUIRE(ox[O_SINE][i] == oy[O_SINE][i]);  // sample 0 may carry a sync correction
    // Format 1 (version 2's state) still loads: rate, then per voice phase, note frequency, note active.
    Bytes v1; ws2_writer w{sizeof(w), &v1, sink}; ws::Writer out(&w);
    REQUIRE(out.u32(1) && ws2ports::write_double(out, kRate));
    for (int c = 0; c < 16; ++c) REQUIRE(ws2ports::write_double(out, 1.5) && out.f32(0.f) && out.u32(0));
    Inst z; REQUIRE(z.load(v1) == WS2_OK);
    const auto oz = z.run(plain);
    REQUIRE(oz[O_SINE][0] == static_cast<float>(std::sin(1.5)));
    // Hostile bytes are refused.
    Bytes bad = saved; bad.items[0] = 9; REQUIRE(z.load(bad) == WS2_UNSUPPORTED);
    Bytes short_ = saved; short_.resize(20); REQUIRE(z.load(short_) == WS2_INVALID);
}

void hostile_input_stays_bounded() {
    Run s; s.p[Vco::P_FREQUENCY] = 20000; s.p[Vco::P_OCTAVE] = 4; s.p[Vco::P_LIN_FM] = 2; s.p[Vco::P_EXP_FM] = 4;
    s.in[Vco::I_LIN_FM] = [](size_t i) { return i % 3 ? 1e6f : -1e6f; };
    s.in[Vco::I_EXP_FM] = [](size_t i) { return i % 2 ? 50.f : -50.f; };
    s.in[Vco::I_SYNC] = [](size_t i) { return i % 2 ? 1.f : -1.f; };
    s.frames = 4800;
    const auto out = render(s);
    for (int w = 0; w < int(kOuts); ++w) REQUIRE(peak(out[w]) < 4.);
}
} // namespace

int main() {
    version2_sine_is_unchanged();
    every_wave_is_bounded_centred_and_in_tune();
    blep_waves_alias_far_less_than_naive();
    octave_fine_and_exp_fm_move_the_pitch();
    through_zero_fm_runs_backwards();
    hard_sync_locks_to_the_master();
    sub_and_width();
    wave_choice_and_sub_mix_drive_audio();
    drift_wanders_gently();
    block_size_and_state();
    hostile_input_stays_bounded();
    std::puts("abi2_vco_tests: ok");
    return 0;
}

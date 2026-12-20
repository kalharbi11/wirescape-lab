// SPDX-License-Identifier: GPL-3.0-only
// Drum Machine tests: kernel (voices, sequencer, mixer) and the ABI adapter.
// `abi2_drum_machine_tests --render <dir>` also writes listening WAVs (one per voice and a groove).
#include "dsp.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "drum_machine test line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

using namespace drum;
using DM = wsmod::DrumMachine;
using Mod = ws::Module<DM>;
static constexpr double kRate = 48000;

// ------------------------------------------------------------------------------------------- kernel io
struct TestIo {
    std::array<float, kParamCount> p{};
    double bpm = 120;
    uint64_t frame0 = 0;
    const Pattern *pat = nullptr;
    bool connected[kTracks] = {}, overridden[kTracks] = {};
    std::vector<float> trig_in_sig[kTracks];
    int reset_at = -1;
    std::vector<float> out[kTracks], ml, mr, fl, fr, trig[kTracks], acc[kTracks];
    TestIo() { for (uint32_t i = 0; i < kParamCount; ++i) p[i] = kParams[i].initial; }
    void size(uint32_t n) {
        for (uint32_t t = 0; t < kTracks; ++t) { out[t].assign(n, 0); trig[t].assign(n, 0); acc[t].assign(n, 0); }
        ml.assign(n, 0); mr.assign(n, 0); fl.assign(n, 0); fr.assign(n, 0);
    }
    float param(uint32_t i, uint32_t) const { return p[i]; }
    double beat(uint32_t i) const { return double(frame0 + i) * bpm / (60. * kRate); }  // as a playing transport
    bool reset(uint32_t i) const { return int(i) == reset_at; }
    const Pattern *pattern() const { return pat; }
    bool trig_override(uint32_t t) const { return overridden[t]; }
    float trig_in(uint32_t t, uint32_t i) const { return i < trig_in_sig[t].size() ? trig_in_sig[t][i] : 0.f; }
    bool out_connected(uint32_t t) const { return connected[t]; }
    float *track_out(uint32_t t) { return out[t].data(); }
    float *mix_l() { return ml.data(); }
    float *mix_r() { return mr.data(); }
    float *full_l() { return fl.data(); }
    float *full_r() { return fr.data(); }
    float *trig_out(uint32_t t) { return trig[t].data(); }
    float *accent_out(uint32_t t) { return acc[t].data(); }
};

// Runs a machine for `seconds`, keeping every output.
struct Run {
    std::unique_ptr<Machine> m = std::make_unique<Machine>();
    TestIo io;
    std::vector<float> out[kTracks], ml, mr, fl, fr, trig[kTracks], acc[kTracks];
    explicit Run(uint64_t seed = 7) { m->prepare(kRate, seed); }
    void go(double seconds, uint32_t block = 128) {
        const uint64_t total = uint64_t(seconds * kRate);
        for (uint64_t done = 0; done < total;) {
            const uint32_t n = uint32_t(std::min<uint64_t>(block, total - done));
            io.size(n);
            m->process(io, n);
            for (uint32_t t = 0; t < kTracks; ++t) {
                out[t].insert(out[t].end(), io.out[t].begin(), io.out[t].end());
                trig[t].insert(trig[t].end(), io.trig[t].begin(), io.trig[t].end());
                acc[t].insert(acc[t].end(), io.acc[t].begin(), io.acc[t].end());
            }
            ml.insert(ml.end(), io.ml.begin(), io.ml.end()); mr.insert(mr.end(), io.mr.begin(), io.mr.end());
            fl.insert(fl.end(), io.fl.begin(), io.fl.end()); fr.insert(fr.end(), io.fr.begin(), io.fr.end());
            io.frame0 += n; done += n; io.reset_at = -1;
        }
    }
};
static std::vector<size_t> edges(const std::vector<float> &x) {
    std::vector<size_t> e;
    for (size_t i = 0; i < x.size(); ++i) if (x[i] > 0.5f && (i == 0 || x[i - 1] <= 0.5f)) e.push_back(i);
    return e;
}
static bool near(size_t at, double expected, double tol) { return std::fabs(double(at) - expected) <= tol; }
static float peak(const std::vector<float> &x, size_t from = 0, size_t to = SIZE_MAX) {
    float p = 0;
    for (size_t i = from; i < std::min(to, x.size()); ++i) p = std::max(p, std::fabs(x[i]));
    return p;
}
static bool finite(const std::vector<float> &x) {
    for (float v : x) if (!std::isfinite(v)) return false;
    return true;
}
static std::unique_ptr<Pattern> pattern() {
    auto p = std::make_unique<Pattern>();
    std::memset(p.get(), 0, sizeof(Pattern));
    for (auto &t : p->tracks) { t.length = 16; t.speed = kSpeed16; t.count = 0; }
    return p;
}
static Step &on(Pattern &p, uint32_t t, uint32_t i) {
    auto &tp = p.tracks[t];
    tp.count = std::max(tp.count, i + 1);
    for (uint32_t k = 0; k < tp.count; ++k) if (!tp.steps[k].ratchet) { tp.steps[k].ratchet = 1; tp.steps[k].probability = 100; }
    tp.steps[i].on = 1;
    return tp.steps[i];
}
static constexpr double kStep = kRate * 60. / 120. / 4.;  // samples per 16th at 120 BPM

// ------------------------------------------------------------------------------------------- voices
static std::vector<float> render_voice(Kind k, Hit h, double seconds, bool *ended = nullptr) {
    Voice v;
    v.prepare(float(kRate));
    v.trigger(k, h);
    std::vector<float> y(size_t(seconds * kRate));
    for (auto &s : y) s = v.tick();
    if (ended) *ended = !v.active();
    return y;
}
static Hit default_hit(Kind k) {
    Hit h;
    switch (k) {
        case Kind::Kick: h.decay = 0.5f; break;
        case Kind::Snare: h.decay = 0.25f; break;
        case Kind::Clap: h.decay = 0.3f; break;
        case Kind::ClosedHat: h.decay = 0.05f; h.tone = 0.6f; break;
        case Kind::OpenHat: h.decay = 0.4f; h.tone = 0.6f; break;
        case Kind::Cymbal: h.decay = 1.5f; break;
        case Kind::Rim: case Kind::Clave: h.decay = 0.08f; break;
        default: h.decay = 0.4f; break;
    }
    return h;
}
static void voices_finite_bounded_nonsilent() {
    for (uint32_t k = 0; k <= uint32_t(Kind::Metal); ++k) {
        const Kind kind = Kind(k);
        // Defaults and the extremes of every knob.
        for (int variant = 0; variant < 3; ++variant) {
            Hit h = default_hit(kind);
            if (variant == 1) { h.tune = 24; h.tone = 1; h.attack = 1; h.sweep = 1; h.snappy = 1; h.accent = 1; h.gain = 1.6f; }
            if (variant == 2) { h.tune = -24; h.tone = 0; h.attack = 0; h.sweep = 0; h.snappy = 0; h.decay *= 4; }
            bool ended = false;
            const auto y = render_voice(kind, h, 10.0, &ended);
            CHECK(finite(y));
            CHECK(peak(y) < 4.f);
            CHECK(peak(y) > (variant == 2 ? 0.01f : 0.05f));
            CHECK(ended);  // every voice dies away (and stops costing CPU)
        }
    }
    // Every model through the model parameter.
    for (uint32_t m = 0; m < kModelCount; ++m) CHECK(model_kind(m) == Kind(uint32_t(Kind::Tom) + m));
    CHECK(model_kind(99) == Kind::Metal);
}
static void hats_band_limited() {
    // Energy far above the bank's band-pass stays small: polyBLEP keeps fold-back down. Compare the
    // closed hat's level in a low band (below 2 kHz, where only aliases and the filter skirt live)
    // against its total; a naive square bank measures several times higher here.
    Hit h = default_hit(Kind::OpenHat);
    h.tune = 24;
    const auto y = render_voice(Kind::OpenHat, h, 0.3);
    Svf lp; lp.set(1500.f, 0.707f, float(kRate));
    double low = 0, all = 0;
    for (float v : y) { const float l = lp.lp(v); low += double(l) * l; all += double(v) * v; }
    CHECK(all > 0 && low / all < 0.02);
}
static void choke() {
    Voice oh;
    oh.prepare(float(kRate));
    oh.trigger(Kind::OpenHat, default_hit(Kind::OpenHat));
    float before = 0;
    for (int i = 0; i < 2400; ++i) before = std::max(before, std::fabs(oh.tick()));
    oh.choke();
    float after = 0;
    for (int i = 0; i < 960; ++i) oh.tick();          // 20 ms later
    for (int i = 0; i < 480; ++i) after = std::max(after, std::fabs(oh.tick()));
    CHECK(before > 0.05f && after < before * 0.01f);
    // Through the machine: a closed hat cuts a ringing open hat.
    auto p = pattern();
    on(*p, kOpenHat, 0);
    on(*p, kClosedHat, 2);
    Run with; with.io.pat = p.get(); with.io.p[kTrackBase[kOpenHat] + kCommon + 1] = 2.f; with.go(0.5);
    auto q = pattern();
    on(*q, kOpenHat, 0);
    Run without; without.io.pat = q.get(); without.io.p[kTrackBase[kOpenHat] + kCommon + 1] = 2.f; without.go(0.5);
    const size_t at = size_t(2 * kStep) + 1440;  // 30 ms after the closed hat
    CHECK(peak(without.out[kOpenHat], at, at + 4800) > 0.02f);
    CHECK(peak(with.out[kOpenHat], at, at + 4800) < 0.001f);
}

// ------------------------------------------------------------------------------------------- sequencer
static void steps_play_on_time() {
    auto p = pattern();
    on(*p, kKick, 0); on(*p, kKick, 4); on(*p, kKick, 8); on(*p, kKick, 12);
    Run r; r.io.pat = p.get(); r.go(2.0);
    const auto e = edges(r.trig[kKick]);
    CHECK(e.size() == 4);  // 2 s = 16 steps at 120 BPM
    for (size_t i = 0; i < 4; ++i) CHECK(near(e[i], 4 * i * kStep, 1));
    CHECK(peak(r.out[kKick]) > 0.3f && finite(r.out[kKick]) && finite(r.ml) && finite(r.fr));
    // Trigger pulses are at least 1 ms.
    size_t len = 0;
    for (size_t i = e[0]; i < r.trig[kKick].size() && r.trig[kKick][i] > 0.5f; ++i) ++len;
    CHECK(len >= 48 && len < 200);
}
static void swing_and_nudge() {
    auto p = pattern();
    on(*p, kSnare, 0); on(*p, kSnare, 1);
    on(*p, kClap, 2).nudge = -50; on(*p, kClap, 4).nudge = 25;
    Run r; r.io.pat = p.get(); r.io.p[kTrackBase[kSnare] + cSwing] = 1.f;  // 75 %
    r.go(0.6);
    const auto s = edges(r.trig[kSnare]);
    CHECK(s.size() >= 2 && near(s[1], 1.5 * kStep, 1));
    const auto c = edges(r.trig[kClap]);
    CHECK(c.size() == 2);
    CHECK(near(c[0], 1.5 * kStep, 1));
    CHECK(near(c[1], 4.25 * kStep, 1));
    // Swing 0: the odd step is straight.
    Run straight; straight.io.pat = p.get(); straight.go(0.3);
    const auto s0 = edges(straight.trig[kSnare]);
    CHECK(near(s0[1], kStep, 1));
}
static void ratchets() {
    for (uint8_t n = 1; n <= 4; ++n) {
        auto p = pattern();
        on(*p, kClosedHat, 0).ratchet = n;
        Run r; r.io.pat = p.get(); r.go(0.12);  // < one step (125 ms)
        const auto e = edges(r.trig[kClosedHat]);
        CHECK(e.size() == n);
        for (size_t i = 0; i < e.size(); ++i)
            CHECK(near(e[i], i * kStep / n, 2));
    }
}
static void conditions_and_probability() {
    for (uint64_t loop = 0; loop < 8; ++loop) {
        CHECK(condition_passes(kAlways, loop));
        CHECK(condition_passes(k1of2, loop) == (loop % 2 == 0));
        CHECK(condition_passes(k2of2, loop) == (loop % 2 == 1));
        CHECK(condition_passes(k3of4, loop) == (loop % 4 == 2));
        CHECK(condition_passes(kFirst, loop) == (loop == 0));
        CHECK(condition_passes(kNotFirst, loop) == (loop != 0));
    }
    // A one-step track with 1:4 plays on loops 0, 4, 8...; with First only once.
    auto p = pattern();
    p->tracks[kKick].length = 1; on(*p, kKick, 0).condition = k1of4;
    p->tracks[kSnare].length = 1; on(*p, kSnare, 0).condition = kFirst;
    p->tracks[kClap].length = 1; on(*p, kClap, 0).probability = 50;
    Run r; r.io.pat = p.get(); r.go(2.0);  // 16 steps
    CHECK(edges(r.trig[kKick]).size() == 4);
    CHECK(edges(r.trig[kSnare]).size() == 1);
    const size_t claps = edges(r.trig[kClap]).size();
    CHECK(claps >= 3 && claps <= 13);
    // Probability is counter-keyed: same seed, same result; another seed, another pattern.
    Run again; again.io.pat = p.get(); again.go(2.0);
    CHECK(edges(again.trig[kClap]) == edges(r.trig[kClap]));
    Run other; other.io.pat = p.get(); other.io.p[pSeed] = 999; other.go(2.0);
    Run other2; other2.io.pat = p.get(); other2.io.p[pSeed] = 1234; other2.go(2.0);
    CHECK(edges(other.trig[kClap]) != edges(r.trig[kClap]) || edges(other2.trig[kClap]) != edges(r.trig[kClap]));
}
static void locks_apply_to_one_hit() {
    auto p = pattern();
    Step &s = on(*p, kKick, 0);
    s.lock_mask = 1u << 3 | 1u << 0;   // Tune (slot 3) and Level (slot 0)
    s.locks[3] = 12.f; s.locks[0] = 0.2f;
    on(*p, kKick, 4);
    Run r; r.io.pat = p.get();
    r.go(2 * kStep / kRate);
    CHECK(r.m->played(kKick) == 1 && std::fabs(r.m->last_hit(kKick).tune - 12.f) < 0.1f);
    const float locked_peak = peak(r.out[kKick]);
    r.go(4 * kStep / kRate);
    CHECK(r.m->played(kKick) == 2 && std::fabs(r.m->last_hit(kKick).tune) < 0.1f);
    const float free_peak = peak(r.out[kKick], size_t(4 * kStep), size_t(6 * kStep));
    CHECK(locked_peak < 0.3f && free_peak > 0.5f);  // level 0.2 then the 0.75 knob
    // Model locks switch the model for one step.
    auto q = pattern();
    Step &m = on(*q, kModel1, 0);
    m.lock_mask = 1u << 3; m.locks[3] = 3;  // Cowbell
    Run rm; rm.io.pat = q.get(); rm.go(0.05);
    CHECK(rm.m->voice(kModel1).kind() == Kind::Cowbell);
}
static void determinism_and_random() {
    auto p = pattern();
    for (uint32_t i = 0; i < 16; ++i) on(*p, kClosedHat, i);
    Run a; a.io.pat = p.get(); a.io.p[kTrackBase[kClosedHat] + cRandom] = 1.f; a.go(1.0);
    Run b; b.io.pat = p.get(); b.io.p[kTrackBase[kClosedHat] + cRandom] = 1.f; b.go(1.0, 37);  // other block size
    CHECK(a.fl == b.fl && a.out[kClosedHat] == b.out[kClosedHat]);
    Run c; c.io.pat = p.get(); c.io.p[kTrackBase[kClosedHat] + cRandom] = 1.f; c.io.p[pSeed] = 4321; c.go(1.0);
    CHECK(c.fl != a.fl);
    // Random spreads hit levels: peaks per step vary by several dB.
    float lo = 10, hi = 0;
    for (uint32_t i = 0; i < 8; ++i) {
        const float pk = peak(a.out[kClosedHat], size_t(i * kStep), size_t((i + 1) * kStep));
        lo = std::min(lo, pk); hi = std::max(hi, pk);
    }
    CHECK(hi / lo > 1.4f);
}
static void accent_out_and_level() {
    auto p = pattern();
    on(*p, kSnare, 0).accent = 1;
    on(*p, kSnare, 4);
    Run r; r.io.pat = p.get(); r.go(8 * kStep / kRate);
    CHECK(r.acc[kSnare][size_t(2 * kStep)] == 1.f && r.acc[kSnare][size_t(6 * kStep)] == 0.f);
    const float a = peak(r.out[kSnare], 0, size_t(4 * kStep)), n = peak(r.out[kSnare], size_t(4 * kStep));
    CHECK(a > n * 1.1f);
}
static void mix_minus_patched() {
    auto p = pattern();
    on(*p, kKick, 0); on(*p, kSnare, 2);
    Run r; r.io.pat = p.get(); r.io.connected[kKick] = true; r.go(0.4);
    const size_t k_end = size_t(2 * kStep);
    CHECK(peak(r.ml, 0, k_end) < 1e-6f && peak(r.fl, 0, k_end) > 0.1f);   // kick left Mix, still in Full
    CHECK(peak(r.ml, k_end) > 0.05f);                                     // snare still in Mix
    Run on_; on_.io.pat = p.get(); on_.io.connected[kKick] = true; on_.io.p[kTrackBase[kKick] + cMix] = kMixOn; on_.go(0.1);
    CHECK(peak(on_.ml) > 0.1f);
    Run off; off.io.pat = p.get(); off.io.p[kTrackBase[kKick] + cMix] = kMixOff; off.go(0.1);
    CHECK(peak(off.ml) < 1e-6f && peak(off.fl) > 0.1f);
    // A cable added mid-hit fades the track out of Mix over a few ms, no step.
    Run fade; fade.io.pat = p.get(); fade.go(0.05);
    fade.io.connected[kKick] = true; fade.go(0.02);
    const size_t at = size_t(0.05 * kRate);
    float jump = 0;
    for (size_t i = at; i < at + 600; ++i) jump = std::max(jump, std::fabs(fade.ml[i] - fade.ml[i - 1]));
    CHECK(peak(fade.ml, at + 300, at + 960) < 1e-6f);
    CHECK(jump < 0.1f);
}
static void mute_input_override_reset() {
    auto p = pattern();
    on(*p, kKick, 0); on(*p, kSnare, 0);
    Run r; r.io.pat = p.get(); r.io.p[kTrackBase[kSnare] + cMute] = 1.f;
    r.io.overridden[kKick] = true;
    r.io.trig_in_sig[kKick].assign(128, 0.f);
    for (uint32_t i = 64; i < 100; ++i) r.io.trig_in_sig[kKick][i] = 1.f;
    r.go(0.003);
    r.io.trig_in_sig[kKick].clear();
    r.go(0.6);
    CHECK(edges(r.trig[kSnare]).empty() && peak(r.out[kSnare]) == 0.f);   // muted
    const auto k = edges(r.trig[kKick]);
    CHECK(k.size() == 1 && k[0] == 64);                                    // the input, not step 0
    CHECK(peak(r.out[kKick]) > 0.3f);
}
static void lfo_and_speed() {
    CHECK(Machine::lfo_value(0, 4) == 0.f);
    CHECK(std::fabs(Machine::lfo_value(1, 4) - 1.f) < 1e-6f);   // a quarter of a bar
    CHECK(std::fabs(Machine::lfo_value(3, 4) + 1.f) < 1e-6f);
    // LFO to pan moves the kick across the stereo field.
    auto p = pattern();
    for (uint32_t i = 0; i < 16; i += 2) on(*p, kKick, i);
    Run r; r.io.pat = p.get();
    r.io.p[kTrackBase[kKick] + cLfoDepth] = 1.f; r.io.p[kTrackBase[kKick] + cLfoDest] = dPan;
    r.io.p[kTrackBase[kKick] + cLfoRate] = 4;  // one bar
    r.go(2.0);
    const size_t q = size_t(4 * kStep);  // beat 1: LFO at +1, pan right
    CHECK(peak(r.fr, q, q + 2000) > 3 * peak(r.fl, q, q + 2000));
    // Per-track speed: 1/8 plays half as often as 1/16.
    auto s = pattern();
    for (uint32_t i = 0; i < 16; ++i) { on(*s, kKick, i); on(*s, kSnare, i); }
    s->tracks[kSnare].speed = kSpeed8;
    Run v; v.io.pat = s.get(); v.go(1.0);
    CHECK(edges(v.trig[kKick]).size() == 2 * edges(v.trig[kSnare]).size());
}

// ------------------------------------------------------------------------------------------- adapter
struct Fixture {
    static constexpr uint32_t frames = 256, chans = 8;
    const ws2_descriptor *d = Mod::descriptor();
    struct Pool { alignas(64) unsigned char bytes[1 << 20]; size_t used = 0; };
    std::unique_ptr<Pool> pool = std::make_unique<Pool>();
    void *state = nullptr;
    ws2_host host{};
    ws2_config config{};
    std::vector<float> storage;
    std::vector<const float *> ip, pp;
    std::vector<float *> op;
    std::vector<ws2_signal> ins, pars;
    std::vector<ws2_signal_out> outs;
    std::unique_ptr<Pattern> pat = pattern();
    ws2_data slot{};
    ws2_transport transport{sizeof(ws2_transport), WS2_PLAYING, 120, 0, 0, 4, 4, 0, 0};
    ws2_process proc{};
    uint32_t max_channels;
    static void *WS2_CALL alloc(void *ctx, size_t bytes, size_t align, uint32_t) {
        auto &p = *static_cast<Pool *>(ctx);
        p.used = (p.used + align - 1) & ~(align - 1);
        if (p.used + bytes > sizeof(p.bytes)) return nullptr;
        void *r = p.bytes + p.used; p.used += bytes; return r;
    }
    float *buf(size_t i) { return storage.data() + i * frames; }
    explicit Fixture(uint32_t max_ch = 16) : max_channels(max_ch) {
        host = {sizeof(host), pool.get(), alloc};
        config = {sizeof(config), kRate, frames, max_channels, 42, nullptr, 0};
        state = d->create(&host);
        CHECK(state && d->prepare(state, &config, &host) == WS2_OK);
        const uint32_t ni = d->input_count, no = d->output_count, np = d->param_count;
        storage.assign(size_t(ni + np + no) * max_channels * frames, 0.f);
        ip.resize(size_t(ni) * max_channels); pp.resize(np); op.resize(size_t(no) * max_channels);
        size_t at = 0;
        for (uint32_t i = 0; i < ni; ++i) for (uint32_t c = 0; c < max_channels; ++c) ip[i * max_channels + c] = buf(at++);
        for (uint32_t i = 0; i < np; ++i) { pp[i] = buf(at); buf(at++)[0] = d->params[i].initial; }
        for (uint32_t i = 0; i < no; ++i) for (uint32_t c = 0; c < max_channels; ++c) op[i * max_channels + c] = buf(at++);
        ins.resize(ni); pars.resize(np); outs.resize(no);
        for (uint32_t i = 0; i < ni; ++i) ins[i] = {sizeof(ws2_signal), &ip[i * max_channels], 0, WS2_CONSTANT};
        for (uint32_t i = 0; i < np; ++i) pars[i] = {sizeof(ws2_signal), &pp[i], 1, WS2_CONSTANT};
        for (uint32_t i = 0; i < no; ++i) outs[i] = {sizeof(ws2_signal_out), &op[i * max_channels], 1, 0, max_channels};
        slot = {sizeof(ws2_data), pat.get(), uint32_t(sizeof(Pattern)), 1};
        proc.struct_size = sizeof(proc);
        proc.frames = frames; proc.channels = 1; proc.sample_rate = kRate;
        proc.input_count = ni; proc.output_count = no; proc.param_count = np;
        proc.inputs = ins.data(); proc.outputs = outs.data(); proc.params = pars.data();
        proc.events = {sizeof(ws2_event_list), 0, nullptr};
        proc.transport = &transport;
        proc.data_count = 1; proc.data = &slot;
    }
    ~Fixture() { d->destroy(state); }
    void set(const char *id, float v) {
        for (uint32_t i = 0; i < d->param_count; ++i) if (!std::strcmp(d->params[i].id, id)) { buf(size_t(d->input_count) * max_channels + i)[0] = v; return; }
        CHECK(!"unknown param");
    }
    uint32_t out_index(const char *id) const {
        for (uint32_t i = 0; i < d->output_count; ++i) if (!std::strcmp(d->outputs[i].id, id)) return i;
        CHECK(!"unknown output"); return 0;
    }
    const float *out(const char *id, uint32_t ch = 0) { return op[out_index(id) * max_channels + ch]; }
    void run() {
        CHECK(d->process(state, &proc) == WS2_OK);
        proc.frame_position += frames;
        transport.beat += frames * 120. / 60. / kRate;
    }
};
static void descriptor() {
    const auto *d = Mod::descriptor();
    CHECK(std::string(d->id) == "essentials.drum_machine" && d->version == 1);
    CHECK(d->param_count == 114 && d->input_count == 3 && d->output_count == 14);
    CHECK(d->data_slot_count == 1 && std::string(d->data_slots[0].id) == "pattern");
    CHECK(d->data_slots[0].bytes == sizeof(Pattern) && sizeof(Pattern) <= WS2_MAX_DATA_BYTES);
    const char *suffix[] = {"level", "pan", "drive", "random", "swing", "mute", "mix", "lfo_rate", "lfo_depth", "lfo_dest"};
    for (uint32_t t = 0; t < kTracks; ++t)
        for (uint32_t c = 0; c < kCommon; ++c)
            CHECK(std::string(d->params[kTrackBase[t] + c].id) == std::string(kTrackIds[t]) + "_" + suffix[c]);
    const char *sound[] = {"kick_tune", "kick_decay", "kick_attack", "kick_tone", "kick_sweep", "snare_tune", "snare_decay",
                           "snare_tone", "snare_snappy", "clap_decay", "clap_tone", "ch_tune", "ch_decay", "ch_tone",
                           "oh_tune", "oh_decay", "oh_tone", "cym_tune", "cym_decay", "cym_tone", "m1_model", "m1_tune",
                           "m1_decay", "m1_tone", "m1_sweep", "m2_model", "m2_tune", "m2_decay", "m2_tone", "m2_sweep"};
    uint32_t k = 0;
    for (uint32_t t = 0; t < kTracks; ++t)
        for (uint32_t i = 0; i < kSoundCount[t]; ++i) CHECK(std::string(d->params[kTrackBase[t] + kCommon + i].id) == sound[k++]);
    CHECK(std::string(d->params[110].id) == "level" && std::string(d->params[113].id) == "seed");
    for (uint32_t i = 0; i < d->param_count; ++i) {
        const auto &p = d->params[i];
        CHECK((p.flags & WS2_MODULATABLE) && (p.flags & WS2_AUTOMATABLE) && p.legacy_index == i);
        CHECK(p.initial >= p.minimum && p.initial <= p.maximum);
        if (p.option_count) CHECK((p.flags & WS2_STEPPED) && p.maximum == float(p.option_count - 1) && p.minimum == 0);
    }
    CHECK(d->params[kTrackBase[kModel2] + kCommon].initial == 2);  // M2 = Rim
    CHECK(std::string(d->outputs[8].stereo_pair) == "mix" && std::string(d->outputs[10].stereo_pair) == "full");
}
static void adapter_process() {
    auto f = std::make_unique<Fixture>();
    on(*f->pat, kKick, 0); on(*f->pat, kClosedHat, 2); on(*f->pat, kSnare, 4).accent = 1;
    f->slot.serial = 2;
    float mix = 0, full = 0, kick = 0, trig = 0, acc = 0;
    {
        allocation_watch::Scope watch;
        for (int b = 0; b < 120; ++b) {
            f->run();
            for (uint32_t i = 0; i < Fixture::frames; ++i) {
                mix = std::max(mix, std::fabs(f->out("mix_l")[i]));
                full = std::max(full, std::fabs(f->out("full_r")[i]));
                kick = std::max(kick, std::fabs(f->out("kick")[i]));
                trig = std::max(trig, f->out("trigs", kKick)[i]);
                acc = std::max(acc, f->out("accents", kSnare)[i]);
            }
        }
        CHECK(watch.allocations() == 0);
    }
    CHECK(mix > 0.1f && full > 0.1f && kick > 0.3f && trig == 1.f && acc == 1.f);
    CHECK(f->outs[f->out_index("trigs")].channels == 8 && f->outs[f->out_index("kick")].channels == 1);
    // A cable on the kick output (WS2_CONNECTED) takes the kick out of Mix (Auto).
    auto g = std::make_unique<Fixture>();
    on(*g->pat, kKick, 0);
    g->outs[g->out_index("kick")].flags = WS2_CONNECTED;
    float gm = 0, gf = 0;
    for (int b = 0; b < 10; ++b) {
        g->outs[g->out_index("kick")].flags |= WS2_CONNECTED;
        g->run();
        for (uint32_t i = 0; i < Fixture::frames; ++i) { gm = std::max(gm, std::fabs(g->out("mix_l")[i])); gf = std::max(gf, std::fabs(g->out("full_l")[i])); }
    }
    CHECK(gm < 1e-6f && gf > 0.1f);
    // One channel available: trigger outputs carry one channel, nothing breaks.
    auto h = std::make_unique<Fixture>(1);
    on(*h->pat, kKick, 0);
    for (int b = 0; b < 4; ++b) h->run();
    CHECK(h->outs[h->out_index("trigs")].channels == 1);
    // The Trigs input overrides a track: a patched channel 1 plays the snare with an empty pattern.
    auto in = std::make_unique<Fixture>();
    in->ins[DM::iTrigs] = {sizeof(ws2_signal), &in->ip[DM::iTrigs * in->max_channels], 2, WS2_CONNECTED};
    float *ch1 = const_cast<float *>(in->ip[DM::iTrigs * in->max_channels + 1]);
    for (uint32_t i = 10; i < 50; ++i) ch1[i] = 1.f;
    in->run();
    std::fill_n(ch1, Fixture::frames, 0.f);
    float snare = 0;
    for (int b = 0; b < 4; ++b) { in->run(); for (uint32_t i = 0; i < Fixture::frames; ++i) snare = std::max(snare, std::fabs(in->out("snare")[i])); }
    CHECK(snare > 0.1f);
}
// The pane's readouts: step playing, hit count, LFO value and the beat count, packed per track.
static void adapter_readouts() {
    const auto *d = Mod::descriptor();
    CHECK(d->readout_count == 8 && std::string(d->readouts[0].id) == "kick" && std::string(d->readouts[7].id) == "m2");
    auto f = std::make_unique<Fixture>();
    float slots[8] = {};
    f->proc.readout_count = 8; f->proc.readouts = slots;
    on(*f->pat, kKick, 0); on(*f->pat, kKick, 4);
    f->pat->tracks[kSnare].length = 3;
    f->set("ch_lfo_depth", 1.f);
    f->set("ch_lfo_rate", 4.f);  // one bar
    auto field = [&](uint32_t t, uint32_t shift, uint32_t bits) { return (uint32_t(slots[t]) >> shift) & ((1u << bits) - 1u); };
    // 120 BPM at 48 kHz: a beat is 24000 frames; run until just past beat 1.
    const int blocks = int(24320 / Fixture::frames);
    for (int b = 0; b < blocks; ++b) f->run();
    CHECK(field(kKick, 0, 7) == 5);                      // the kick plays step index 4 (shown as 5)
    CHECK(field(kKick, 7, 3) == 2);                      // two kick hits so far
    CHECK(field(kSnare, 0, 7) == 4 % 3 + 1);             // a 3-step track wraps
    CHECK(field(kClap, 7, 3) == 0);
    CHECK(field(kClap, 18, 6) == uint32_t(std::fmod((blocks * double(Fixture::frames) - 1) / 24000.0, 1.0) * 64));
    CHECK(field(kKick, 10, 8) == 127);                   // depth 0: LFO value 0
    const float lfo = Machine::lfo_value(((blocks - 1) * double(Fixture::frames) + Fixture::frames - 1) / 24000.0, 4);
    CHECK(std::abs(int(field(kClosedHat, 10, 8)) - int(std::lround((lfo + 1) * 127))) <= 1);
    CHECK(field(kKick, 18, 6) == 1 && field(kSnare, 18, 6) == 0);  // beat 1
    for (float v : slots) CHECK(v >= 0 && v <= 16777215.f && v == std::floor(v));
    // Stopped transport: no step is shown.
    f->transport.flags = 0;
    f->run();
    CHECK(field(kKick, 0, 7) == 0 && field(kKick, 7, 3) == 2);
}
static void adapter_reset() {
    auto f = std::make_unique<Fixture>();
    on(*f->pat, kKick, 0);
    for (int b = 0; b < 30; ++b) f->run();          // well into the bar
    float *reset = const_cast<float *>(f->ip[DM::iReset * f->max_channels]);
    f->ins[DM::iReset] = {sizeof(ws2_signal), &f->ip[DM::iReset * f->max_channels], 1, WS2_CONNECTED};
    for (uint32_t i = 100; i < 140; ++i) reset[i] = 1.f;
    f->run();
    const float *trig = f->out("trigs", kKick);
    CHECK(trig[99] == 0.f && trig[100] == 1.f);     // step 0 plays again on the reset edge
}
static void adapter_state() {
    auto f = std::make_unique<Fixture>();
    for (uint32_t i = 0; i < 16; ++i) on(*f->pat, kClosedHat, i);
    for (int b = 0; b < 20; ++b) f->run();
    std::vector<uint8_t> bytes;
    ws2_writer w{sizeof(w), &bytes, [](void *ctx, const void *data, uint32_t n) {
        auto &v = *static_cast<std::vector<uint8_t> *>(ctx);
        v.insert(v.end(), static_cast<const uint8_t *>(data), static_cast<const uint8_t *>(data) + n);
        return int(WS2_OK); }};
    CHECK(f->d->save_state(f->state, &w) == WS2_OK && !bytes.empty());
    auto g = std::make_unique<Fixture>();
    struct Cursor { const std::vector<uint8_t> *v; size_t at; } cur{&bytes, 0};
    ws2_reader r{sizeof(r), &cur, [](void *ctx, void *data, uint32_t n) {
        auto &c = *static_cast<Cursor *>(ctx);
        if (c.at + n > c.v->size()) return int(WS2_INVALID);
        std::memcpy(data, c.v->data() + c.at, n); c.at += n; return int(WS2_OK); }, uint32_t(bytes.size())};
    CHECK(g->d->load_state(g->state, &r) == WS2_OK);
    // A truncated state is refused.
    std::vector<uint8_t> half(bytes.begin(), bytes.begin() + bytes.size() / 2);
    Cursor hc{&half, 0};
    ws2_reader hr{sizeof(hr), &hc, r.read, uint32_t(half.size())};
    auto h = std::make_unique<Fixture>();
    CHECK(h->d->load_state(h->state, &hr) != WS2_OK);
}

// ------------------------------------------------------------------------------------------- renders
static void write_wav(const std::string &path, const std::vector<float> &l, const std::vector<float> *r = nullptr) {
    FILE *f = std::fopen(path.c_str(), "wb");
    CHECK(f);
    const uint32_t ch = r ? 2 : 1, n = uint32_t(l.size()), bytes = n * ch * 2, rate = uint32_t(kRate);
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(uint16_t(ch)); u32(rate); u32(rate * ch * 2); u16(uint16_t(ch * 2)); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    for (uint32_t i = 0; i < n; ++i)
        for (uint32_t c = 0; c < ch; ++c) {
            const float v = c ? (*r)[i] : l[i];
            const int16_t s = int16_t(std::lround(std::clamp(v, -1.f, 1.f) * 32767.f));
            std::fwrite(&s, 2, 1, f);
        }
    std::fclose(f);
}
static void render(const std::string &dir) {
    const char *names[] = {"01-kick", "02-snare", "03-clap", "04-closed-hat", "05-open-hat", "06-cymbal", "07-tom",
                           "08-conga", "09-rim", "10-cowbell", "11-clave", "12-fm", "13-metal"};
    for (uint32_t k = 0; k <= uint32_t(Kind::Metal); ++k) {
        std::vector<float> all;
        // Three hits: default, accented, then a darker/lower one, 0.1 s gaps.
        for (int v = 0; v < 3; ++v) {
            Hit h = default_hit(Kind(k));
            if (v == 1) { h.accent = 1; h.gain = 1.6f; }
            if (v == 2) { h.tune = -5; h.tone = 0.25f; }
            const double len = std::min(2.5, std::max(0.35, double(h.decay) * 1.3));
            auto y = render_voice(Kind(k), h, len);
            for (auto &s : y) s *= 0.5f;
            all.insert(all.end(), y.begin(), y.end());
            all.insert(all.end(), size_t(0.1 * kRate), 0.f);
        }
        write_wav(dir + "/" + names[k] + ".wav", all);
    }
    // A two-bar groove through the machine (the same pattern as demos/basic-beat.json).
    auto p = pattern();
    for (uint32_t i = 0; i < 16; i += 4) on(*p, kKick, i);
    on(*p, kKick, 14).probability = 60;
    on(*p, kSnare, 4).accent = 1; on(*p, kSnare, 12).accent = 1;
    on(*p, kClap, 12);
    for (uint32_t i = 0; i < 16; ++i) if (i % 4 != 2) on(*p, kClosedHat, i);
    on(*p, kClosedHat, 15).ratchet = 2;
    on(*p, kOpenHat, 2); on(*p, kOpenHat, 6); on(*p, kOpenHat, 10); on(*p, kOpenHat, 14);
    on(*p, kModel2, 3); on(*p, kModel2, 11).condition = k2of2; on(*p, kModel2, 7);
    Step &t = on(*p, kModel1, 13); t.lock_mask = 1u << 4; t.locks[4] = 5;
    on(*p, kModel1, 15);
    on(*p, kCymbal, 0).condition = kFirst;
    Run r;
    r.io.pat = p.get();
    r.io.p[kTrackBase[kClosedHat] + cRandom] = 0.6f;
    for (uint32_t tr = 0; tr < kTracks; ++tr) r.io.p[kTrackBase[tr] + cSwing] = 0.15f;
    r.io.p[kTrackBase[kClosedHat] + cLfoDepth] = 0.8f;
    r.go(4 * 2.0 + 1.0);
    write_wav(dir + "/20-groove-120.wav", r.fl, &r.fr);
    std::printf("rendered WAVs to %s\n", dir.c_str());
}

// Worst case CPU: every track plays every 16th (hats ratcheted x4, long decays, LFOs on, drive on),
// 48 kHz, 128-frame blocks, 20 s. Prints the mean and worst block as a share of the block period.
static void bench() {
    auto p = pattern();
    for (uint32_t t = 0; t < kTracks; ++t)
        for (uint32_t i = 0; i < 16; ++i) { Step &s = on(*p, t, i); s.ratchet = (t == kClosedHat || t == kOpenHat) ? 4 : 1; s.accent = i % 4 == 0; }
    Run r;
    r.io.pat = p.get();
    for (uint32_t t = 0; t < kTracks; ++t) {
        const uint32_t b = kTrackBase[t];
        r.io.p[b + cDrive] = 0.5f; r.io.p[b + cRandom] = 0.5f; r.io.p[b + cLfoDepth] = 0.7f; r.io.p[b + cLfoDest] = dPan;
        if (const uint32_t d = sound_param(t, sDecay); d != UINT32_MAX) r.io.p[d] = kParams[d].maximum;
    }
    r.io.p[kTrackBase[kModel2] + kCommon] = 6;  // Metal: the costliest model
    const uint32_t block = 128, blocks = uint32_t(20 * kRate / block);
    double total = 0, worst = 0;
    r.io.size(block);
    for (uint32_t k = 0; k < blocks; ++k) {
        const auto a = std::chrono::steady_clock::now();
        r.m->process(r.io, block);
        const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - a).count();
        r.io.frame0 += block;
        total += ns; worst = std::max(worst, ns);
    }
    const double period = 1e9 * block / kRate;
    std::printf("drum_machine bench: one instance, all 8 tracks every 16th: mean %.1f us/block (%.2f %% of real time), "
                "worst %.1f us (%.1f %%)\n", total / blocks / 1e3, 100 * total / blocks / period, worst / 1e3, 100 * worst / period);
}

int main(int argc, char **argv) {
    if (argc == 3 && std::string(argv[1]) == "--render") { render(argv[2]); return 0; }
    if (argc == 2 && std::string(argv[1]) == "--bench") { bench(); return 0; }
    voices_finite_bounded_nonsilent();
    hats_band_limited();
    choke();
    steps_play_on_time();
    swing_and_nudge();
    ratchets();
    conditions_and_probability();
    locks_apply_to_one_hit();
    determinism_and_random();
    accent_out_and_level();
    mix_minus_patched();
    mute_input_override_reset();
    lfo_and_speed();
    descriptor();
    adapter_process();
    adapter_readouts();
    adapter_reset();
    adapter_state();
    std::puts("drum_machine tests passed");
    return 0;
}

// SPDX-License-Identifier: GPL-3.0-only
// essentials.shape_lfo (workshop brief H) tests, as Random's: plain asserts, the allocation watch, no
// devices. Shapes, sync timing against the transport, free rate, Sync/Hz switching, random steps (loop,
// change, seeds, levels, smooth), step pulses, readouts and their packing, state, extremes.
#include "dsp.h"
#include "test_fixture.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

using Mod = ws::Module<wsmod::ShapeLfo>;
using namespace wsmod::shape_lfo;

enum P : uint32_t { SHAPE, SYNC, DIVISION, RATE, DEPTH, OFFSET, PHASE, SKEW, STEPS, CHANGE, LEVELS, SEED, PPQ, SLOW };
static bool near(double a, double b, double tol = 1e-5) { return std::abs(a - b) <= tol; }

// ---- pure functions
static void shapes() {
    const double ps[4] = {0, .25, .5, .75};
    const float sine[4] = {0, 1, 0, -1}, ramp_up[4] = {-1, -.5f, 0, .5f}, ramp_down[4] = {1, .5f, 0, -.5f};
    for (int i = 0; i < 4; ++i) {
        VERIFY(near(shape_value(Sine, ps[i], .5f), sine[i]));
        VERIFY(near(shape_value(RampUp, ps[i], .5f), ramp_up[i]));
        VERIFY(near(shape_value(RampDown, ps[i], .5f), ramp_down[i]));
    }
    const float tri[][4] = {{1, .5f, 0, -.5f},              // skew 0: ramp down
                            {-1, 1, 1.f / 3, -1.f / 3},     // skew .25
                            {-1, 0, 1, 0},                  // skew .5
                            {-1, -.5f, 0, .5f}};            // skew 1: ramp up
    const float skews[4] = {0, .25f, .5f, 1};
    for (int s = 0; s < 4; ++s)
        for (int i = 0; i < 4; ++i) VERIFY(near(shape_value(Triangle, ps[i], skews[s]), tri[s][i]));
    const float sq[][4] = {{1, -1, -1, -1}, {1, -1, -1, -1}, {1, 1, -1, -1}, {1, 1, 1, 1}};  // skew clamps to .01..99
    for (int s = 0; s < 4; ++s)
        for (int i = 0; i < 4; ++i) VERIFY(shape_value(Square, ps[i], skews[s]) == sq[s][i]);
    VERIFY(shape_value(Square, .995, 1) == -1);
    for (double p = 0; p < 1; p += 1. / 977)
        for (int sh = 0; sh < 5; ++sh) for (float k : skews) { const float v = shape_value(sh, p, k); VERIFY(v >= -1 && v <= 1); }
    // levels: n even levels across -1..1; 1 is continuous.
    VERIFY(snap(.3f, 1) == .3f && snap(.3f, 2) == 1 && snap(-.3f, 2) == -1);
    VERIFY(near(snap(.2f, 4), 1.f / 3) && near(snap(-.9f, 4), -1) && near(snap(-.2f, 4), -1.f / 3));
    VERIFY(pack6(-1) == 0 && pack6(1) == 63 && pack6(0) == 32);
    // The division table: slowest first, strictly faster to the right.
    const double beats[21] = {64, 32, 16, 12, 8, 4, 3, 2, 1.5, 4. / 3, 1, .75, 2. / 3, .5, .375, 1. / 3, .25, 1. / 6, .125, 1. / 12, .0625};
    for (int i = 0; i < 21; ++i) {
        VERIFY(division_beats(float(i)) == beats[i]);
        if (i) VERIFY(beats[i] < beats[i - 1]);
    }
    VERIFY(division_beats(std::numeric_limits<float>::quiet_NaN()) == 4);
    VERIFY(!std::strcmp(kDivisionLabels[5], "1") && !std::strcmp(kDivisionLabels[15], "1/8T") &&
           !std::strcmp(kDivisionLabels[20], "1/64"));
}

// ---- module
struct Rig {
    std::unique_ptr<DspFixture> f;
    std::vector<float> out, phase, step;  // everything rendered so far
    explicit Rig(uint64_t config_seed = 42) : f(std::make_unique<DspFixture>(Mod::descriptor(), 48000, 1)) {
        if (config_seed != 42) {
            f->config.seed = config_seed;
            VERIFY(f->d->prepare(f->state, &f->config, &f->host) == WS2_OK);
        }
        for (uint32_t c = 0; c < 16; ++c) std::fill_n(f->input[0][c], 256, 0.f), std::fill_n(f->input[1][c], 256, 0.f);
        f->ins[0].flags = 0;  // clock unpatched: the transport (or 120 BPM) drives the beat
        f->ins[1].flags = WS2_CONNECTED;
    }
    void set(uint32_t p, float v) { f->parameter[p][0][0] = v; }
    // Render `n` samples in blocks of up to 256; a playing transport advances with them.
    void run(uint32_t n, uint32_t block = 256) {
        while (n) {
            const uint32_t m = std::min(n, block);
            f->run(m);
            out.insert(out.end(), f->output[0][0], f->output[0][0] + m);
            phase.insert(phase.end(), f->output[1][0], f->output[1][0] + m);
            step.insert(step.end(), f->output[2][0], f->output[2][0] + m);
            if (f->use_transport && (f->transport.flags & WS2_PLAYING)) f->transport.beat += m * f->transport.bpm / (60. * 48000);
            f->input[1][0][0] = 0;  // a reset pulse lasts one sample
            n -= m;
        }
    }
    void play(double beat = 0) { f->use_transport = true; f->transport.flags = WS2_PLAYING; f->transport.beat = beat; }
    // The SDK's instance holds the module first (standard layout), so the state pointer is the module.
    wsmod::ShapeLfo &dsp() { return *reinterpret_cast<wsmod::ShapeLfo *>(f->state); }
};
static std::vector<size_t> rising(const std::vector<float> &s) {
    std::vector<size_t> at;
    for (size_t i = 0; i < s.size(); ++i) if (s[i] > .5f && (i == 0 || s[i - 1] < .5f)) at.push_back(i);
    return at;
}
static std::vector<size_t> wraps(const std::vector<float> &phase) {
    std::vector<size_t> at;
    for (size_t i = 1; i < phase.size(); ++i) if (phase[i - 1] - phase[i] > .5f) at.push_back(i);
    return at;
}

static void descriptor() {
    const auto *d = Mod::descriptor();
    VERIFY(!std::strcmp(d->id, "essentials.shape_lfo") && !std::strcmp(d->name, "Shape LFO") && d->version == 1);
    VERIFY(d->input_count == 2 && d->output_count == 3 && d->param_count == 14 && d->readout_count == 8);
    const char *ins[] = {"clock", "reset"}, *outs[] = {"out", "phase", "step"};
    for (uint32_t i = 0; i < 2; ++i) VERIFY(!std::strcmp(d->inputs[i].id, ins[i]) && d->inputs[i].poly == WS2_FIRST);
    for (uint32_t i = 0; i < 3; ++i) VERIFY(!std::strcmp(d->outputs[i].id, outs[i]));
    const char *ids[] = {"shape", "sync", "division", "rate", "depth", "offset", "phase", "skew",
                         "steps", "change", "levels", "seed", "clock_ppq", "slow"};
    const float lo[] = {0, 0, 0, .01f, 0, -1, 0, 0, 1, 0, 1, 0, 1, 0}, hi[] = {6, 1, 20, 40, 1, 1, 360, 1, 16, 1, 16, 65535, 24, 5};
    const float def[] = {0, 1, 5, 1, 1, 0, 0, .5f, 8, 0, 1, 0, 1, 0};
    const bool step[] = {1, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 1, 1}, mod[] = {1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0};
    for (uint32_t p = 0; p < 14; ++p) {
        const auto &q = d->params[p];
        VERIFY(!std::strcmp(q.id, ids[p]) && q.legacy_index == p && q.minimum == lo[p] && q.maximum == hi[p] && q.initial == def[p]);
        VERIFY(bool(q.flags & WS2_STEPPED) == step[p] && bool(q.flags & WS2_MODULATABLE) == mod[p] && (q.flags & WS2_AUTOMATABLE));
    }
    VERIFY(d->params[RATE].taper == WS2_LOG);
    const char *rids[] = {"phase", "value", "pos", "cycle_s", "pat0", "pat1", "pat2", "pat3"};
    for (uint32_t r = 0; r < 8; ++r) VERIFY(!std::strcmp(d->readouts[r].id, rids[r]));
}

static void clamping() {
    Rig r;
    r.set(SYNC, 0); r.set(RATE, 40); r.set(OFFSET, 1);  // depth 1, offset 1
    r.run(4800);
    float lo = 2, hi = -2;
    for (float v : r.out) lo = std::min(lo, v), hi = std::max(hi, v);
    VERIFY(hi == 1 && lo >= -1e-6f && lo < .01f);
}

// Sync at 120 BPM: one cycle = beats[division] x 0.5 s.
static void sync_cycle_lengths() {
    const struct { int division; size_t samples; } cases[] = {{5, 96000}, {10, 24000}, {15, 8000}};
    for (const auto &c : cases) {
        Rig r;
        r.play();
        r.set(DIVISION, float(c.division));
        r.run(uint32_t(c.samples * 3 + 100));
        const auto w = wraps(r.phase);
        VERIFY(w.size() == 3);
        for (size_t i = 0; i < w.size(); ++i) VERIFY(w[i] == (i + 1) * c.samples);
        VERIFY(rising(r.step).size() == 3);  // shapes 0-4: one pulse per cycle; power-on does not pulse
        VERIFY(near(r.f->readouts[3], c.samples / 48000., 1e-6));  // cycle_s
    }
}
static void sync_follows_transport() {
    Rig r;
    r.play(1.0);  // division 1 bar: phase = beat / 4
    r.run(256);
    VERIFY(near(r.phase[0], .25, 1e-6) && near(r.phase[255], (1.0 + 255 / 24000.) / 4, 1e-6));
    VERIFY(near(r.out[0], 1, 1e-5));  // sine at a quarter cycle
    r.f->transport.beat = 3.0;        // locate
    r.run(1);
    VERIFY(near(r.phase.back(), .75, 1e-6) && near(r.out.back(), -1, 1e-5));
    // phase 90 degrees shifts by a quarter cycle.
    Rig a, b;
    a.play(); b.play();
    b.set(PHASE, 90);
    a.run(30000); b.run(30000);
    for (size_t i = 0; i < 30000; i += 97) {
        const double want = std::fmod(a.phase[i] + .25, 1.);
        VERIFY(near(b.phase[i], want, 1e-5) || near(std::abs(b.phase[i] - want), 1, 1e-5));
        VERIFY(near(b.out[i], std::sin(6.283185307179586 * want), 1e-4));
    }
}
static void free_rate_and_switching() {
    Rig r;
    r.set(SYNC, 0); r.set(RATE, 2);
    r.run(24000 * 3 + 10);
    const auto w = wraps(r.phase);
    VERIFY(w.size() == 3);
    for (size_t i = 0; i < 3; ++i) VERIFY(w[i] >= (i + 1) * 24000 - 1 && w[i] <= (i + 1) * 24000 + 1);
    VERIFY(near(r.f->readouts[3], .5, 1e-6));
    // Sync -> Hz mid-run continues from the synced phase (no jump beyond one sample's motion).
    Rig s;
    s.play();
    s.set(DIVISION, 10);  // 1 beat = 24000 samples
    s.set(RATE, .25f);    // free: 192000 samples per cycle
    s.run(10000);
    s.set(SYNC, 0);
    s.run(10000);
    const double before = s.phase[9999], after = s.phase[10000];
    VERIFY(after > before && after - before < 1.5 / 24000);
    VERIFY(near(s.phase[19999] - after, 9999 * .25 / 48000, 1e-6));  // now at the free rate
    // Hz -> Sync lands on the grid phase at once.
    s.set(SYNC, 1);
    s.run(1);
    const double beat = s.f->transport.beat - 1 * 120. / (60 * 48000);  // the beat at that sample
    VERIFY(near(s.phase.back(), std::fmod(beat, 1.), 1e-6));
}

// `slow` makes any cycle 2^slow times longer, and changing it while free keeps the phase.
static void slower() {
    Rig s;  // synced: 1/4 at 120 BPM is 0.5 s; 8 times longer is 4 s
    s.play();
    s.set(DIVISION, 10);
    s.set(SLOW, 3);
    s.run(192000 * 2 + 100);
    const auto w = wraps(s.phase);
    VERIFY(w.size() == 2 && w[0] == 192000 && w[1] == 384000);
    VERIFY(near(s.f->readouts[3], 4, 1e-6));
    Rig f;  // free: 3 minutes a cycle, from a rate a knob can show
    f.set(SYNC, 0); f.set(RATE, 32.f / 180); f.set(SLOW, 5);
    f.run(48000 * 45);
    VERIFY(near(f.phase.back(), .25, 1e-5) && near(f.out.back(), 1, 1e-5) && near(f.f->readouts[3], 180, 1e-3));
    for (size_t i = 1; i < f.phase.size(); ++i) VERIFY(f.phase[i] >= f.phase[i - 1] && f.out[i] - f.out[i - 1] < 2e-6f);
    const float before = f.phase.back();
    f.set(SLOW, 0);
    f.run(2);
    VERIFY(f.phase.back() > before && f.phase.back() - before < 1e-4f);
    Rig longest;  // the slowest of all still reads out its length
    longest.set(SYNC, 0); longest.set(RATE, .01f); longest.set(SLOW, 5);
    longest.run(10);
    VERIFY(near(longest.f->readouts[3], 3200, .1));
}

// Random steps: entries of the step trigger, and the out value at each entry.
static std::vector<float> entry_values(const Rig &r) {
    std::vector<float> v;
    for (size_t i : rising(r.step)) v.push_back(r.out[i]);
    return v;
}
static Rig steps_rig(float change, float seed = 0, uint64_t config_seed = 42) {
    Rig r(config_seed);
    r.set(SHAPE, RandomSteps); r.set(SYNC, 0); r.set(RATE, 40); r.set(CHANGE, change); r.set(SEED, seed);
    return r;
}
static void steps_loop_and_change() {
    auto r = steps_rig(0);
    r.run(1200 * 50 + 600);  // 50 cycles of 8 steps at 40 Hz
    auto e = entry_values(r);
    VERIFY(e.size() >= 8 * 50);
    for (size_t j = 8; j < e.size(); ++j) VERIFY(e[j] == e[j - 8]);
    std::vector<float> distinct(e.begin(), e.begin() + 8);
    for (int i = 0; i < 8; ++i) for (int j = 0; j < i; ++j) VERIFY(distinct[i] != distinct[j]);
    VERIFY(rising(r.step).size() == e.size());
    // change 1: a new value on every entry.
    auto c = steps_rig(1);
    c.run(1200 * 10);
    e = entry_values(c);
    VERIFY(e.size() >= 70);
    for (size_t j = 8; j < e.size(); ++j) VERIFY(e[j] != e[j - 8]);
    // change .3: some steps change each cycle, others hold.
    auto h = steps_rig(.3f);
    h.run(1200 * 40);
    e = entry_values(h);
    size_t changed = 0;
    for (size_t j = 8; j < e.size(); ++j) changed += e[j] != e[j - 8];
    VERIFY(changed > e.size() / 6 && changed < e.size() / 2);
    // Changing `steps` alone redraws nothing and fires no pulse.
    auto s = steps_rig(1, 5);
    s.run(100);  // inside step 0
    const auto before = s.dsp().pattern;
    s.set(STEPS, 3);
    s.run(10);
    VERIFY(s.dsp().pattern == before);
    for (size_t i = 100; i < 110; ++i) VERIFY(s.step[i] == 0);
}
static void seeds_and_reset() {
    auto a = steps_rig(.5f, 77), b = steps_rig(.5f, 77, 43);  // a fixed seed ignores the instance seed
    a.run(12000); b.run(12000);
    VERIFY(a.out == b.out);
    auto c = steps_rig(.5f, 0), d = steps_rig(.5f, 0, 43);  // seed 0 follows it
    c.run(12000); d.run(12000);
    VERIFY(c.out != d.out);
    auto e = steps_rig(.5f, 78);
    e.run(12000);
    VERIFY(e.out != a.out);
    // Module reset and the reset input restart the pattern.
    a.f->reset();
    a.run(12000);
    VERIFY(std::equal(a.out.begin(), a.out.begin() + 12000, a.out.begin() + 12000));
    a.f->input[1][0][0] = 1;
    a.run(12000);
    // The reset input pulses `step` (power-on does not); otherwise the same samples follow.
    VERIFY(std::equal(a.out.begin(), a.out.begin() + 12000, a.out.begin() + 24000));
    VERIFY(a.step[24000] == 1 && a.step[0] == 0);
    // A seed change restarts the pattern at once.
    auto f = steps_rig(0, 77);
    f.run(300);
    f.set(SEED, 78);
    f.run(1);
    auto g = steps_rig(0, 78);
    g.run(1);
    VERIFY(f.dsp().pattern == g.dsp().pattern);
}
static void levels_and_smooth() {
    auto r = steps_rig(1);
    r.set(LEVELS, 4);
    r.run(1200 * 10);
    for (float v : r.out) {
        bool on = false;
        for (float l : {-1.f, -1.f / 3, 1.f / 3, 1.f}) on = on || near(v, l, 1e-6);
        VERIFY(on);
    }
    // Smooth random passes through each step value at the step start; same dots as Random steps.
    auto a = steps_rig(.4f, 9), b = steps_rig(.4f, 9);
    b.set(SHAPE, SmoothRandom);
    a.run(1200 * 6); b.run(1200 * 6);
    const auto at = rising(a.step);
    VERIFY(at == rising(b.step) && at.size() >= 40);
    for (size_t i : at) VERIFY(near(a.out[i], b.out[i], 2e-3));
    // ...and glides between them (continuous inside a step).
    for (size_t i = 1; i < b.out.size(); ++i)
        if (b.step[i] < .5f || b.step[i - 1] > .5f) VERIFY(std::abs(b.out[i] - b.out[i - 1]) < .05f);
    // levels is reversible: the stored pattern stays continuous.
    auto l = steps_rig(0, 3);
    l.run(10);
    const auto pat = l.dsp().pattern;
    l.set(LEVELS, 2);
    l.run(1200);
    l.set(LEVELS, 1);
    l.run(10);
    VERIFY(l.dsp().pattern == pat);
}
static void step_pulses() {
    auto r = steps_rig(0);
    r.set(STEPS, 5);
    r.run(1200 * 4 + 100);
    VERIFY(rising(r.step).size() == 20);
    for (size_t i : rising(r.step)) for (size_t k = i; k < i + 48; ++k) VERIFY(r.step[k] == 1);  // 1 ms
    auto t = steps_rig(0);
    t.set(SHAPE, Triangle);
    t.run(1200 * 4 + 10);
    VERIFY(rising(t.step).size() == 4);
    // steps 1: one step per cycle, still a pulse at each cycle start.
    auto o = steps_rig(1);
    o.set(STEPS, 1);
    o.run(1200 * 4 + 10);
    VERIFY(rising(o.step).size() == 4);
}
static void readouts() {
    auto r = steps_rig(0, 11);
    r.set(LEVELS, 8);
    r.set(STEPS, 16);
    r.run(1000);
    const float *ro = r.f->readouts;
    VERIFY(ro[0] == r.phase.back() && ro[1] == r.out.back());
    VERIFY(ro[2] == std::floor(r.phase.back() * 16) && near(ro[3], .025, 1e-6));
    const auto &pat = r.dsp().pattern;
    for (int j = 0; j < 4; ++j) {
        const uint32_t word = static_cast<uint32_t>(ro[4 + j]);
        VERIFY(float(word) == ro[4 + j] && word < (1u << 24));
        for (int i = 0; i < 4; ++i) {
            const uint32_t q = (word >> (6 * i)) & 63;
            VERIFY(q == pack6(snap(pat[4 * j + i], 8)));
            VERIFY(near(q / 63. * 2 - 1, snap(pat[4 * j + i], 8), .5 / 63 + 1e-6));
        }
    }
    // The heard step values decode back: every entry's out value is its slot's code.
    for (size_t i : rising(r.step)) {
        const int k = static_cast<int>(std::floor(r.phase[i] * 16 + 1e-6)) % 16;
        const uint32_t word = static_cast<uint32_t>(ro[4 + k / 4]);
        VERIFY(((word >> (6 * (k % 4))) & 63) == pack6(r.out[i]));
    }
    // Shapes 0-4: pos 0, pattern words still written.
    r.set(SHAPE, Sine);
    r.run(100);
    VERIFY(ro[2] == 0 && ro[4] != 0);
    // Sync at 120 BPM, division 1 bar: a 2 s cycle.
    Rig s;
    s.run(10);
    VERIFY(near(s.f->readouts[3], 2, 1e-9));
}
static std::vector<uint8_t> save(DspFixture &f) {
    std::vector<uint8_t> bytes;
    ws2_writer w{sizeof(w), &bytes, [](void *ctx, const void *p, uint32_t n) {
        auto &b = *static_cast<std::vector<uint8_t> *>(ctx);
        b.insert(b.end(), static_cast<const uint8_t *>(p), static_cast<const uint8_t *>(p) + n);
        return int(WS2_OK);
    }};
    VERIFY(f.d->save_state(f.state, &w) == WS2_OK);
    return bytes;
}
static int load(DspFixture &f, const std::vector<uint8_t> &bytes) {
    struct Cursor { const std::vector<uint8_t> &b; size_t pos = 0; } c{bytes};
    ws2_reader r{sizeof(r), &c, [](void *ctx, void *p, uint32_t n) {
        auto &c = *static_cast<Cursor *>(ctx);
        if (n > c.b.size() - c.pos) return int(WS2_INVALID);
        std::memcpy(p, c.b.data() + c.pos, n);
        c.pos += n;
        return int(WS2_OK);
    }, uint32_t(bytes.size())};
    return f.d->load_state(f.state, &r);
}
static void state_round_trip() {
    for (float sync : {0.f, 1.f}) {
        auto a = steps_rig(.5f, 21), b = steps_rig(.5f, 21);
        for (Rig *r : {&a, &b}) r->set(SYNC, sync), r->set(SHAPE, SmoothRandom), r->set(RATE, 3), r->set(DIVISION, 14);
        a.run(1000 + 137, 137);  // mid-cycle, mid-step, mid-pulse
        const auto saved = save(*a.f);
        VERIFY(load(*b.f, saved) == WS2_OK && save(*b.f) == saved);
        a.out.clear(); a.step.clear();
        b.out.clear(); b.step.clear();
        a.run(20000); b.run(20000);
        VERIFY(std::memcmp(a.out.data(), b.out.data(), 20000 * sizeof(float)) == 0 && a.step == b.step);
        const auto now = save(*b.f);
        auto bad = saved;
        bad[0] = 2;
        VERIFY(load(*b.f, bad) == WS2_UNSUPPORTED);
        bad = saved;
        bad.pop_back();
        VERIFY(load(*b.f, bad) == WS2_INVALID);
        bad = saved;
        bad.back() = 7;  // reset_high must be 0 or 1
        VERIFY(load(*b.f, bad) == WS2_INVALID);
        bad = saved;
        const float nan = std::numeric_limits<float>::quiet_NaN();
        std::memcpy(bad.data() + 104, &nan, 4);  // pattern slot 0: after version, clock (76), rng (16), acc, last_p
        VERIFY(load(*b.f, bad) == WS2_INVALID);
        VERIFY(save(*b.f) == now);  // a rejected blob changes nothing
    }
}
static void extremes() {
    Rig r;
    r.f->pars[SHAPE].flags = 0;  // shape by cable: a value per sample
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    for (float v : {nan, inf, -inf, 1e30f, -1e30f, 0.f, 6.f}) {
        for (uint32_t p = 0; p < 14; ++p) std::fill_n(r.f->parameter[p][0], 256, v);
        for (uint32_t i = 0; i < 256; ++i) r.f->input[0][0][i] = r.f->input[1][0][i] = (i & 1) ? v : 0.f;
        r.f->ins[0].flags = WS2_CONNECTED;
        r.run(256);
        r.f->ins[0].flags = 0;
        r.run(256);
    }
    for (size_t i = 0; i < r.out.size(); ++i)
        VERIFY(std::isfinite(r.out[i]) && std::abs(r.out[i]) <= 1 && r.phase[i] >= 0 && r.phase[i] < 1 &&
               (r.step[i] == 0 || r.step[i] == 1));
    for (float x : r.f->readouts) VERIFY(std::isfinite(x));
    // A transport with an infinite BPM makes the beat non-finite: outputs stay finite and in range.
    for (float shape : {0.f, 5.f, 6.f}) {
        Rig t;
        t.set(SHAPE, shape);
        t.play(1e300);
        t.f->transport.bpm = std::numeric_limits<double>::infinity();
        t.run(512);
        t.set(SYNC, 0);  // Sync -> Hz from a non-finite beat
        t.run(512);
        for (size_t i = 0; i < t.out.size(); ++i)
            VERIFY(std::isfinite(t.out[i]) && std::abs(t.out[i]) <= 1 && t.phase[i] >= 0 && t.phase[i] < 1);
    }
    VERIFY(r.f->outs[0].channels == 1 && r.f->outs[1].channels == 1 && r.f->outs[2].channels == 1);  // mono v1
}
static void clock_cable() {
    // One beat per clock edge (ppq 1): division 1/4 = one cycle per edge.
    Rig r;
    r.set(DIVISION, 10);
    r.f->ins[0].flags = WS2_CONNECTED;
    for (int block = 0; block < 8; ++block) {
        for (uint32_t i = 0; i < 256; ++i) r.f->input[0][0][i] = i % 128 < 4 ? 1.f : 0.f;
        r.run(256);
    }
    const auto w = wraps(r.phase);
    VERIFY(w.size() >= 14);
    for (size_t i = 1; i < w.size(); ++i) VERIFY(w[i] - w[i - 1] == 128);
}
static void zero_allocations() {
    auto r = steps_rig(.5f);
    r.set(SHAPE, SmoothRandom);
    r.out.reserve(1 << 16); r.phase.reserve(1 << 16); r.step.reserve(1 << 16);
    allocation_watch::Scope watch;
    for (int k = 0; k < 8; ++k) r.f->run(256);
    r.f->reset();
    r.f->run(17);
    VERIFY(watch.allocations() == 0);
}
int main() {
    shapes();
    descriptor();
    clamping();
    sync_cycle_lengths();
    sync_follows_transport();
    free_rate_and_switching();
    slower();
    steps_loop_and_change();
    seeds_and_reset();
    levels_and_smooth();
    step_pulses();
    readouts();
    state_round_trip();
    extremes();
    clock_cable();
    zero_allocations();
    std::puts("PASS essentials.shape_lfo: shapes, sync and free rates, slower, switching, random steps, seeds, levels, readouts, state, extremes, no allocations");
    return 0;
}

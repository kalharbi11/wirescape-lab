// SPDX-License-Identifier: GPL-3.0-only
// Acid Voice kernel tests: dsp/acid.h only, no SDK (core2 runs this file unchanged as module_acid_voice_kernel_tests).
// The oracle numbers below were measured on the original Open303 (rosic_Open303.cpp, MIT) built from source and
// driven with the same notes and settings at 44.1 kHz: on 2026-12-18 the kernel matched it to float precision
// (whole 2.5 s render, relative difference < 1e-6 for a plain and an accented note; the slide differs only in the
// release, where Open303 first slides back to the still-held note).
#include "../dsp/acid.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

using namespace acid;
static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { ++failures; std::printf("FAIL %s:%d  %s  ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const Tables &tables() {
    static std::unique_ptr<Tables> t = [] { auto p = std::make_unique<Tables>(); p->build(); return p; }();
    return *t;
}
static Controls oracle_controls() { // what the Open303 reference was set to
    Controls c;
    c.waveform = 0; c.cutoff = 1000; c.resonance = 50; c.env_mod = 25; c.decay = 1000; c.accent = 50; c.slide_ms = 60;
    c.level_db = -12; c.accent_decay = 200; c.attack_ms = 3; c.accent_attack_ms = 3; c.amp_decay_ms = 1230; c.fb_highpass = 150;
    return c;
}
static std::vector<float> render(Voice &v, const Controls &c, int n, int block = 64) {
    std::vector<float> out(n);
    for (int i = 0; i < n; i += block) v.process(tables(), c, out.data() + i, std::min(block, n - i));
    return out;
}
static double rms(const std::vector<float> &x, int from, int n) {
    double s = 0;
    for (int i = from; i < from + n; ++i) s += double(x[i]) * x[i];
    return std::sqrt(s / n);
}
static double peak(const std::vector<float> &x, int from, int n) {
    double p = 0;
    for (int i = from; i < from + n; ++i) p = std::max(p, double(std::abs(x[i])));
    return p;
}
// Frequency from rising zero crossings of a window, for a clean low tone.
static double zero_cross_hz(const std::vector<float> &x, int from, int n, double rate) {
    int count = 0, first = -1, last = -1;
    for (int i = from + 1; i < from + n; ++i)
        if (x[i - 1] < 0.f && x[i] >= 0.f) { if (first < 0) first = i; last = i; ++count; }
    return count > 1 ? rate * (count - 1) / double(last - first) : 0.;
}

static void test_tables() {
    const Tables &t = tables();
    for (int m = 0; m < kMipLevels; ++m)
        for (int n = 0; n < kTableLength + 4; ++n) {
            CHECK(std::isfinite(t.saw[m][n]) && std::isfinite(t.square[m][n]), "table %d %d", m, n);
            CHECK(std::abs(t.saw[m][n]) < 1.3f && std::abs(t.square[m][n]) < 1.5f, "table %d %d bounded", m, n);
        }
    CHECK(t.saw[1][kTableLength] == t.saw[1][0] && t.square[3][kTableLength + 3] == t.square[3][3], "interpolation guard samples");
    double dc = 0;
    for (int n = 0; n < kTableLength; ++n) dc += t.saw[2][n];
    CHECK(std::abs(dc / kTableLength) < 1e-5, "saw has no DC (%g)", dc / kTableLength);
    CHECK(t.saw[0][1022] > .9f && t.saw[0][1026] < -.9f, "saw jump %f %f", t.saw[0][1022], t.saw[0][1026]);
    double c1 = 0, c2 = 0; // copy 9 keeps only the fundamental
    for (int n = 0; n < kTableLength; ++n) { c1 += t.saw[9][n] * std::sin(2. * kPi * n / kTableLength); c2 += t.saw[9][n] * std::sin(4. * kPi * n / kTableLength); }
    CHECK(std::abs(c2) < 1e-3 * std::abs(c1), "table 9 holds only the fundamental (%g vs %g)", c2, c1);
}

static void test_oracle_plain_and_accent() {
    // 100 ms RMS windows of the original Open303, key 36, velocity 64 (plain) and 127 (accent), gate held 1.0 s.
    const double plain[10] = {.07066, .06699, .06148, .05469, .05174, .04538, .04326, .03796, .03614, .03182};
    const double accent[10] = {.14793, .10812, .0791, .05896, .04873, .03885, .03468, .02909, .027, .02337};
    for (int pass = 0; pass < 2; ++pass) {
        const char *name = pass ? "accent" : "plain";
        Voice w;
        w.reset(44100.);
        const Controls c = oracle_controls();
        w.note_on(c, 36, 440., pass == 1, false);
        std::vector<float> a = render(w, c, 44100, 64);
        for (int k = 0; k < 10; ++k) {
            const double want = pass ? accent[k] : plain[k], got = rms(a, k * 4410, 4410);
            CHECK(std::abs(got - want) < .01 * want + 1e-5, "%s window %d: got %.5f want %.5f", name, k, got, want);
        }
        CHECK(std::abs(peak(a, 0, 44100) - (pass ? .6572 : .2793)) < .002, "%s peak %.4f", name, peak(a, 0, 44100));
        w.note_off();
        std::vector<float> tail = render(w, c, 44100, 64);
        CHECK(rms(tail, 20000, 4410) < 1e-4, "%s silent after the gate (%g)", name, rms(tail, 20000, 4410));
        CHECK(w.asleep(), "%s asleep after the tail", name);
    }
}

static void test_silence_and_sleep() {
    Voice v;
    v.reset(48000.);
    Controls c;
    std::vector<float> a = render(v, c, 4800);
    CHECK(peak(a, 0, 4800) == 0., "silent before the first note");
    CHECK(v.asleep(), "asleep before the first note");
    v.note_on(c, 48, 440., false, false);
    CHECK(!v.asleep(), "awake after note on");
    a = render(v, c, 4800);
    CHECK(peak(a, 0, 4800) > .01, "a note makes sound");
    v.note_off();
    a = render(v, c, 48000);
    CHECK(v.asleep(), "falls asleep after the release");
    CHECK(peak(a, 40000, 4000) == 0., "exactly silent once asleep");
}

static void test_pitch_and_rates() {
    for (double rate : {44100., 48000., 96000.}) {
        Voice v;
        v.reset(rate);
        Controls c;
        c.cutoff = 12000; c.resonance = 0; c.env_mod = 0; c.waveform = 0; c.level_db = -6; c.amp_decay_ms = 4000;
        v.note_on(c, 36, 440., false, false); // C2, 65.406 Hz
        std::vector<float> a = render(v, c, int(rate * .5), 37);
        const double hz = zero_cross_hz(a, int(rate * .1), int(rate * .35), rate);
        CHECK(std::abs(hz - 65.406) < 65.406 * .01, "rate %g: C2 at %.3f Hz", rate, hz);
        CHECK(peak(a, 0, int(rate * .5)) < 2.01, "bounded");
        CHECK(v.finite(), "finite");
    }
}

static void test_accent_louder() {
    Controls c;
    Voice p, a;
    p.reset(48000.); a.reset(48000.);
    p.note_on(c, 36, 440., false, false);
    a.note_on(c, 36, 440., true, false);
    auto x = render(p, c, 9600), y = render(a, c, 9600);
    CHECK(peak(y, 0, 9600) > 1.4 * peak(x, 0, 9600), "accent louder: %g vs %g", peak(y, 0, 9600), peak(x, 0, 9600));
    Voice z; // the Accent knob at 0 removes the effect (the gain is read when the note starts)
    z.reset(48000.);
    Controls c0 = c;
    c0.accent = 0;
    z.note_on(c0, 36, 440., true, false);
    auto zz = render(z, c0, 9600);
    CHECK(std::abs(peak(zz, 0, 9600) - peak(x, 0, 9600)) < .35 * peak(x, 0, 9600), "accent 0%% is near a plain note");
}

static void test_glide_vs_retrigger() {
    Controls c;
    c.cutoff = 12000; c.resonance = 0; c.env_mod = 0; c.slide_ms = 100; c.level_db = -6; c.amp_decay_ms = 4000;
    const double rate = 48000.;
    for (int pass = 0; pass < 2; ++pass) { // 0: glide, 1: retrigger
        Voice v;
        v.reset(rate);
        v.note_on(c, 36, 440., false, false);
        render(v, c, int(rate * .3));
        v.note_on(c, 48, 440., false, pass == 0); // an octave up
        auto a = render(v, c, int(rate * .6), 64);
        const double early = zero_cross_hz(a, 0, int(rate * .01), rate), late = zero_cross_hz(a, int(rate * .4), int(rate * .15), rate);
        CHECK(std::abs(late - 130.81) < 2.0, "pass %d late %.2f Hz", pass, late);
        if (pass == 0) {
            const double mid = zero_cross_hz(a, int(rate * .05), int(rate * .03), rate);
            CHECK(early < 100. && mid > early && mid < late, "glide %.1f -> %.1f -> %.1f Hz", early, mid, late);
        } else {
            CHECK(early > 100. && early < 145., "hard step lands at once: %.1f Hz", early);
        }
    }
    Voice g, h; // a glide does not hit the amplitude envelope again; a new note does
    g.reset(rate); h.reset(rate);
    g.note_on(c, 36, 440., false, false); h.note_on(c, 36, 440., false, false);
    render(g, c, int(rate * .5)); render(h, c, int(rate * .5));
    g.note_on(c, 43, 440., false, true);
    h.note_on(c, 43, 440., false, false);
    auto ga = render(g, c, 2400), ha = render(h, c, 2400);
    CHECK(peak(ha, 0, 2400) > 1.1 * peak(ga, 0, 2400), "retrigger is louder than a glide after half a second: %g vs %g", peak(ha, 0, 2400), peak(ga, 0, 2400));
}

static void test_regate_after_short_gap() {
    Controls c;
    c.slide_ms = 60; c.amp_decay_ms = 4000;
    Voice held, gap; // the same glide with the gate held, and with the gate dropped for 10 ms
    held.reset(48000.); gap.reset(48000.);
    held.note_on(c, 36, 440., false, false); gap.note_on(c, 36, 440., false, false);
    render(held, c, 4800); render(gap, c, 4800);
    gap.note_off();
    render(gap, c, 480);
    render(held, c, 480);
    held.note_on(c, 43, 440., false, true);
    gap.note_on(c, 43, 440., false, true); // still alive: a glide with the gate coming back up
    auto h = render(held, c, 4800), g = render(gap, c, 4800);
    CHECK(!gap.asleep() && peak(g, 0, 4800) > .02, "a glide after a short gap keeps sounding (%g)", peak(g, 0, 4800));
    CHECK(rms(g, 2400, 2400) > .7 * rms(h, 2400, 2400), "the re-opened note is not quiet: %g vs %g", rms(g, 2400, 2400), rms(h, 2400, 2400));
    Voice s; // a glide request on a sleeping voice is a plain new note, not silence
    s.reset(48000.);
    s.note_on(c, 43, 440., false, true);
    auto b = render(s, c, 4800);
    CHECK(peak(b, 0, 4800) > .02, "glide on an idle voice starts a note");
}

struct Pack { std::vector<double> v; template <class T> void operator()(T x) { v.push_back(double(x)); } };
struct Unpack {
    const std::vector<double> &v; size_t i = 0;
    template <class T> void operator()(T &x) { x = T(v[i++]); }
};
static void test_state_round_trip() {
    Controls c = oracle_controls();
    Voice a;
    a.reset(48000.);
    a.note_on(c, 40, 440., true, false);
    render(a, c, 5000, 37);
    a.note_on(c, 47, 440., false, true);
    render(a, c, 777, 13);
    Pack save;
    a.visit(save);
    Voice b;
    b.reset(48000.);
    Unpack load{save.v};
    b.visit(load);
    CHECK(load.i == save.v.size() && b.finite() && b.valid(), "all state read back and valid");
    auto x = render(a, c, 4000, 64), y = render(b, c, 4000, 64);
    double d = 0;
    for (int i = 0; i < 4000; ++i) d = std::max(d, double(std::abs(x[i] - y[i])));
    CHECK(d == 0., "restored voice continues bit for bit (max diff %g)", d);
}

static void test_bad_state_refused() {
    Voice a;
    a.reset(48000.);
    a.note_on(oracle_controls(), 40, 440., false, false);
    render(a, oracle_controls(), 500);
    Pack save;
    a.visit(save);
    CHECK(a.valid(), "a running voice is valid");
    for (size_t k = 0; k < save.v.size(); ++k) { // every single wild value must be caught or harmless
        Pack bad = save;
        bad.v[k] = 1e300;
        Voice b;
        b.reset(48000.);
        Unpack load{bad.v};
        b.visit(load);
        if (b.valid()) { // accepted: then rendering must stay finite and in bounds
            auto o = render(b, oracle_controls(), 2000);
            bool fin = true;
            for (float x : o) fin = fin && std::isfinite(x);
            CHECK(fin, "accepted value %zu produced a non-finite sample", k);
        }
    }
    Pack neg = save;
    neg.v[7] = -3.; // phase_ is the 8th visited value (idle, gate, amp_first, main_first, key, osc_freq, slew, phase)
    Voice c;
    c.reset(48000.);
    Unpack load{neg.v};
    c.visit(load);
    CHECK(!c.valid(), "a negative phase is refused");
}

static void test_hostile_controls() {
    Voice v;
    v.reset(48000.);
    Controls c;
    const double nan = std::nan(""), inf = HUGE_VAL;
    c.waveform = nan; c.cutoff = inf; c.resonance = 1e9; c.env_mod = -5; c.decay = 0; c.accent = nan; c.slide_ms = -1;
    c.level_db = inf; c.accent_decay = 0; c.attack_ms = nan; c.accent_attack_ms = -3; c.amp_decay_ms = 0; c.fb_highpass = 0;
    v.note_on(c, nan, 440., true, false);
    auto a = render(v, c, 48000, 16);
    bool ok = true;
    for (float s : a) ok = ok && std::isfinite(s) && std::abs(s) <= 2.01f;
    CHECK(ok && v.finite(), "NaN and infinite controls stay finite and bounded");
    for (double wf : {0., .5, 1.}) { // full resonance, full accent, high key: bounded by the output ceiling
        Voice w;
        w.reset(44100.);
        Controls h;
        h.waveform = wf; h.resonance = 100; h.env_mod = 100; h.accent = 100; h.cutoff = 12000; h.level_db = 12; h.fb_highpass = 10;
        w.note_on(h, 100, 440., true, false);
        auto r = render(w, h, 44100, 32);
        bool fine = true;
        for (float s : r) fine = fine && std::isfinite(s) && std::abs(s) <= 2.001f;
        CHECK(fine, "wave %.1f at full resonance and level", wf);
    }
}

static void test_ceiling() {
    CHECK(Voice::ceiling(.5) == .5 && Voice::ceiling(-1.) == -1., "linear below 1");
    CHECK(Voice::ceiling(2.6) < 2. && Voice::ceiling(2.6) > 1.9, "knee %g", Voice::ceiling(2.6));
    CHECK(Voice::ceiling(-100.) > -2.0001, "limit");
}

int main() {
    test_tables();
    test_oracle_plain_and_accent();
    test_silence_and_sleep();
    test_pitch_and_rates();
    test_accent_louder();
    test_glide_vs_retrigger();
    test_regate_after_short_gap();
    test_state_round_trip();
    test_bad_state_refused();
    test_hostile_controls();
    test_ceiling();
    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("acid voice kernel tests passed\n");
    return 0;
}

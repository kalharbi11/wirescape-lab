// SPDX-License-Identifier: GPL-3.0-only
// essentials.acid_voice adapter tests, through the ABI descriptor (the module as the engine loads it): descriptor,
// silence, a gated note, accent and velocity (latched at the note start), the three slide modes and the gate-gap
// window, trigger-only notes, pitch tracking, channels / rates / block sizes, state, no allocation in process,
// hostile input and parameters, reset. The sound itself is tested in kernel_tests.cpp.
#include "../../../sdk/examples/test_support.h"
#include "../../../tests/native/abi2/allocation_watch.h"
#include "../dsp.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {
using Mod = acid_voice::AcidVoice;
using namespace acid_voice;
using Vec = std::vector<float>;
using Params = std::array<float, COUNT>;
using Src = std::function<float(uint32_t, size_t)>; // (channel, absolute sample index)
constexpr uint32_t kMaxBlock = 1024, kMaxCh = WS2_MAX_CHANNELS;
constexpr float kInf = std::numeric_limits<float>::infinity(), kNaN = std::numeric_limits<float>::quiet_NaN();

int g_failures = 0;
void check(bool ok, const char *what, double a = 0., double b = 0., double c = 0.) {
    if (ok) return;
    ++g_failures;
    std::fprintf(stderr, "FAIL: %s  (%g, %g, %g)\n", what, a, b, c);
}
void check(bool ok, const std::string &what, double a = 0., double b = 0., double c = 0.) { check(ok, what.c_str(), a, b, c); }

// ---------------------------------------------------------------------------------------------------------------
// Harness: one module instance behind the descriptor, driven block by block from per-sample input functions.
// ---------------------------------------------------------------------------------------------------------------
Params defaults() {
    Params p{};
    for (uint32_t i = 0; i < COUNT; ++i) p[i] = Mod::params[i].initial;
    return p;
}
// A filter that stays out of the way: no resonance, no envelope sweep, wide open. Level, accent and slide untouched.
Params plain() {
    Params p = defaults();
    p[RESONANCE] = 0.f;
    p[ENV_MOD] = 0.f;
    p[CUTOFF] = 12000.f;
    return p;
}

struct Inputs { Src pitch, gate, accent, slide, velocity, trigger; };
struct Spec {
    double rate = 48000.;
    uint32_t voices = 1, block = 64;
    Params p = defaults();
    Inputs in;
    std::array<Src, COUNT> rows{};                    // per-sample parameter rows (a cable on a knob), per voice
    std::function<void(size_t, Params &)> change;     // before every block, with the block's first sample index
};

struct Inst {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    std::vector<std::max_align_t> bytes = std::vector<std::max_align_t>((1u << 20) / sizeof(std::max_align_t));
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
    double rate;
    std::vector<float> in_data = std::vector<float>(size_t(IN_COUNT) * kMaxCh * kMaxBlock);
    std::vector<float> row_data = std::vector<float>(size_t(COUNT) * kMaxCh * kMaxBlock);
    std::vector<float> out_data = std::vector<float>(size_t(kMaxCh) * kMaxBlock);

    explicit Inst(double sr = 48000.) : rate(sr) {
        const ws2_config cfg{sizeof(cfg), sr, kMaxBlock, kMaxCh, 1, nullptr, 0};
        state = d->create(&host);
        REQUIRE(state && d->prepare(state, &cfg, &host) == WS2_OK);
    }
    ~Inst() { d->destroy(state); }
    Inst(const Inst &) = delete;
    Inst &operator=(const Inst &) = delete;

    // Renders frames [from, from + frames) and returns one vector per voice. The instance keeps its state between
    // calls, so a second call with from = the previous end continues the same note.
    std::vector<Vec> run(const Spec &s, size_t from, size_t frames) {
        std::vector<Vec> out(s.voices);
        Params p = s.p;
        const Src *srcs[IN_COUNT] = {&s.in.pitch, &s.in.gate, &s.in.accent, &s.in.slide, &s.in.velocity, &s.in.trigger};
        static const float zero = 0.f;
        static const float *zero_row = &zero;
        for (size_t at = 0; at < frames; at += s.block) {
            const uint32_t n = uint32_t(std::min<size_t>(s.block, frames - at));
            const size_t abs = from + at;
            if (s.change) s.change(abs, p);
            const float *in_rows[IN_COUNT][kMaxCh];
            ws2_signal inputs[IN_COUNT]{};
            for (uint32_t k = 0; k < IN_COUNT; ++k) {
                if (!*srcs[k]) { inputs[k] = {sizeof(ws2_signal), &zero_row, 1, WS2_CONSTANT}; continue; } // unpatched
                for (uint32_t c = 0; c < s.voices; ++c) {
                    float *row = &in_data[(size_t(k) * kMaxCh + c) * kMaxBlock];
                    for (uint32_t i = 0; i < n; ++i) row[i] = (*srcs[k])(c, abs + i);
                    in_rows[k][c] = row;
                }
                inputs[k] = {sizeof(ws2_signal), in_rows[k], s.voices, WS2_CONNECTED};
            }
            const float *prow[COUNT];
            const float *live[COUNT][kMaxCh];
            ws2_signal ps[COUNT]{};
            for (uint32_t k = 0; k < COUNT; ++k) {
                if (!s.rows[k]) { prow[k] = &p[k]; ps[k] = {sizeof(ws2_signal), &prow[k], 1, WS2_CONSTANT}; continue; }
                for (uint32_t c = 0; c < s.voices; ++c) {
                    float *row = &row_data[(size_t(k) * kMaxCh + c) * kMaxBlock];
                    for (uint32_t i = 0; i < n; ++i) row[i] = s.rows[k](c, abs + i);
                    live[k][c] = row;
                }
                ps[k] = {sizeof(ws2_signal), live[k], s.voices, 0};
            }
            float *orow[kMaxCh];
            for (uint32_t c = 0; c < kMaxCh; ++c) orow[c] = &out_data[size_t(c) * kMaxBlock];
            ws2_signal_out outs[1] = {{sizeof(ws2_signal_out), orow, 1, 0, kMaxCh}};
            ws2_process ctx{};
            ctx.struct_size = sizeof(ctx);
            ctx.sample_rate = rate;
            ctx.channels = s.voices;
            ctx.input_count = IN_COUNT;
            ctx.output_count = 1;
            ctx.param_count = COUNT;
            ctx.inputs = inputs;
            ctx.outputs = outs;
            ctx.params = ps;
            ctx.frames = n;
            ctx.frame_position = abs;
            int code;
            {
                allocation_watch::Scope watch;
                code = d->process(state, &ctx);
                REQUIRE(watch.allocations() == 0); // 10: nothing allocates in process
            }
            REQUIRE(code == WS2_OK);
            REQUIRE(outs[0].channels == s.voices);
            for (uint32_t c = 0; c < s.voices; ++c)
                for (uint32_t i = 0; i < n; ++i) {
                    const float x = (outs[0].flags & WS2_CONSTANT) ? orow[c][0] : orow[c][i];
                    REQUIRE(std::isfinite(x));
                    out[c].push_back(x);
                }
        }
        return out;
    }
};
std::vector<Vec> render(const Spec &s, size_t frames) { Inst i(s.rate); return i.run(s, 0, frames); }
Vec render1(const Spec &s, size_t frames) { return render(s, frames)[0]; }

// ---- scripts ---------------------------------------------------------------------------------------------------
// Piecewise constant in seconds: the value of the last point at or before the sample (0 before the first point).
Src pw(double rate, std::vector<std::pair<double, float>> pts) {
    std::vector<std::pair<size_t, float>> v;
    for (auto &p : pts) v.push_back({size_t(std::llround(p.first * rate)), p.second});
    return [v](uint32_t, size_t i) {
        float x = 0.f;
        for (auto &e : v) { if (e.first <= i) x = e.second; else break; }
        return x;
    };
}
double hz_of(double pitch) { return 261.6255653 * std::pow(2., pitch); } // pitch 0 = C4
size_t S(double sec, double rate = 48000.) { return size_t(std::llround(sec * rate)); }

// ---- analysis --------------------------------------------------------------------------------------------------
double peak(const Vec &y, double rate, double t0, double t1) {
    double m = 0.;
    for (size_t i = S(t0, rate); i < std::min(S(t1, rate), y.size()); ++i) m = std::max(m, double(std::fabs(y[i])));
    return m;
}
double peak_all(const Vec &y) { return peak(y, 1., 0., double(y.size())); }
double rms(const Vec &y, double rate, double t0, double t1) {
    double s = 0.;
    size_t n = 0;
    for (size_t i = S(t0, rate); i < std::min(S(t1, rate), y.size()); ++i, ++n) s += double(y[i]) * y[i];
    return n ? std::sqrt(s / n) : 0.;
}
// Fundamental by normalised autocorrelation over n samples from `from`: the first local maximum within 10% of the
// best one, between fmin and fmax, refined by a parabola. 0 when the window is silent, -1 when it runs off the end.
double f0(const Vec &y, double rate, size_t from, size_t n, double fmin, double fmax) {
    const size_t lo = size_t(rate / fmax), hi = size_t(rate / fmin) + 1;
    if (from + n + hi + 2 >= y.size()) return -1.;
    std::vector<double> r(hi + 2, 0.);
    double e0 = 0.;
    for (size_t i = 0; i < n; ++i) e0 += double(y[from + i]) * y[from + i];
    if (e0 < 1e-12) return 0.;
    double best = -2.;
    for (size_t l = lo; l <= hi; ++l) {
        double s = 0., e1 = 0.;
        for (size_t i = 0; i < n; ++i) { s += double(y[from + i]) * y[from + i + l]; e1 += double(y[from + i + l]) * y[from + i + l]; }
        r[l] = s / std::sqrt(e0 * e1 + 1e-30);
        best = std::max(best, r[l]);
    }
    for (size_t l = std::max<size_t>(lo, 1) + 1; l < hi; ++l)
        if (r[l] >= r[l - 1] && r[l] > r[l + 1] && r[l] >= 0.9 * best) {
            const double a = r[l - 1], b = r[l], c = r[l + 1], den = a - 2 * b + c;
            const double off = den != 0. ? 0.5 * (a - c) / den : 0.;
            return rate / (double(l) + off);
        }
    return 0.;
}
double max_diff(const Vec &a, const Vec &b) {
    double m = a.size() == b.size() ? 0. : 1e9;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) m = std::max(m, double(std::fabs(a[i] - b[i])));
    return m;
}

// ---------------------------------------------------------------------------------------------------------------
// 1. Descriptor
// ---------------------------------------------------------------------------------------------------------------
struct Expect { const char *id; float minimum, maximum, initial; bool stepped; };
constexpr Expect kExpect[COUNT] = {
    {"waveform", 0.f, 1.f, 0.f, false},       {"cutoff", 200.f, 12000.f, 800.f, false},
    {"resonance", 0.f, 100.f, 55.f, false},   {"env_mod", 0.f, 100.f, 60.f, false},
    {"decay", 30.f, 3000.f, 400.f, false},    {"accent", 0.f, 100.f, 70.f, false},
    {"slide_time", 5.f, 500.f, 60.f, false},  {"level", -24.f, 12.f, -9.f, false},
    {"tune", -100.f, 100.f, 0.f, false},      {"transpose", -24.f, 24.f, 0.f, true},
    {"accent_decay", 30.f, 3000.f, 200.f, false}, {"attack", 0.f, 30.f, 0.f, false},
    {"accent_attack", 0.f, 30.f, 15.f, false}, {"amp_decay", 30.f, 4000.f, 1230.f, false},
    {"fb_highpass", 10.f, 400.f, 150.f, false}, {"slide_mode", 0.f, 2.f, 0.f, true}};
const char *const kInputIds[IN_COUNT] = {"pitch", "gate", "accent", "slide", "velocity", "trigger"};
const uint32_t kInputHints[IN_COUNT] = {WS2_PITCH, WS2_GATE, WS2_CV_UNI, WS2_CV_UNI, WS2_CV_UNI, WS2_TRIGGER};

void test_descriptor() {
    const ws2_descriptor *d = ws::Module<Mod>::descriptor();
    check(!std::strcmp(d->id, "essentials.acid_voice"), "descriptor id");
    check(!std::strcmp(d->name, "Acid Voice") && d->version == 1, "descriptor name and version");
    check(d->input_count == 6 && d->output_count == 1 && d->param_count == 16, "descriptor counts", d->input_count, d->output_count, d->param_count);
    for (uint32_t i = 0; i < IN_COUNT && i < d->input_count; ++i) {
        check(!std::strcmp(d->inputs[i].id, kInputIds[i]), "input id in order", i);
        check(d->inputs[i].hint == kInputHints[i], "input hint", i, d->inputs[i].hint, kInputHints[i]);
    }
    check(!std::strcmp(d->outputs[0].id, "out") && d->outputs[0].hint == WS2_AUDIO, "output is audio 'out'");
    for (uint32_t i = 0; i < COUNT && i < d->param_count; ++i) {
        const auto &p = d->params[i];
        const Expect &e = kExpect[i];
        check(!std::strcmp(p.id, e.id), std::string("param id and order: ") + e.id, i);
        check(p.legacy_index == i, "param legacy index follows the enum", i, p.legacy_index);
        check(p.minimum == e.minimum && p.maximum == e.maximum && p.initial == e.initial, std::string("param range and default: ") + e.id, p.minimum, p.maximum, p.initial);
        check(p.minimum < p.maximum && p.initial >= p.minimum && p.initial <= p.maximum, "param default in range", i);
        check(std::isfinite(p.minimum) && std::isfinite(p.maximum) && std::isfinite(p.initial), "param finite", i);
        if (p.taper == WS2_LOG) check(p.minimum > 0.f, "log param has a positive minimum", i);
        if (e.stepped) {
            check((p.flags & WS2_STEPPED) && !(p.flags & WS2_MODULATABLE), std::string("stepped param is stepped and not modulatable: ") + e.id, p.flags);
            check(p.step == 1.f, "stepped param steps by one", i, p.step);
        } else {
            check((p.flags & WS2_MODULATABLE) && !(p.flags & WS2_STEPPED), std::string("knob is modulatable: ") + e.id, p.flags);
        }
        check(p.flags & WS2_AUTOMATABLE, "param automatable", i);
    }
    // Memory: the tables come from the host's large memory; without it prepare fails and says so.
    ws2_memory m{};
    m.struct_size = sizeof(m);
    const ws2_config cfg{sizeof(cfg), 48000., kMaxBlock, kMaxCh, 1, nullptr, 0};
    check(d->memory_requirements(&cfg, &m) == WS2_OK && m.large_bytes >= sizeof(Shared), "memory_requirements covers the tables");
    Inst full;
    ws2_host stingy{sizeof(stingy), &full, [](void *ctx, size_t n, size_t align, uint32_t hint) -> void * {
        return hint == WS2_LARGE ? nullptr : Inst::alloc(ctx, n, align, hint);
    }};
    void *s = d->create(&stingy);
    check(s && d->prepare(s, &cfg, &stingy) != WS2_OK, "prepare refuses when there is no large memory");
    d->destroy(s);
    Inst low;
    const ws2_config slow{sizeof(slow), 4000., kMaxBlock, kMaxCh, 1, nullptr, 0};
    void *t = d->create(&low.host);
    check(t && d->prepare(t, &slow, &low.host) != WS2_OK, "prepare refuses a sample rate below 8 kHz");
    d->destroy(t);
}

// ---------------------------------------------------------------------------------------------------------------
// 2, 3. Silence, and a gated note
// ---------------------------------------------------------------------------------------------------------------
void test_silence() {
    Spec s;
    const auto y = render1(s, S(0.2)); // nothing patched at all
    check(peak_all(y) == 0.0, "no cables: exact silence", peak_all(y));
    Spec g;
    g.in.pitch = [](uint32_t, size_t) { return 0.f; };
    g.in.gate = [](uint32_t, size_t) { return 0.f; };
    const auto z = render1(g, S(0.2));
    check(peak_all(z) == 0.0, "gate low, never a note: exact silence", peak_all(z));
    // A note, then the gate low for good: silence returns and stays.
    Spec n;
    n.in.pitch = [](uint32_t, size_t) { return -1.f; };
    n.in.gate = pw(48000., {{0., 1.f}, {0.1, 0.f}});
    const auto w = render1(n, S(0.6));
    check(peak_all(w) > 0.05, "the note before the silence played", peak_all(w));
    check(peak(w, 48000., 0.45, 0.6) == 0.0, "after the note, exact silence", peak(w, 48000., 0.45, 0.6));
}

void test_note() {
    const double R = 48000.;
    Spec s; // default parameters
    s.in.pitch = [](uint32_t, size_t) { return -1.f; };
    s.in.gate = pw(R, {{0.05, 1.f}, {0.55, 0.f}});
    const auto y = render1(s, S(1.2));
    check(peak(y, R, 0., 0.049) == 0.0, "silent before the gate", peak(y, R, 0., 0.049));
    const double pk = peak_all(y);
    check(pk > 0.05 && pk <= 2.05, "gated note is audible and bounded", pk);
    const double early = rms(y, R, 0.05, 0.15), late = rms(y, R, 0.45, 0.55);
    check(early > 0.01, "note is not silent", early);
    check(late < early, "note decays while the gate is held", early, late);
    check(peak(y, R, 0.85, 1.2) < 1e-4, "silent within 0.3 s of the gate falling (default, no accent)", peak(y, R, 0.85, 1.2));
    // An accented note has the longer 50 ms release but must also be gone within 0.3 s.
    Spec a = s;
    a.in.accent = [](uint32_t, size_t) { return 1.f; };
    const auto ya = render1(a, S(1.2));
    check(peak(ya, R, 0.85, 1.2) < 1e-3, "below -60 dB within 0.3 s of the gate falling (accented, 50 ms release)", peak(ya, R, 0.85, 1.2));
    check(peak_all(ya) <= 2.05, "accented note bounded", peak_all(ya));
}

// ---------------------------------------------------------------------------------------------------------------
// 4. Accent and velocity
// ---------------------------------------------------------------------------------------------------------------
void test_accent() {
    const double R = 48000.;
    auto base = [&]() {
        Spec s;
        s.in.pitch = [](uint32_t, size_t) { return -1.f; };
        s.in.gate = pw(R, {{0.02, 1.f}, {0.5, 0.f}});
        return s;
    };
    const size_t N = S(0.8);
    Spec none = base();
    const auto y0 = render1(none, N);
    Spec hi = base();
    hi.in.accent = pw(R, {{0., 1.f}});
    const auto y1 = render1(hi, N);
    const double p0 = peak_all(y0), p1 = peak_all(y1);
    check(p1 > 1.3 * p0, "accent input high at the note start is louder", p0, p1);
    check(p1 <= 2.05, "accented peak is bounded", p1);
    // Latched: raising the input after the start changes nothing; dropping it after the start changes nothing.
    Spec late = base();
    late.in.accent = pw(R, {{0., 0.f}, {0.1, 1.f}, {0.3, 0.f}});
    check(max_diff(render1(late, N), y0) < 1e-6, "accent raised mid-note changes nothing", max_diff(render1(late, N), y0));
    Spec drop = base();
    drop.in.accent = pw(R, {{0., 1.f}, {0.1, 0.f}});
    check(max_diff(render1(drop, N), y1) < 1e-6, "accent dropped mid-note changes nothing", max_diff(render1(drop, N), y1));
    // Velocity: 100/127 (0.787) and above is an accent, 0.5 is not. Only read at the note start.
    auto with_velocity = [&](float at_start, float later) {
        Spec s = base();
        s.in.velocity = pw(R, {{0., at_start}, {0.2, later}});
        return render1(s, N);
    };
    check(max_diff(with_velocity(0.79f, 0.79f), y1) < 1e-6, "velocity 0.79 acts as accent", max_diff(with_velocity(0.79f, 0.79f), y1));
    check(max_diff(with_velocity(0.5f, 0.5f), y0) < 1e-6, "velocity 0.5 is not an accent", max_diff(with_velocity(0.5f, 0.5f), y0));
    check(max_diff(with_velocity(0.78f, 0.78f), y0) < 1e-6, "velocity 0.78 is below the threshold", max_diff(with_velocity(0.78f, 0.78f), y0));
    check(max_diff(with_velocity(1.f, 1.f), y1) < 1e-6, "velocity 1.0 acts as accent");
    check(max_diff(with_velocity(0.3f, 1.f), y0) < 1e-6, "velocity raised mid-note changes nothing");
    check(max_diff(with_velocity(1.f, 0.f), y1) < 1e-6, "velocity dropped mid-note changes nothing");
    // The accent knob scales it: 0 % accent gives no amplitude boost.
    Spec zero = hi;
    zero.p[ACCENT] = 0.f;
    check(peak_all(render1(zero, N)) < 1.15 * p0, "accent knob at 0 removes the boost", peak_all(render1(zero, N)), p0);
}

// ---------------------------------------------------------------------------------------------------------------
// 5. Slide
// ---------------------------------------------------------------------------------------------------------------
// One scenario: a held gate through three notes (A -2 at 0, B -1 at 0.4 s, C 0 at 0.7 s) unless a gate script is given.
struct Note { double t, pitch; };
struct Result { bool glided; double frac, attack; };
// How note n started. frac is how far the pitch had moved toward the new note after about 25 ms (1 means no glide at
// all; a 500 ms slide time leaves about a fifth), attack is the loudness of the 20 ms after the start over the 30 ms
// before it (about 1.5 or more for a fresh envelope, at or below 1 when the envelope just keeps running).
Result measure(const Vec &y, double R, const Note &prev, const Note &n) {
    const double fp = hz_of(prev.pitch), fn = hz_of(n.pitch);
    const double fe = f0(y, R, S(n.t + 0.002, R), S(0.05, R), 0.6 * std::min(fp, fn), 1.5 * std::max(fp, fn));
    Result r;
    r.frac = fe > 0. ? (fe - fp) / (fn - fp) : kNaN;
    r.attack = peak(y, R, n.t, n.t + 0.02) / std::max(1e-9, peak(y, R, n.t - 0.03, n.t));
    r.glided = r.frac < 0.6;
    return r;
}
void expect_glide(const Result &r, bool want, const std::string &what) {
    check(std::isfinite(r.frac), what + " (pitch measurable)", r.frac);
    check(r.glided == want, what, r.frac, r.attack);
    if (want) check(r.attack < 1.15, what + " (no fresh envelope)", r.frac, r.attack);
    else check(r.attack > 1.25, what + " (fresh envelope)", r.frac, r.attack);
}

Spec slide_spec(int mode, Src slide, Src gate = nullptr) {
    const double R = 48000.;
    Spec s;
    s.p = plain();
    s.p[SLIDE_TIME] = 500.f;
    s.p[DECAY] = 150.f;      // quick envelopes, so a fresh note is clearly louder than a decayed one
    s.p[AMP_DECAY] = 300.f;
    s.p[SLIDE_MODE] = float(mode);
    s.in.pitch = pw(R, {{0., -2.f}, {0.4, -1.f}, {0.7, 0.f}});
    s.in.gate = gate ? gate : pw(R, {{0., 1.f}, {1.0, 0.f}});
    s.in.slide = slide;
    return s;
}

void test_slide() {
    const double R = 48000.;
    const Note A{0., -2.}, B{0.4, -1.}, C{0.7, 0.};
    const size_t N = S(1.0);
    {   // Auto, slide patched: the flag on a note makes the NEXT note glide.
        auto y = render1(slide_spec(SLIDE_AUTO, pw(R, {{0., 1.f}, {0.1, 0.f}})), N);
        expect_glide(measure(y, R, A, B), true, "Auto: slide high on A glides into B");
        expect_glide(measure(y, R, B, C), false, "Auto: B carried no flag, C retriggers");
        y = render1(slide_spec(SLIDE_AUTO, pw(R, {{0., 0.f}})), N);
        expect_glide(measure(y, R, A, B), false, "Auto, patched but low: B retriggers");
        expect_glide(measure(y, R, B, C), false, "Auto, patched but low: C retriggers");
        y = render1(slide_spec(SLIDE_AUTO, pw(R, {{0.39, 1.f}, {0.5, 0.f}})), N);
        expect_glide(measure(y, R, A, B), false, "Auto: the flag on B does not glide into B");
        expect_glide(measure(y, R, B, C), true, "Auto: the flag on B glides into C");
        y = render1(slide_spec(SLIDE_AUTO, nullptr), N);
        expect_glide(measure(y, R, A, B), true, "Auto, slide unpatched: a pitch change under a held gate glides");
        expect_glide(measure(y, R, B, C), true, "Auto, slide unpatched: and again");
    }
    {   // Legato: a note started under a held gate always glides, patched or not, flag or not.
        auto y = render1(slide_spec(SLIDE_LEGATO, nullptr), N);
        expect_glide(measure(y, R, A, B), true, "Legato, unpatched: glides");
        y = render1(slide_spec(SLIDE_LEGATO, pw(R, {{0., 0.f}})), N);
        expect_glide(measure(y, R, A, B), true, "Legato, slide low: glides");
        expect_glide(measure(y, R, B, C), true, "Legato, slide low: glides again");
        y = render1(slide_spec(SLIDE_LEGATO, pw(R, {{0., 1.f}})), N);
        expect_glide(measure(y, R, A, B), true, "Legato, slide high: glides");
    }
    {   // Marks-this-note: the flag at the start of a note glides INTO that note.
        auto y = render1(slide_spec(SLIDE_THIS_NOTE, pw(R, {{0.4, 1.f}, {0.45, 0.f}})), N);
        expect_glide(measure(y, R, A, B), true, "This note: flag at B's start glides into B");
        expect_glide(measure(y, R, B, C), false, "This note: no flag at C's start, C retriggers");
        y = render1(slide_spec(SLIDE_THIS_NOTE, pw(R, {{0., 1.f}, {0.1, 0.f}})), N);
        expect_glide(measure(y, R, A, B), false, "This note: the flag on A does not glide into B");
        y = render1(slide_spec(SLIDE_THIS_NOTE, pw(R, {{0.7, 1.f}})), N);
        expect_glide(measure(y, R, B, C), true, "This note: flag at C's start glides into C");
        expect_glide(measure(y, R, A, B), false, "This note: B retriggers without a flag");
        y = render1(slide_spec(SLIDE_THIS_NOTE, nullptr), N);
        expect_glide(measure(y, R, A, B), true, "This note, unpatched: behaves like legato");
    }
    {   // The slide mode is a knob like any other: switching it between notes applies at the next note.
        Spec s = slide_spec(SLIDE_AUTO, pw(R, {{0., 0.f}}));
        s.change = [](size_t at, Params &p) { p[SLIDE_MODE] = at >= 24000 ? float(SLIDE_LEGATO) : float(SLIDE_AUTO); };
        const auto y = render1(s, N);
        expect_glide(measure(y, R, A, B), false, "mode Auto until 0.5 s: B retriggers");
        expect_glide(measure(y, R, B, C), true, "mode switched to Legato at 0.5 s: C glides");
    }
}

// Gate gaps: A (-2) for 0.3 s, a gap, then B (-1). Slide flag high on A (Auto) or on B (This note). `held` keeps the
// gate up through the gap instead (the reference for how loud a slide should be).
Vec gap_render(int mode, bool accent_a, double gap_ms, bool flag_on_b, bool held, double &tb_out) {
    const double R = 48000.;
    const double tb = 0.3 + gap_ms * 0.001;
    tb_out = tb;
    Spec s;
    s.p = plain();
    s.p[SLIDE_TIME] = 500.f;
    s.p[SLIDE_MODE] = float(mode);
    s.in.pitch = pw(R, {{0., -2.f}, {tb, -1.f}});
    s.in.gate = held ? pw(R, {{0., 1.f}, {tb + 0.4, 0.f}}) : pw(R, {{0., 1.f}, {0.3, 0.f}, {tb, 1.f}, {tb + 0.4, 0.f}});
    s.in.slide = flag_on_b ? pw(R, {{tb - 0.001, 1.f}, {tb + 0.05, 0.f}}) : pw(R, {{0., 1.f}, {0.1, 0.f}});
    if (accent_a) s.in.accent = pw(R, {{0., 1.f}, {0.1, 0.f}});
    return render1(s, S(tb + 0.55));
}
Result gap_case(int mode, bool accent_a, double gap_ms, bool flag_on_b = false) {
    const double R = 48000.;
    double tb = 0.;
    const auto y = gap_render(mode, accent_a, gap_ms, flag_on_b, false, tb);
    check(peak(y, R, tb + 0.05, tb + 0.3) > 0.01, "gap case: B is audible", peak(y, R, tb + 0.05, tb + 0.3));
    const double fp = hz_of(-2.), fn = hz_of(-1.);
    const double fe = f0(y, R, S(tb + 0.002, R), S(0.05, R), 0.6 * fp, 1.5 * fn);
    Result r;
    r.frac = fe > 0. ? (fe - fp) / (fn - fp) : kNaN;
    r.attack = 0.;
    r.glided = r.frac < 0.6;
    return r;
}
void test_slide_gate_gap() {
    // The flagged slide bridges a gate that fell for less than 30 ms (the voice must still be sounding).
    // (An unaccented note's voice falls asleep about 15 ms after the gate falls, so its window is shorter than 30 ms: an
    // accented note, with its 50 ms release, bridges up to 29 ms. Only the first is asserted for the plain note.)
    for (double gap : {1., 10., 25.}) {
        auto r = gap_case(SLIDE_AUTO, false, gap);
        check(r.glided, "Auto, normal note, flag on A, gate gap " + std::to_string(gap) + " ms: slides", r.frac);
    }
    for (double gap : {5., 15., 25.}) {
        auto r = gap_case(SLIDE_AUTO, true, gap);
        check(r.glided, "Auto, accented note, flag on A, gate gap " + std::to_string(gap) + " ms: slides", r.frac);
    }
    for (double gap : {40., 45., 80.}) {
        auto r = gap_case(SLIDE_AUTO, true, gap);
        check(std::isfinite(r.frac) && !r.glided, "Auto, accented note, gate gap " + std::to_string(gap) + " ms (over 30 ms): no slide", r.frac);
    }
    check(!gap_case(SLIDE_AUTO, false, 100.).glided, "Auto, normal note, gap 100 ms: no slide");
    check(gap_case(SLIDE_THIS_NOTE, true, 15., true).glided, "This note, flag on B, accented A, gap 15 ms: slides");
    check(!gap_case(SLIDE_THIS_NOTE, true, 45., true).glided, "This note, flag on B, gap 45 ms: no slide");
    check(!gap_case(SLIDE_THIS_NOTE, true, 15., false).glided, "This note, no flag on B, gap 15 ms: no slide");
    // Legato only slides under a held gate: a gate that fell, however briefly, makes a new note.
    check(!gap_case(SLIDE_LEGATO, true, 15., false).glided, "Legato: a gate gap is a new note, no slide");
}

// A slide that bridges a short gate gap keeps the amplitude envelope where it was at the gate fall, so it is about as
// loud as the same slide with the gate held (within 3 dB), and not the near-silence the 1 ms release would leave.
void test_slide_gap_level() {
    const double R = 48000.;
    for (bool accent : {false, true})
        for (double gap : accent ? std::vector<double>{10., 25.} : std::vector<double>{10.}) {
            double tb = 0., tb2 = 0.;
            const auto gapped = gap_render(SLIDE_AUTO, accent, gap, false, false, tb);
            const auto held = gap_render(SLIDE_AUTO, accent, gap, false, true, tb2);
            const double a = rms(gapped, R, tb + 0.05, tb + 0.25), b = rms(held, R, tb + 0.05, tb + 0.25);
            const double db = 20. * std::log10((a + 1e-12) / (b + 1e-12));
            check(b > 0.01 && std::fabs(db) < 3., std::string("slide across a ") + std::to_string(gap) + " ms gate gap keeps the held-gate level" + (accent ? " (accent)" : ""), db, a, b);
            check(gap_case(SLIDE_AUTO, accent, gap).glided, "(the slide across the gap did glide)", gap);
        }
}

// A trigger edge under a held gate: a note at the same pitch retriggers; one that moved the pitch glides (legato).
void test_trigger_under_gate() {
    const double R = 48000.;
    auto spec = [&](float pitch_at_trigger) {
        Spec s = slide_spec(SLIDE_LEGATO, nullptr);
        s.in.pitch = pw(R, {{0., -2.f}, {0.4, pitch_at_trigger}});
        s.in.trigger = pw(R, {{0.4, 1.f}, {0.405, 0.f}});
        return s;
    };
    auto attack = [&](const Vec &y) { return peak(y, R, 0.4, 0.42) / std::max(1e-9, peak(y, R, 0.37, 0.4)); };
    auto y = render1(spec(-2.f), S(0.8));
    check(attack(y) > 1.25, "trigger under a held gate at the same pitch retriggers (fresh envelope)", attack(y));
    y = render1(spec(-2.f + 0.005f), S(0.8)); // 6 cents: not a note change
    check(attack(y) > 1.25, "trigger under a held gate with a 6 cent change still retriggers", attack(y));
    y = render1(spec(-1.f), S(0.8));
    expect_glide(measure(y, R, {0., -2.}, {0.4, -1.}), true, "trigger under a held gate with a new pitch glides (legato)");
}

// A gate that drops for one sample (a lane steal in Notes to CV) while the pitch jumps still counts as legato (the tiny
// gap window is 2 ms); a 10 ms drop is a new note.
void test_tiny_gate_gap_legato() {
    const double R = 48000.;
    for (int mode : {int(SLIDE_LEGATO), int(SLIDE_AUTO)}) { // Auto with the slide input unpatched is legato too
        for (size_t drop : {size_t(1), size_t(48)}) { // 1 sample, 1 ms
            const size_t at = S(0.4, R);
            Spec s = slide_spec(mode, nullptr, [at, drop](uint32_t, size_t i) { return (i >= at && i < at + drop) || i >= S(1.0) ? 0.f : 1.f; });
            s.in.pitch = [at, drop](uint32_t, size_t i) { return i < at + drop ? -2.f : -1.f; };
            const auto y = render1(s, S(1.0));
            const double tb = double(at + drop) / R;
            expect_glide(measure(y, R, {0., -2.}, {tb, -1.}), true, "gate low for " + std::to_string(drop) + " sample(s) under a pitch jump (mode " + std::to_string(mode) + "): glides");
        }
        const size_t at = S(0.4, R), drop = S(0.010, R);
        Spec s = slide_spec(mode, nullptr, [at, drop](uint32_t, size_t i) { return (i >= at && i < at + drop) || i >= S(1.0) ? 0.f : 1.f; });
        s.in.pitch = [at, drop](uint32_t, size_t i) { return i < at + drop ? -2.f : -1.f; };
        const auto y = render1(s, S(1.0));
        expect_glide(measure(y, R, {0., -2.}, {double(at + drop) / R, -1.}), false, "gate low for 10 ms under a pitch jump (mode " + std::to_string(mode) + "): new note, no glide");
    }
}

// ---------------------------------------------------------------------------------------------------------------
// 6. Trigger only
// ---------------------------------------------------------------------------------------------------------------
void test_trigger() {
    const double R = 48000.;
    Spec s;
    s.in.pitch = [](uint32_t, size_t) { return -1.f; };
    s.in.trigger = pw(R, {{0.05, 1.f}, {0.055, 0.f}}); // gate cable absent
    const auto y = render1(s, S(0.6));
    check(peak(y, R, 0., 0.049) == 0.0, "trigger-only: silent before the trigger");
    check(rms(y, R, 0.06, 0.2) > 0.01, "trigger-only: a note plays", rms(y, R, 0.06, 0.2));
    check(peak(y, R, 0.2, 0.24) > 0.001, "trigger-only: still sounding 0.15 to 0.19 s after the trigger", peak(y, R, 0.2, 0.24));
    check(peak(y, R, 0.30, 0.6) < 1e-4, "trigger-only: over by about 0.2 s after the trigger", peak(y, R, 0.30, 0.6));
    // Two triggers: each starts a note.
    Spec t = s;
    t.in.trigger = pw(R, {{0.05, 1.f}, {0.055, 0.f}, {0.5, 1.f}, {0.505, 0.f}});
    const auto z = render1(t, S(0.9));
    check(peak(z, R, 0.5, 0.55) > 0.1 && peak(z, R, 0.8, 0.9) < 1e-4, "trigger-only: a second trigger plays a second note");
    // A long-held trigger (a gate-like signal on the trigger input) still plays only the short note.
    Spec h = s;
    h.in.trigger = pw(R, {{0.05, 1.f}, {0.6, 0.f}});
    const auto w = render1(h, S(0.7));
    check(peak(w, R, 0.35, 0.5) < 1e-4, "trigger held high: the note still ends after about 0.2 s", peak(w, R, 0.35, 0.5));
}

// ---------------------------------------------------------------------------------------------------------------
// 7. Pitch tracking
// ---------------------------------------------------------------------------------------------------------------
double played_hz(double pitch, double R, double expect, const std::function<void(Spec &)> &tweak = nullptr) {
    Spec s;
    s.rate = R;
    s.p = plain();
    s.p[CUTOFF] = 3000.f;
    s.in.pitch = [=](uint32_t, size_t) { return float(pitch); };
    s.in.gate = pw(R, {{0.01, 1.f}});
    if (tweak) tweak(s);
    const auto y = render1(s, S(0.6, R));
    return f0(y, R, S(0.15, R), S(0.08, R), 0.4 * expect, 2.5 * expect);
}
void test_pitch() {
    for (double R : {48000., 44100., 96000.}) {
        const double f = played_hz(-2., R, hz_of(-2.));
        check(std::fabs(f / 65.4064 - 1.) < 0.01, "C2 (pitch -2) is 65.41 Hz within 1 %", f, R);
        const double a = played_hz(0.75, R, 440.);
        check(std::fabs(a / 440. - 1.) < 0.01, "A4 (pitch 0.75) is 440 Hz within 1 %", a, R);
    }
    const double base = hz_of(-2.);
    double f = played_hz(-2., 48000., 2 * base, [](Spec &s) { s.p[TRANSPOSE] = 12.f; });
    check(std::fabs(f / (2 * base) - 1.) < 0.01, "transpose +12 doubles the frequency", f, 2 * base);
    f = played_hz(-2., 48000., base * std::pow(2., -7. / 12.), [](Spec &s) { s.p[TRANSPOSE] = -7.f; });
    check(std::fabs(f / (base * std::pow(2., -7. / 12.)) - 1.) < 0.01, "transpose -7", f);
    f = played_hz(-2., 48000., base * std::pow(2., 1. / 12.), [](Spec &s) { s.p[TUNE] = 100.f; });
    check(std::fabs(f / (base * std::pow(2., 1. / 12.)) - 1.) < 0.01, "tune +100 ct is one semitone up", f);
    f = played_hz(-2., 48000., base * std::pow(2., -0.5 / 12.), [](Spec &s) { s.p[TUNE] = -50.f; });
    check(std::fabs(f / (base * std::pow(2., -0.5 / 12.)) - 1.) < 0.01, "tune -50 ct", f);
    f = played_hz(-2., 48000., base * 4. * std::pow(2., 0.5 / 12.), [](Spec &s) { s.p[TRANSPOSE] = 24.f; s.p[TUNE] = 50.f; });
    check(std::fabs(f / (base * 4. * std::pow(2., 0.5 / 12.)) - 1.) < 0.01, "transpose +24 and tune +50", f);
}

// ---------------------------------------------------------------------------------------------------------------
// 8. Channels, rates, block sizes
// ---------------------------------------------------------------------------------------------------------------
// Each channel plays its own pitch and gate times; odd channels accent the first note.
Inputs poly_inputs(double R) {
    Inputs in;
    in.pitch = [R](uint32_t c, size_t i) {
        const double t = double(i) / R, off = 0.005 * c;
        return float(t < 0.12 + off ? -1. + 0.1 * c : -0.5 + 0.05 * c);
    };
    in.gate = [R](uint32_t c, size_t i) {
        const double t = double(i) / R, off = 0.005 * c;
        return (t >= off && t < 0.1 + off) || (t >= 0.12 + off && t < 0.2) ? 1.f : 0.f;
    };
    in.accent = [](uint32_t c, size_t i) { return (c & 1) && i < 100 ? 1.f : 0.f; };
    return in;
}
void test_channels_rates_blocks() {
    for (double R : {44100., 48000., 96000.})
        for (uint32_t ch : {1u, 4u, 16u}) {
            std::vector<Vec> ref;
            for (uint32_t block : {256u, 1u, 7u, 64u}) {
                Spec s;
                s.rate = R;
                s.voices = ch;
                s.block = block;
                s.in = poly_inputs(R);
                const auto y = render(s, S(0.3, R));
                check(y.size() == ch, "channel count preserved", ch);
                for (uint32_t c = 0; c < ch; ++c) {
                    check(peak_all(y[c]) > 0.01 && peak_all(y[c]) <= 2.05, "every channel plays and is bounded", c, peak_all(y[c]), R);
                    check(peak(y[c], R, 0.28, 0.3) < 1e-4, "every channel ends", c, peak(y[c], R, 0.28, 0.3));
                }
                if (block == 256) { ref = y; continue; }
                double worst = 0.;
                for (uint32_t c = 0; c < ch; ++c) worst = std::max(worst, max_diff(y[c], ref[c]));
                check(worst < 1e-4, "block-size invariant (vs 256)", worst, block, R);
            }
            // Independence: a channel in the mix equals the same channel rendered alone.
            for (uint32_t c : {0u, ch / 2, ch - 1}) {
                Spec one;
                one.rate = R;
                one.block = 64;
                const Inputs all = poly_inputs(R);
                one.in.pitch = [all, c](uint32_t, size_t i) { return all.pitch(c, i); };
                one.in.gate = [all, c](uint32_t, size_t i) { return all.gate(c, i); };
                one.in.accent = [all, c](uint32_t, size_t i) { return all.accent(c, i); };
                const auto alone = render1(one, S(0.3, R));
                check(max_diff(alone, ref[c]) < 1e-4, "channels are independent", c, max_diff(alone, ref[c]), R);
            }
            // A smoke check that the channels are not copies of each other.
            if (ch > 1) check(max_diff(ref[0], ref[ch - 1]) > 0.01, "channels differ when their pitch differs", ch);
        }
}

// A channel that goes away is fully reset: when it comes back it holds no note and no tail.
void test_channel_drop() {
    Inst i;
    Spec s;
    s.voices = 4;
    s.in.pitch = [](uint32_t c, size_t) { return -1.f + 0.2f * c; };
    s.in.gate = [](uint32_t, size_t) { return 1.f; };
    const auto before = i.run(s, 0, S(0.1));
    check(peak_all(before[2]) > 0.1, "channel 2 plays before the drop");
    s.voices = 1;
    i.run(s, S(0.1), 64);
    s.voices = 4;
    s.in.gate = [](uint32_t, size_t) { return 0.f; };
    const auto after = i.run(s, S(0.1) + 64, S(0.3));
    for (uint32_t c = 1; c < 4; ++c) check(peak_all(after[c]) == 0.0, "a channel that went away comes back silent", c, peak_all(after[c]));
}

// ---------------------------------------------------------------------------------------------------------------
// 9. State
// ---------------------------------------------------------------------------------------------------------------
using Bytes = std::vector<uint8_t>;
Bytes save(const Inst &i) {
    Bytes b;
    ws2_writer w{sizeof(w), &b, [](void *ctx, const void *p, uint32_t n) -> int {
        auto &v = *static_cast<Bytes *>(ctx);
        v.insert(v.end(), static_cast<const uint8_t *>(p), static_cast<const uint8_t *>(p) + n);
        return WS2_OK;
    }};
    REQUIRE(i.d->save_state(i.state, &w) == WS2_OK);
    return b;
}
int load(Inst &i, const Bytes &b) {
    struct Cursor { const Bytes *b; size_t at; } c{&b, 0};
    ws2_reader r{sizeof(r), &c, [](void *ctx, void *p, uint32_t n) -> int {
        auto &k = *static_cast<Cursor *>(ctx);
        if (k.at + n > k.b->size()) return WS2_INVALID;
        std::memcpy(p, k.b->data() + k.at, n);
        k.at += n;
        return WS2_OK;
    }, uint32_t(b.size())};
    return i.d->load_state(i.state, &r);
}

Spec state_spec(int mode) {
    const double R = 48000.;
    Spec s;
    s.voices = 4;
    s.block = 64;
    s.p = plain();
    s.p[SLIDE_TIME] = 500.f;
    s.p[SLIDE_MODE] = float(mode);
    s.in.pitch = [R](uint32_t c, size_t i) { return float((double(i) / R < 0.35 ? -2. : -1.) + 0.2 * c); };
    s.in.gate = [R](uint32_t, size_t i) { return double(i) / R < 1.0 ? 1.f : 0.f; };
    s.in.accent = [](uint32_t c, size_t) { return c == 1 ? 1.f : 0.f; };
    s.in.slide = [R](uint32_t, size_t i) { return double(i) / R < 0.05 ? 1.f : 0.f; }; // flag on the first note
    return s;
}
void test_state() {
    for (int mode : {int(SLIDE_AUTO), int(SLIDE_LEGATO), int(SLIDE_THIS_NOTE)}) {
        const Spec s = state_spec(mode);
        Inst a;
        a.run(s, 0, S(0.3)); // mid-note, slide flag pending, one channel accented
        const Bytes bytes = save(a);
        check(bytes.size() > 16, "state has content mid-note", double(bytes.size()));
        Inst b, fresh;
        check(load(b, bytes) == WS2_OK, "load_state into a fresh instance", mode);
        const size_t n = S(0.1) + 2000; // runs through the pitch jump at 0.35 s
        const auto ya = a.run(s, S(0.3), n);
        const auto yb = b.run(s, S(0.3), n);
        const auto yf = fresh.run(s, S(0.3), n);
        double worst = 0., control = 0.;
        for (uint32_t c = 0; c < s.voices; ++c) { worst = std::max(worst, max_diff(ya[c], yb[c])); control = std::max(control, max_diff(ya[c], yf[c])); }
        check(worst < 1e-6, "restored instance continues identically", worst, mode);
        check(control > 1e-3, "(control) a fresh instance does not continue identically", control, mode);
    }
    // An idle instance's state is small and loads; channels that never played stay idle.
    Inst quiet;
    const Bytes empty = save(quiet);
    Inst other;
    check(load(other, empty) == WS2_OK, "an idle instance's state loads");
}

void test_state_refusals() {
    const Spec s = state_spec(SLIDE_AUTO);
    Inst a;
    a.run(s, 0, S(0.3));
    const Bytes good = save(a);
    Bytes v99 = good;
    v99[0] = 99; v99[1] = v99[2] = v99[3] = 0;
    Inst b;
    check(load(b, v99) == WS2_UNSUPPORTED, "unknown version refused with WS2_UNSUPPORTED");
    const Bytes future = {2, 0, 0, 0};
    check(load(b, future) == WS2_UNSUPPORTED, "version 2 refused with WS2_UNSUPPORTED");
    // Truncated at every kind of place; the instance must not change.
    Inst control;
    control.run(s, 0, S(0.3)); // the same history as b's
    b.run(s, 0, S(0.3));
    for (size_t keep : {size_t(0), size_t(3), size_t(4), size_t(7), size_t(12), size_t(15), size_t(16), size_t(20), good.size() / 2, good.size() - 1}) {
        const Bytes cut(good.begin(), good.begin() + std::min(keep, good.size()));
        const int code = load(b, cut);
        check(code == WS2_INVALID, "truncated state refused with WS2_INVALID", double(keep), code);
    }
    // Corrupt fields are refused too.
    Bytes badflag = good;
    badflag[16] = 7; // the first lane's gate flag must be 0 or 1
    check(load(b, badflag) == WS2_INVALID, "a flag value of 7 is refused");
    Bytes nanrate = good;
    for (int k = 0; k < 8; ++k) nanrate[4 + k] = (k == 6) ? 0xf8 : (k == 7 ? 0x7f : 0x00); // a NaN sample rate
    check(load(b, nanrate) == WS2_INVALID, "a NaN sample rate is refused");
    Bytes toomany = good;
    toomany[12] = 99;
    check(load(b, toomany) == WS2_INVALID, "a channel count above 16 is refused");
    Inst r44(44100.);
    check(load(r44, good) == WS2_INVALID, "a 48 kHz state into a 44.1 kHz instance is refused");
    // A wild voice value (the oscillator phase must lie inside the 2048-point table) is refused. Layout: version, rate,
    // n (16 bytes), then per lane four flags, last_pitch, note_pitch, trigger_left, gap (32 bytes), then the voice:
    // four flags and the quiet counter (20), key, osc_freq, slew (24), phase at byte 92.
    {
        double seen = 0.;
        std::memcpy(&seen, &good[92], 8);
        check(seen >= 0. && seen < 2048. && seen != 0., "(layout) the phase sits at byte 92 of the state", seen);
        for (double wild : {5000., -3., 1e300}) {
            Bytes bad = good;
            std::memcpy(&bad[92], &wild, 8);
            check(load(b, bad) == WS2_INVALID, "a wild oscillator phase in the state is refused", wild);
        }
    }
    // None of that changed b: it keeps rendering exactly what the control instance renders.
    const auto yb = b.run(s, S(0.3), S(0.15));
    const auto yc = control.run(s, S(0.3), S(0.15));
    double worst = 0.;
    for (uint32_t c = 0; c < s.voices; ++c) worst = std::max(worst, max_diff(yb[c], yc[c]));
    check(worst == 0.0, "refused loads left the instance unchanged", worst);
    {
        Bytes inrange = good;
        const double ok = 100.5;
        std::memcpy(&inrange[92], &ok, 8);
        check(load(b, inrange) == WS2_OK, "(control) an in-range phase loads");
    }
}

// ---------------------------------------------------------------------------------------------------------------
// 10. No allocation across every slide mode (the harness checks every process call; this makes a busy script and
//     proves the watch itself is alive).
// ---------------------------------------------------------------------------------------------------------------
int *volatile g_probe;
void test_allocation() {
    {   // the watch counts a real allocation
        allocation_watch::Scope watch;
        g_probe = new int(3);
        const bool counted = watch.allocations() >= 1;
        delete g_probe;
        check(counted, "the allocation watch counts operator new");
    }
    const double R = 48000.;
    for (int mode : {int(SLIDE_AUTO), int(SLIDE_LEGATO), int(SLIDE_THIS_NOTE)}) {
        Spec s;
        s.voices = 16;
        s.block = 128;
        s.p = defaults();
        s.p[SLIDE_MODE] = float(mode);
        s.in = poly_inputs(R);
        s.in.slide = [](uint32_t c, size_t i) { return ((i / 2000 + c) & 1) ? 1.f : 0.f; };
        s.in.velocity = [](uint32_t c, size_t i) { return ((i / 3000 + c) & 1) ? 0.9f : 0.4f; };
        s.in.trigger = [](uint32_t c, size_t i) { return (i % 5000 == 0 && (c & 2)) ? 1.f : 0.f; };
        s.change = [](size_t at, Params &p) { p[CUTOFF] = 300.f + float(at % 9000); p[TRANSPOSE] = float(int(at / 1000) % 5 - 2); };
        const auto y = render(s, S(0.5)); // run() REQUIREs zero allocations on every call
        check(peak_all(y[3]) > 0.01, "busy script plays", mode);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// 11. Extremes and hostile input
// ---------------------------------------------------------------------------------------------------------------
uint32_t lcg(uint32_t &x) { x = x * 1664525u + 1013904223u; return x >> 8; }
float hostile_value(uint32_t &r) {
    switch (lcg(r) % 10) {
    case 0: return kNaN;
    case 1: return kInf;
    case 2: return -kInf;
    case 3: return 1e30f;
    case 4: return -1e30f;
    case 5: return 0.f;
    case 6: return 1.f;
    case 7: return float(lcg(r) % 2001) * 0.002f - 2.f;
    case 8: return 0.9f;
    default: return -0.3f;
    }
}
// A source that holds one random value for 1..400 samples at a time per channel (stateful: use it once).
Src hostile_src(uint32_t seed, bool pitchlike = false) {
    struct St { uint32_t r = 0; size_t until = 0; float v = 0.f; };
    auto st = std::make_shared<std::array<St, kMaxCh>>();
    for (uint32_t c = 0; c < kMaxCh; ++c) (*st)[c].r = seed * 7919u + c * 104729u + 1u;
    return [st, pitchlike](uint32_t c, size_t i) {
        St &s = (*st)[c];
        if (i >= s.until) {
            s.v = hostile_value(s.r);
            if (pitchlike && std::isfinite(s.v) && lcg(s.r) % 2) s.v = float(lcg(s.r) % 5) - 2.f;
            s.until = i + 1 + lcg(s.r) % 400;
        }
        return s.v;
    };
}
void bounded(const std::vector<Vec> &y, const std::string &what) {
    for (auto &ch : y) {
        const double p = peak_all(ch);
        check(std::isfinite(p) && p <= 2.05, what, p);
    }
}
void test_extremes() {
    // Every knob alone at both ends (and out of range, NaN, infinite) with a patched note.
    for (uint32_t k = 0; k < COUNT; ++k)
        for (float v : {kExpect[k].minimum, kExpect[k].maximum, kExpect[k].minimum - 1e6f, kExpect[k].maximum + 1e6f, kNaN, kInf, -kInf}) {
            Spec s;
            s.p = defaults();
            s.p[k] = v;
            s.in.pitch = pw(48000., {{0., -1.f}, {0.2, -0.5f}});
            s.in.gate = pw(48000., {{0.01, 1.f}, {0.3, 0.f}, {0.32, 1.f}, {0.5, 0.f}});
            s.in.accent = pw(48000., {{0., 1.f}, {0.1, 0.f}});
            s.in.slide = pw(48000., {{0., 1.f}, {0.1, 0.f}});
            bounded({render1(s, S(0.7))}, std::string("extreme knob, alone: ") + kExpect[k].id + " = " + std::to_string(v));
        }
    // All at the maxima (hot level, resonance and accent), all at the minima.
    for (int which = 0; which < 2; ++which) {
        Spec s;
        s.voices = 2;
        for (uint32_t k = 0; k < COUNT; ++k) s.p[k] = which ? kExpect[k].maximum : kExpect[k].minimum;
        s.p[SLIDE_MODE] = 1.f;
        s.in.pitch = pw(48000., {{0., -3.f}, {0.2, 2.f}});
        s.in.gate = pw(48000., {{0.01, 1.f}});
        s.in.accent = pw(48000., {{0., 1.f}});
        bounded(render(s, S(0.6)), which ? "all knobs max" : "all knobs min");
    }
    // Random CV (NaN, infinities, huge values, note after note) and random parameters every block.
    for (uint32_t seed = 1; seed <= 4; ++seed) {
        Spec s;
        s.voices = 16;
        s.block = 64 + seed * 17;
        s.in.pitch = hostile_src(seed, true);
        s.in.gate = hostile_src(seed + 10);
        s.in.accent = hostile_src(seed + 20);
        s.in.slide = hostile_src(seed + 30);
        s.in.velocity = hostile_src(seed + 40);
        s.in.trigger = hostile_src(seed + 50);
        auto rnd = std::make_shared<uint32_t>(seed * 31u);
        s.change = [rnd](size_t, Params &p) {
            for (uint32_t k = 0; k < COUNT; ++k) {
                switch (lcg(*rnd) % 9) {
                case 0: p[k] = kExpect[k].minimum; break;
                case 1: p[k] = kExpect[k].maximum; break;
                case 2: p[k] = kNaN; break;
                case 3: p[k] = kInf; break;
                case 4: p[k] = -1e9f; break;
                case 5: p[k] = 1e9f; break;
                default: p[k] = kExpect[k].minimum + (kExpect[k].maximum - kExpect[k].minimum) * (lcg(*rnd) % 1001) / 1000.f; break;
                }
            }
        };
        bounded(render(s, S(0.5)), "hostile CV and parameters, random each block");
    }
    // Hostile parameter rows (a cable on every knob), sample by sample.
    {
        Spec s;
        s.voices = 4;
        s.in.pitch = pw(48000., {{0., -1.f}});
        s.in.gate = pw(48000., {{0.01, 1.f}, {0.4, 0.f}});
        for (uint32_t k = 0; k < COUNT; ++k) s.rows[k] = hostile_src(100 + k);
        bounded(render(s, S(0.5)), "hostile parameter rows");
    }
}

// ---------------------------------------------------------------------------------------------------------------
// 12. Reset
// ---------------------------------------------------------------------------------------------------------------
void test_reset() {
    const double R = 48000.;
    Spec s;
    s.voices = 3;
    s.in.pitch = [](uint32_t c, size_t) { return -1.f + 0.3f * c; };
    s.in.gate = pw(R, {{0.01, 1.f}});
    s.in.accent = [](uint32_t c, size_t) { return c == 2 ? 1.f : 0.f; };
    Inst i;
    const auto before = i.run(s, 0, S(0.2));
    check(peak_all(before[0]) > 0.1, "a note is playing before reset");
    i.d->reset(i.state);
    Spec quiet = s;
    quiet.in.gate = [](uint32_t, size_t) { return 0.f; };
    quiet.in.accent = nullptr;
    const auto after = i.run(quiet, S(0.2), S(0.2));
    for (auto &ch : after) check(peak_all(ch) == 0.0, "reset returns to exact silence", peak_all(ch));
    // And a note after reset is the note of a brand-new instance, bit for bit.
    Inst fresh;
    const auto y0 = fresh.run(s, 0, S(0.3));
    const auto y1 = i.run(s, 0, S(0.3));
    double worst = 0.;
    for (uint32_t c = 0; c < s.voices; ++c) worst = std::max(worst, max_diff(y0[c], y1[c]));
    check(worst < 1e-6, "after reset a note matches a fresh instance", worst);
}

} // namespace

int main() {
    struct T { const char *name; void (*fn)(); };
    const T tests[] = {{"descriptor", test_descriptor},
                       {"silence", test_silence},
                       {"gated note", test_note},
                       {"accent and velocity", test_accent},
                       {"slide modes", test_slide},
                       {"slide across gate gaps", test_slide_gate_gap},
                       {"slide level across a gate gap", test_slide_gap_level},
                       {"trigger under a held gate", test_trigger_under_gate},
                       {"tiny gate gap is legato", test_tiny_gate_gap_legato},
                       {"trigger only", test_trigger},
                       {"pitch tracking", test_pitch},
                       {"channels, rates, block sizes", test_channels_rates_blocks},
                       {"channel count drops", test_channel_drop},
                       {"state round trip", test_state},
                       {"state refusals", test_state_refusals},
                       {"allocation", test_allocation},
                       {"extremes and hostile input", test_extremes},
                       {"reset", test_reset}};
    for (const T &t : tests) {
        const int before = g_failures;
        t.fn();
        std::printf("%-32s %s\n", t.name, g_failures == before ? "ok" : "FAILED");
        std::fflush(stdout);
    }
    if (g_failures) {
        std::fprintf(stderr, "abi2_acid_voice_tests: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("abi2_acid_voice_tests: all passed\n");
    return 0;
}

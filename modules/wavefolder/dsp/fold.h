// SPDX-License-Identifier: GPL-3.0-only
// Wavefolder kernel (essentials.wavefolder): layer-1 sound code in the core2 sense (core2/docs/contract-a.md),
// so it moves to core2/modules/wavefolder/dsp/ unchanged. Standard library only: no SDK, ports, IDs, events,
// allocation, locks, I/O or writable statics; everything it needs is an argument. The caller owns the memory:
// a Tables (about 0.25 MB; fill once with build(), then read-only and shareable), a Taps (build() once), and
// one Voice per voice (brace defaults, no constructors). A future complex oscillator, or Ember's Fold, can
// reuse it as is. Every curve and constant is traced in DESIGN.md.
// Realtime: Voice::tick and Voice::select never allocate, lock, log or throw.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace fold {

constexpr double kPi = 3.14159265358979323846;

// Folding curves. The order is the module's `mode` parameter and is permanent once on main.
enum Mode : int { CELLS, SERGE, LOCKHART, TRIANGLE, SINE, kModes };
constexpr int kSergeStages = 3;
constexpr double kSergeGain = 4.;

// ---------------------------------------------------------------------------------------------
// Raw circuit curves (input and output in the circuit's own units). Each is memoryless, so a whole
// cascade is still one curve of the input, which the table below can hold.
// ---------------------------------------------------------------------------------------------
namespace raw {
// Lambert W, principal branch, for z >= 0 (Halley's method; 3-5 iterations from a log start).
inline double lambert_w(double z) {
    if (z <= 0.) return 0.;
    double w = z < 1. ? z * (1. - z + 1.5 * z * z) : std::log(z) - std::log(std::max(1e-300, std::log(z)));
    if (z < 1. && w < 0.) w = 0.;
    for (int k = 0; k < 40; ++k) {
        const double e = std::exp(w), f = w * e - z;
        const double next = w - f / (e * (w + 1.) - (w + 2.) * f / (2. * w + 2.));
        if (std::abs(next - w) <= 1e-15 * (1. + std::abs(next))) { w = next; break; }
        w = next;
    }
    return w;
}
// Buchla 259-style timbre circuit (Esqueda, Pöntynen, Välimäki, Parker, DAFx 2017, eqs 13-18): the input
// plus five parallel cells. Each cell is a dead band then a straight line; the mix signs alternate, so the
// sum folds. Volts, 6 V supply. The paper's fixed 1.33 kHz tone filter is left out (it is not memoryless).
inline double cells(double v) {
    struct Cell { double gain, bias, threshold, mix; };
    static constexpr Cell cell[5] = {{.8333, .5000, .6000, -12.000}, {.3768, 1.1281, 2.9940, -27.777},
                                     {.2829, 1.5446, 5.4600, -21.428}, {.5743, 1.0338, 1.8000, 17.647},
                                     {.2673, 1.0907, 4.0800, 36.363}};
    const double s = v < 0. ? -1. : 1.;
    double sum = 5. * v;
    for (const Cell &k : cell)
        if (std::abs(v) > k.threshold) sum += k.mix * (k.gain * v - k.bias * s);
    return sum;
}
// W0(D e^(L)) with L given, for huge exponents too (log domain, asymptotic start, Newton on w + ln w = ln z).
inline double lambert_w_exp(double log_d, double l) {
    const double lz = log_d + l;
    if (lz < 600.) return lambert_w(std::exp(lz));
    double w = lz - std::log(lz) + std::log(lz) / lz;
    for (int k = 0; k < 6; ++k) w = w - (w + std::log(w) - lz) / (1. + 1. / w);
    return w;
}
// One Lockhart stage (Esqueda, Pöntynen, Parker, Bilbao, Applied Sciences 2017, eq 28), volts:
// Vout = alpha Vin - lambda eta VT W0(Delta e^(lambda beta Vin)).
inline double lockhart_stage(double v) {
    constexpr double RL = 7.5e3, R = 15e3, VT = 25.864e-3, Is = 1e-17, eta = 1.;
    constexpr double alpha = 2. * RL / R, beta = (2. * RL + R) / (eta * VT * R);
    const double delta = RL * Is / (eta * VT), s = v < 0. ? -1. : 1.;
    // The W0(Delta) term at Vin = 0 is taken out, so the curve passes through 0 without a step.
    return alpha * v - s * eta * VT * (lambert_w_exp(std::log(delta), s * beta * v) - lambert_w(delta));
}
// The paper's cascade: four stages, about 1/3 in and 3 between (workshop voicing; see DESIGN.md).
inline double lockhart(double v) {
    v *= 1. / 3.;
    for (int k = 0; k < 4; ++k) v = 3. * lockhart_stage(v);
    return v;
}
// One Serge stage (same paper, eq 39): Vout = Vin - 2 lambda eta VT W0((R1 Is / (eta VT)) e^(lambda Vin / (eta VT))).
// Diode constants: a generic small-signal silicon diode (the paper's table was not checked; see DESIGN.md).
inline double serge_stage(double v) {
    constexpr double R1 = 33e3, VT = 25.864e-3, Is = 2.52e-9, eta = 1.752;
    const double s = v < 0. ? -1. : 1.;
    const double c = R1 * Is / (eta * VT); // the W0(c) term at Vin = 0 is taken out, as for the Lockhart
    return v - 2. * s * eta * VT * (lambert_w_exp(std::log(c), s * v / (eta * VT)) - lambert_w(c));
}
// Cascade with a gain between stages, as the paper does ad hoc (workshop voicing).
inline double serge(double v) {
    for (int k = 0; k < kSergeStages; ++k) v = kSergeGain * serge_stage(v);
    return v;
}
inline double triangle(double x) { // period 4, f(x) = x on [-1, 1]
    const double p = x + 1.;
    const double m = p - 4. * std::floor(p * .25); // 0..4
    return m < 2. ? m - 1. : 3. - m;
}
inline double sine(double x) { return std::sin(.5 * kPi * x); }
inline double curve(int mode, double v) {
    switch (mode) {
    case CELLS: return cells(v);
    case SERGE: return serge(v);
    case LOCKHART: return lockhart(v);
    case TRIANGLE: return triangle(v);
    default: return sine(v);
    }
}
} // namespace raw

// ---------------------------------------------------------------------------------------------
// Normalised tables. For every mode, f(x) is the raw curve with its input scaled so the first fold
// (the first peak) is at x = 1 and its output scaled so the largest peak is 1. f is held as a dense
// piecewise-linear table; F, its exact antiderivative (piecewise quadratic), feeds first-order ADAA
// (Parker, Zavalishin, Le Bivic 2016; Bilbao, Esqueda, Parker, Välimäki 2017).
// ---------------------------------------------------------------------------------------------
constexpr double kRange = 16.;          // the table covers x in [-kRange, kRange]; beyond, f holds its end value
constexpr int kPoints = 4096;           // intervals; step 1/128
constexpr double kStep = 2. * kRange / kPoints;
constexpr double kInvStep = 1. / kStep;

struct Table {
    float f[kPoints + 1];
    double F[kPoints + 1];
    double in_scale = 1., out_scale = 1.; // x -> circuit units, circuit units -> normalised
    double value(double x) const {
        const double p = (std::clamp(x, -kRange, kRange) + kRange) * kInvStep;
        const int i = std::min(int(p), kPoints - 1);
        const double t = p - i;
        return f[i] + (double(f[i + 1]) - f[i]) * t;
    }
    // Past the ends f holds its end value, so F continues as a straight line there.
    double integral(double x) const {
        if (x >= kRange) return F[kPoints] + double(f[kPoints]) * (x - kRange);
        if (x <= -kRange) return F[0] + double(f[0]) * (x + kRange);
        const double p = (x + kRange) * kInvStep;
        const int i = std::min(int(p), kPoints - 1);
        const double t = p - i, a = f[i], b = f[i + 1];
        return F[i] + kStep * t * (a + .5 * (b - a) * t);
    }
};
// Where each raw curve's first fold is (its first local maximum on v > 0), in the curve's own units.
// Found by first_peak() and stored, so build() stays cheap; the kernel tests recompute them.
constexpr double kFirstPeak[kModes] = {0.60000000000000009, 0.020992094396432688, 0.039609832430967745, 1.0, 1.0};

// The first local maximum of a raw curve on v > 0, found on a fine grid and refined. Slow (milliseconds):
// for the tests and for adding a curve, never for build().
inline double first_peak(int mode) {
    double v = 1e-4, prev = raw::curve(mode, v), step = 1e-3;
    for (int k = 0; k < 200000; ++k) {
        const double nv = v + step, y = raw::curve(mode, nv);
        if (y < prev) break;
        v = nv;
        prev = y;
        step *= 1.0005;
    }
    double lo = std::max(1e-6, v - 2. * step), hi = v + 2. * step; // golden-section refine
    for (int k = 0; k < 80; ++k) {
        const double a = lo + (hi - lo) * .382, b = lo + (hi - lo) * .618;
        if (raw::curve(mode, a) < raw::curve(mode, b)) lo = a; else hi = b;
    }
    return .5 * (lo + hi);
}

// Fill one table: one pass of the raw curve (F is the scratch), normalise into f, then integrate.
inline void build(Table &t, int mode) {
    t.in_scale = kFirstPeak[mode];
    double peak = 0.;
    for (int i = 0; i <= kPoints; ++i) {
        t.F[i] = raw::curve(mode, (-kRange + i * kStep) * t.in_scale);
        peak = std::max(peak, std::abs(t.F[i]));
    }
    t.out_scale = peak > 0. ? 1. / peak : 1.;
    for (int i = 0; i <= kPoints; ++i) t.f[i] = float(t.F[i] * t.out_scale);
    // F(0) = 0: integrate from the middle out, so F stays small and symmetric (better precision).
    const int mid = kPoints / 2;
    t.F[mid] = 0.;
    for (int i = mid; i < kPoints; ++i) t.F[i + 1] = t.F[i] + .5 * kStep * (double(t.f[i]) + t.f[i + 1]);
    for (int i = mid; i > 0; --i) t.F[i - 1] = t.F[i] - .5 * kStep * (double(t.f[i]) + t.f[i - 1]);
}

// Every curve. The caller provides the memory (the module: host memory in prepare) and calls build() once on
// a control thread (about 5 ms); after that it is read-only, so voices, or instances, may share one.
struct Tables {
    Table mode[kModes];
    void build() {
        for (int m = 0; m < kModes; ++m) fold::build(mode[m], m);
    }
};

// First-order ADAA on one table: y = (F(x) - F(x1)) / (x - x1), or f at the midpoint when x is close to x1.
struct Adaa {
    double x1 = 0., F1 = 0.;
    void reset(const Table &t, double x) { x1 = x; F1 = t.integral(x1); }
    double run(const Table &t, double x) {
        const double F = t.integral(x), dx = x - x1;
        const double y = std::abs(dx) > 1e-5 ? (F - F1) / dx : t.value(.5 * (x + x1));
        x1 = x;
        F1 = F;
        return y;
    }
};

// ---------------------------------------------------------------------------------------------
// 4x oversampling: two cascaded linear-phase half-band FIRs (63 and 23 taps, Kaiser beta 8), polyphase.
// The same filter design as Ember's (modules/ember/core.h, workshop code, GPL-3.0).
// ---------------------------------------------------------------------------------------------
inline double bessel_i0(double x) {
    double sum = 1, term = 1;
    for (int k = 1; k < 60; ++k) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }
    return sum;
}
inline void halfband_taps(int N, double beta, float *taps) {
    const int C = (N - 1) / 2;
    double h[128]{}, others = 0;
    for (int n = 0; n < N; ++n) {
        const int d = n - C;
        if (d == 0 || (d % 2) == 0) continue;
        const double r = double(d) / C;
        const double w = bessel_i0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / bessel_i0(beta);
        h[n] = .5 * std::sin(kPi * d / 2.0) / (kPi * d / 2.0) * w;
        others += h[n];
    }
    for (int j = 0; j < (N + 1) / 2; ++j) taps[j] = float(h[2 * j] * (.5 / others));
}
template <int T> struct HalfBand {
    static constexpr int N = 2 * T - 1, C = (N - 1) / 2;
    static constexpr int kUpDelay = (C - 1) / 2, kDownDelay = (C + 1) / 2, L = 64;
    float up[2 * L]{}, de[2 * L]{}, dodd[2 * L]{};
    int pu = 0, pd = 0;
    static_assert(T % 4 == 0, "tap count must be a multiple of 4");
    // Four running sums added pairwise at the end: plain C++ that compilers vectorise.
    static float dot(const float *a, const float *b) {
        float s0 = 0.f, s1 = 0.f, s2 = 0.f, s3 = 0.f;
        for (int j = 0; j < T; j += 4) {
            s0 += a[j] * b[j];
            s1 += a[j + 1] * b[j + 1];
            s2 += a[j + 2] * b[j + 2];
            s3 += a[j + 3] * b[j + 3];
        }
        return (s0 + s1) + (s2 + s3);
    }
    void clear() {
        std::memset(up, 0, sizeof up);
        std::memset(de, 0, sizeof de);
        std::memset(dodd, 0, sizeof dodd);
        pu = pd = 0;
    }
    void interpolate(const float *taps, float x, float &y0, float &y1) {
        pu = (pu - 1) & (L - 1);
        up[pu] = up[pu + L] = x;
        const float *r = up + pu;
        y0 = 2.f * dot(taps, r);
        y1 = r[kUpDelay];
    }
    // Running state for save/load: one copy of each ring (the second half mirrors it) and the positions.
    template <class V> void visit(V &v) {
        for (int i = 0; i < L; ++i) { v(up[i]); v(de[i]); v(dodd[i]); }
        v(pu);
        v(pd);
    }
    bool valid() const { return pu >= 0 && pu < L && pd >= 0 && pd < L; }
    void mirror() {
        for (int i = 0; i < L; ++i) { up[i + L] = up[i]; de[i + L] = de[i]; dodd[i + L] = dodd[i]; }
    }
    float decimate(const float *taps, float v0, float v1) {
        pd = (pd - 1) & (L - 1);
        de[pd] = de[pd + L] = v0;
        dodd[pd] = dodd[pd + L] = v1;
        return dot(taps, de + pd) + .5f * dodd[pd + kDownDelay];
    }
};
using StageA = HalfBand<32>; // base <-> 2x, N = 63
using StageB = HalfBand<12>; // 2x <-> 4x, N = 23 (its input is already band-limited by stage A)
// The filter taps: build() once (cheap), then read-only.
struct Taps {
    alignas(16) float a[32]{};
    alignas(16) float b[12]{};
    void build() {
        halfband_taps(StageA::N, 8.0, a);
        halfband_taps(StageB::N, 8.0, b);
    }
};
constexpr int kOS = 4;
// Base-rate latency: stage A pair (31) + stage B pair (11 at 2x = 5.5) + the ADAA's half sample at 4x
// (0.125) = 36.625, reported as 37.
constexpr double kLatencyExact = StageA::C + StageB::C / 2.0 + 0.5 / kOS;
constexpr uint32_t kLatency = uint32_t(kLatencyExact + .5);

// ---------------------------------------------------------------------------------------------
// One voice: input -> 4x -> gain and offset -> fold (ADAA) -> DC block -> blend with the equally delayed dry -> 1x (two half-band stages each way).
// ---------------------------------------------------------------------------------------------
struct Controls {
    double gain = 1.;   // >= 1: how far the input is pushed into the folds
    double offset = 0.; // symmetry, in fold units (1 = one fold threshold)
    double blend = 1.;  // 0 dry .. 1 folded
};

constexpr int kFadeSamples = 3840; // mode change crossfade: 20 ms at 48 kHz (4x rate), set again in prepare

struct Voice {
    StageA osa;
    StageB osb;
    Adaa now, old;
    int mode = TRIANGLE, from = TRIANGLE, fade = 0, fade_len = kFadeSamples;
    double u1 = 0.;               // previous 4x input sample (the dry path's ADAA-matching average)
    double dc_x = 0., dc_y = 0.;  // DC blocker state
    double dc_r = .9995;
    bool primed = false;          // false until the first tick sets the ADAA, controls and DC blocker (no click)
    Controls last{};              // controls at the end of the previous sample (linear interpolation at 4x)

    // Start clean at a sample rate. The ADAA state is set on the first tick (see primed).
    void reset(int m, double rate) {
        osa.clear();
        osb.clear();
        mode = from = std::clamp(m, 0, kModes - 1);
        fade = 0;
        fade_len = std::max(1, int(std::lround(.02 * kOS * rate)));
        now = old = Adaa{};
        u1 = 0.;
        dc_x = dc_y = 0.;
        primed = false;
        dc_r = std::exp(-2. * kPi * 5. / (kOS * rate)); // 5 Hz at the 4x rate
        last = Controls{};
    }
    // Ask for a mode. A change crossfades; a request during a crossfade waits until it ends.
    void select(const Tables &t, int m) {
        m = std::clamp(m, 0, kModes - 1);
        if (!primed) { mode = from = m; return; } // before the first sample: no crossfade from the reset mode
        if (m == mode || fade > 0) return;
        from = mode;
        old = now;
        mode = m;
        now.reset(t.mode[mode], now.x1);
        fade = fade_len;
    }
    double shape(const Tables &t, double x) {
        double y = now.run(t.mode[mode], x);
        if (fade > 0) {
            const double a = double(fade) / fade_len; // 1 -> 0
            const double w = a * a * (3. - 2. * a);
            y += w * (old.run(t.mode[from], x) - y);
            --fade;
        } else {
            old.x1 = now.x1;
        }
        return y;
    }
    // One base-rate sample. c is the target for the end of this sample; it is reached by linear steps at 4x.
    double tick(const Tables &t, const Taps &tp, double in, const Controls &c) {
        float h[2], u[4], y[4];
        if (!primed) { // a fresh voice starts at its controls and its ADAA at the first input, so nothing steps
            last = c;
            const double x0 = c.gain * u1 + c.offset;
            now.reset(t.mode[mode], x0);
            old.reset(t.mode[from], x0);
        }
        osa.interpolate(tp.a, float(in), h[0], h[1]);
        osb.interpolate(tp.b, h[0], u[0], u[1]);
        osb.interpolate(tp.b, h[1], u[2], u[3]);
        for (int k = 0; k < kOS; ++k) {
            const double a = (k + 1) * (1. / kOS);
            const double g = last.gain + a * (c.gain - last.gain);
            const double o = last.offset + a * (c.offset - last.offset);
            const double b = last.blend + a * (c.blend - last.blend);
            const double folded = shape(t, g * u[k] + o);
            if (!primed) { dc_x = folded; primed = true; }
            // DC blocker on the folded path only (symmetry puts DC there), so the dry path stays exact.
            const double wet = folded - dc_x + dc_r * dc_y;
            dc_x = folded;
            dc_y = std::abs(wet) < 1e-20 ? 0. : wet;
            const double dry = .5 * (u[k] + u1); // the ADAA of a straight line: exactly as delayed as wet
            u1 = u[k];
            y[k] = float(dry + b * (wet - dry));
        }
        last = c;
        const float d0 = osb.decimate(tp.b, y[0], y[1]), d1 = osb.decimate(tp.b, y[2], y[3]);
        return osa.decimate(tp.a, d0, d1);
    }
    // Running state for save/load, field by field (the adapter chooses the byte format). fade_len and dc_r
    // are not visited: they follow the sample rate, so load into a voice reset at the saved rate.
    template <class V> void visit(V &v) {
        osa.visit(v);
        osb.visit(v);
        v(now.x1); v(now.F1); v(old.x1); v(old.F1);
        v(mode); v(from); v(fade);
        v(u1); v(dc_x); v(dc_y);
        v(primed);
        v(last.gain); v(last.offset); v(last.blend);
    }
    // After loading: check what was read and restore the mirrored halves. False leaves the voice unusable,
    // so load into a copy and keep it only when this passes.
    bool loaded() {
        if (!osa.valid() || !osb.valid() || mode < 0 || mode >= kModes || from < 0 || from >= kModes || fade < 0 ||
            fade > fade_len)
            return false;
        const double d[] = {now.x1, now.F1, old.x1, old.F1, u1, dc_x, dc_y, last.gain, last.offset, last.blend};
        for (double x : d)
            if (!std::isfinite(x)) return false;
        osa.mirror();
        osb.mirror();
        return true;
    }
    // Quiet enough to sleep: the folded DC decays at 5 Hz, so -80 dB is the limit (about 0.3 s).
    bool quiet() const { return std::abs(dc_y) < 1e-4 && std::abs(u1) < 1e-7; }
};

} // namespace fold

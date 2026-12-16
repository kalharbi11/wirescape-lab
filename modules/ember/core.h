// SPDX-License-Identifier: GPL-3.0-only
// Ember DSP core (essentials.ember). Original code; every model and constant is traced in DESIGN.md.
// No SDK dependency: the module adapter (dsp.h), the tests and the local render tool all drive this.
// Realtime: nothing here allocates, locks, logs or throws. All state is fixed-size.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "simd.h"

namespace ember {

constexpr double kPi = 3.14159265358979323846;
constexpr int kCircuits = 8;
constexpr int kFilterTypes = 6;
enum Circuit : int { CLEAN, TAPE, IRON, TUBE, DIODE, CLIP, FUZZ, FOLD };
enum FilterType : int { F_OFF, F_LOW, F_BAND, F_HIGH, F_NOTCH, F_PEAK };

inline float flush(float v) { return std::fabs(v) < 1e-20f ? 0.f : v; }
inline double flushd(double v) { return std::fabs(v) < 1e-20 ? 0. : v; }
inline float db_to_gain(float db) { return std::pow(10.f, db * .05f); }

// ---------------------------------------------------------------------------------------------
// Oversampling: two cascaded linear-phase half-band FIR stages (base <-> 2x <-> 4x), polyphase.
// Taps: h[d] = 0.5 sinc(d/2) * Kaiser(beta) at odd offsets d, centre 0.5, sum normalised to 1.
// Stage A: 63 taps, beta 8 (flat to 20 kHz within 0.002 dB at 48 kHz, -80 dB above 28 kHz).
// Stage B: 23 taps, beta 8 (-78 dB over the band that folds back, since its input is already
// band-limited by stage A). Group delay: A = 31 base samples (up + down), B = 11 samples at 2x.
// ---------------------------------------------------------------------------------------------
inline double bessel_i0(double x) {
    double sum = 1, term = 1;
    for (int k = 1; k < 60; ++k) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }
    return sum;
}
// Fills taps[0 .. (N+1)/2) with h[0], h[2], ... h[N-1] (the non-zero, non-centre taps). N = 4m + 3.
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

// One half-band stage, one channel. T = number of even-phase taps = (N + 1) / 2; centre C = 2T - 1... (N = 2T - 1).
template <int T> struct HalfBand {
    static constexpr int N = 2 * T - 1, C = (N - 1) / 2;
    static constexpr int kUpDelay = (C - 1) / 2;   // odd output phase of the interpolator: pure delay
    static constexpr int kDownDelay = (C + 1) / 2; // odd input phase of the decimator
    static constexpr int L = 64;                    // ring length (power of two, > T and > kDownDelay)
    float up[2 * L]{}, de[2 * L]{}, dodd[2 * L]{};  // doubled rings: contiguous reads
    int pu = 0, pd = 0;
    static_assert(T % 4 == 0, "tap count must be a multiple of 4");
    static float dot(const float *a, const float *b) {
        ws::simd::f4 acc;
        for (int j = 0; j < T; j += 4) acc = acc + ws::simd::f4::load(a + j) * ws::simd::f4::load(b + j);
        float lanes[4];
        acc.store(lanes);
        return (lanes[0] + lanes[1]) + (lanes[2] + lanes[3]);
    }
    void clear() {
        std::memset(up, 0, sizeof up);
        std::memset(de, 0, sizeof de);
        std::memset(dodd, 0, sizeof dodd);
        pu = pd = 0;
    }
    // Interpolate one input sample into two outputs (y0 then y1), gain 1.
    void interpolate(const float *taps, float x, float &y0, float &y1) {
        pu = (pu - 1) & (L - 1);
        up[pu] = up[pu + L] = x;
        const float *r = up + pu; // r[j] = x[n - j]
        y0 = 2.f * dot(taps, r);
        y1 = r[kUpDelay];
    }
    // Decimate two inputs (v0 = even, v1 = odd) into one output.
    float decimate(const float *taps, float v0, float v1) {
        pd = (pd - 1) & (L - 1);
        de[pd] = de[pd + L] = v0;
        dodd[pd] = dodd[pd + L] = v1;
        return dot(taps, de + pd) + .5f * dodd[pd + kDownDelay];
    }
};
using StageA = HalfBand<32>; // N = 63
using StageB = HalfBand<12>; // N = 23
#ifndef EMBER_OS
#define EMBER_OS 4
#endif
constexpr int kOS = EMBER_OS; // 2 or 4 (4 ships; 2 is kept for the aliasing / CPU comparison)
static_assert(kOS == 2 || kOS == 4, "oversampling factor");
// Total base-rate latency: A (31) + B (11 at 2x = 5.5) + ADAA half sample at the oversampled rate.
constexpr double kLatencyExact = StageA::C + (kOS == 4 ? StageB::C / 2.0 : 0.0) + 0.5 / kOS;
constexpr uint32_t kLatency = uint32_t(kLatencyExact + .5);

// ---------------------------------------------------------------------------------------------
// Linear filters at the oversampled rate (TPT / bilinear forms, Zavalishin 2018).
// ---------------------------------------------------------------------------------------------
// First-order section y = b0 x + b1 x1 - a1 y1 (direct form I, double state for low corners).
struct OnePole {
    double b0 = 1, b1 = 0, a1 = 0, x1 = 0, y1 = 0;
    void clear() { x1 = y1 = 0; }
    float run(float x) {
        const double y = b0 * x + b1 * x1 - a1 * y1;
        x1 = x;
        y1 = flushd(y);
        return float(y);
    }
    void identity() { b0 = 1, b1 = 0, a1 = 0; }
    // Bilinear transform of H(s) = (n1 s + n0) / (s + p0), with the corner prewarped at fc.
    void analog(double n1, double n0, double p0, double fs) {
        // s = K (1 - z^-1)/(1 + z^-1); prewarp so that p0 (rad/s) maps exactly.
        const double K = 2.0 * fs;
        const double d0 = K + p0, d1 = p0 - K;
        b0 = (n1 * K + n0) / d0;
        b1 = (n0 - n1 * K) / d0;
        a1 = d1 / d0;
    }
    static double warp(double f, double fs) { return 2.0 * fs * std::tan(kPi * std::min(f, .49 * fs) / fs); }
    void lowpass(double f, double fs) { const double w = warp(f, fs); analog(0, w, w, fs); }
    void highpass(double f, double fs) { const double w = warp(f, fs); analog(1, 0, w, fs); }
    // Shelf: gain g_lo below f, 1 above (g_lo > 0). H(s) = (s + g w) / (s + w) with w chosen so the
    // geometric mid of the transition sits at f.
    void low_shelf(double f, double g, double fs) {
        const double w = warp(f, fs) / std::sqrt(g);
        analog(1, g * w, w, fs);
    }
    // Shelf: 1 below f, gain g_hi above. H(s) = g (s + w/g... ) written as (g s + w) / (s + w) scaled.
    void high_shelf(double f, double g, double fs) {
        const double w = warp(f, fs) * std::sqrt(g);
        analog(g, w, w, fs);
    }
    // Exact inverse of this section (swap numerator and denominator). Valid for minimum-phase shelves.
    OnePole inverse() const {
        OnePole r;
        r.b0 = 1.0 / b0;
        r.b1 = a1 / b0;
        r.a1 = b1 / b0;
        return r;
    }
};

// Biquad, transposed direct form II, double state (RBJ cookbook peaking for the tape head bump).
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void clear() { z1 = z2 = 0; }
    float run(float x) {
        const double y = b0 * x + z1;
        z1 = flushd(b1 * x - a1 * y + z2);
        z2 = flushd(b2 * x - a2 * y);
        return float(y);
    }
    void peaking(double f, double q, double db, double fs) {
        const double A = std::pow(10.0, db / 40.0), w = 2 * kPi * f / fs, al = std::sin(w) / (2 * q);
        const double a0 = 1 + al / A;
        b0 = (1 + al * A) / a0;
        b1 = -2 * std::cos(w) / a0;
        b2 = (1 - al * A) / a0;
        a1 = b1;
        a2 = (1 - al / A) / a0;
    }
};

// ---------------------------------------------------------------------------------------------
// Memoryless shapers, each with its first antiderivative F (double precision).
// First-order ADAA (Parker, Zavalishin, Le Bivic 2016; Bilbao et al. 2017):
//   y[n] = (F(v[n]) - F(v[n-1])) / (v[n] - v[n-1]), or f((v[n] + v[n-1]) / 2) when the step is tiny.
// ---------------------------------------------------------------------------------------------
inline double logcosh(double x) {
    const double a = std::fabs(x);
    return a + std::log1p(std::exp(-2.0 * a)) - 0.69314718055994530942;
}
struct Shape {
    int kind = 0;
    double a = 1, b = 1, c = 1, mix = 0; // per-kind constants (see f())
    // f(v)
    double f(double v) const {
        switch (kind) {
        case 0: { // soft cubic, knee c, ceiling 2c/3 (Faust aa.cubic1, scaled)
            const double u = v / c;
            if (u >= 1) return 2 * c / 3;
            if (u <= -1) return -2 * c / 3;
            return v - v * u * u / 3;
        }
        case 1: return v / std::sqrt(1 + v * v);   // algebraic sigmoid (aa.sinarctan)
        case 2: return std::tanh(v);               // tanh (aa.tanh1)
        case 3: return v >= 0 ? a * std::tanh(v / a) : b * std::tanh(v / b); // asymmetric tanh
        case 4: return std::asinh(v);              // diode pair in op-amp feedback (Yeh 2007)
        case 5: return std::min(a, std::max(-b, v)); // asymmetric hard clip
        case 6: return v >= 0 ? std::tanh(v) : c * std::expm1(v / c); // transistor fuzz, cutoff floor -c
        default: { // sine fold blended with full-wave-rectified fold
            const double s = std::sin(v);
            return (1 - mix) * s + mix * std::fabs(s);
        }
        }
    }
    double F(double v) const {
        switch (kind) {
        case 0: {
            const double u = v / c;
            if (u >= 1 || u <= -1) {
                const double edge = c * c / 2 - c * c / 12; // F(c)
                return edge + (2 * c / 3) * (std::fabs(v) - c);
            }
            return v * v / 2 - v * v * v * v / (12 * c * c);
        }
        case 1: return std::sqrt(1 + v * v) - 1;
        case 2: return logcosh(v);
        case 3: return v >= 0 ? a * a * logcosh(v / a) : b * b * logcosh(v / b);
        case 4: return v * std::asinh(v) - std::sqrt(1 + v * v) + 1;
        case 5: {
            if (v > a) return a * a / 2 + a * (v - a);
            if (v < -b) return b * b / 2 - b * (v + b);
            return v * v / 2;
        }
        case 6: return v >= 0 ? logcosh(v) : c * c * std::expm1(v / c) - c * v;
        default: {
            // F_sin = 1 - cos v.  F_|sin|: odd, and for v >= 0 with v = k pi + r: 2k + 1 - cos r.
            const double fs = 1 - std::cos(v);
            const double av = std::fabs(v);
            const double k = std::floor(av / kPi), r = av - k * kPi;
            double fr = 2 * k + 1 - std::cos(r);
            if (v < 0) fr = -fr;
            return (1 - mix) * fs + mix * fr;
        }
        }
    }
};

struct Adaa {
    double v1 = 0, F1 = 0;
    bool primed = false;
    void clear() { v1 = F1 = 0; primed = false; }
    double run(const Shape &s, double v) {
        const double Fv = s.F(v);
        double y;
        if (!primed) {
            y = s.f(v);
            primed = true;
        } else {
            const double d = v - v1;
            if (std::fabs(d) > 1e-6 * std::max(1.0, std::fabs(v))) y = (Fv - F1) / d;
            else y = s.f(.5 * (v + v1));
        }
        v1 = v;
        F1 = Fv;
        return y;
    }
};

// ---------------------------------------------------------------------------------------------
// Circuits. Each: user emphasis (shared) -> circuit pre-emphasis / voicing -> shaper (ADAA) ->
// circuit de-emphasis / voicing. Emphasis pairs are exact inverses, so at low level a circuit's
// response is its voicing only.
// ---------------------------------------------------------------------------------------------
struct CircuitSetup {
    // Recomputed when the circuit or its smoothed character changes.
    Shape shape;
    double bias = 0, bias_out = 0, norm = 1; // static operating point, f(bias), 1 / f'(bias)
    double block = 0;                        // tube: grid-conduction bias shift depth
    double pre_gain = 1;                     // fixed gain into the shaper
    OnePole pre1, pre2, post1, post2; // coefficients only (states live in CircuitState)
    Biquad bump;
    bool use_bump = false;
    bool has_pre1 = false, has_pre2 = false, has_post1 = false, has_post2 = false;
    double block_att = 0, block_rel = 0;     // tube bias follower coefficients (4x rate)
};
struct CircuitState {
    OnePole pre1, pre2, post1, post2;
    Biquad bump;
    Adaa adaa;
    double block_env = 0;
    void clear() {
        pre1.clear(); pre2.clear(); post1.clear(); post2.clear();
        bump.clear(); adaa.clear();
        block_env = 0;
    }
    void load(const CircuitSetup &s) { // copy coefficients, keep state
        auto copy = [](OnePole &d, const OnePole &c) { d.b0 = c.b0; d.b1 = c.b1; d.a1 = c.a1; };
        copy(pre1, s.pre1); copy(pre2, s.pre2); copy(post1, s.post1); copy(post2, s.post2);
        bump.b0 = s.bump.b0; bump.b1 = s.bump.b1; bump.b2 = s.bump.b2; bump.a1 = s.bump.a1; bump.a2 = s.bump.a2;
        // The shape constants may have changed (Clip's knee, Fold's blend): re-base the ADAA's stored
        // antiderivative on the new shape, or the next difference quotient mixes two curves (a crackle).
        if (adaa.primed) adaa.F1 = s.shape.F(adaa.v1);
    }
};

// Design one circuit for character c in [0, 1] at oversampled rate fs.
inline void design_circuit(int id, double c, double fs, CircuitSetup &s) {
    s = CircuitSetup{};
    s.pre1.identity(); s.pre2.identity(); s.post1.identity(); s.post2.identity();
    Shape &sh = s.shape;
    switch (id) {
    case CLEAN: // op-amp / mixer input stage: high headroom soft cubic; character adds a small bias (2nd)
        sh.kind = 0; sh.c = 2.25;
        s.bias = .35 * c;
        break;
    case TAPE: { // record pre-emphasis, soft algebraic saturation, playback de-emphasis, head bump, gap loss
        sh.kind = 1;
        const double corner = 4550.0 * std::pow(2270.0 / 4550.0, c); // 35 us (15 ips IEC) .. 70 us (7.5 ips)
        const double emph = std::pow(10.0, (8.0 + 6.0 * c) / 20.0);
        s.pre1.high_shelf(corner, emph, fs);
        s.post1 = s.pre1.inverse();
        s.use_bump = true;
        s.bump.peaking(95.0 - 40.0 * c, 1.1, 1.5 + 1.5 * c, fs); // head bump
        s.post2.lowpass(19000.0 - 7000.0 * c, fs);              // gap / playback loss
        s.pre_gain = 1.0;
        break;
    }
    case IRON: { // transformer: flux ~ integral of voltage, so lows saturate first (low-shelf emphasis)
        sh.kind = 2;
        const double emph = std::pow(10.0, (6.0 + 12.0 * c) / 20.0);
        s.pre1.low_shelf(110.0, emph, fs);
        s.post1 = s.pre1.inverse();
        s.post2.lowpass(18000.0, fs); // winding capacitance droop
        s.bias = .06;                 // faint even order (core remanence)
        break;
    }
    case TUBE: { // triode: asymmetric (grid conduction vs cutoff), biased, level-dependent bias shift
        sh.kind = 3; sh.a = .6; sh.b = 2.2;
        s.bias = .15 + .45 * c;
        s.block = .05 + .25 * c;
        s.pre1.low_shelf(150.0, std::pow(10.0, -6.0 / 20.0), fs); // partially bypassed cathode
        s.post1 = s.pre1.inverse();
        s.post2.lowpass(12000.0, fs); // Miller capacitance of the next stage
        s.block_att = 1.0 - std::exp(-1.0 / (.001 * fs));
        s.block_rel = 1.0 - std::exp(-1.0 / (.060 * fs)); // coupling RC recovery
        break;
    }
    case DIODE: { // op-amp clipper with diodes in feedback (TS-style): x + clip(gain * HP720(x)), tone LP
        sh.kind = 4;
        s.pre1.highpass(720.0, fs);  // 4.7k / 47 nF in the gain leg
        s.pre2.lowpass(6000.0, fs);  // feedback capacitor at high gain
        s.post2.lowpass(700.0 * std::pow(10.0, 1.15 * c), fs); // tone: 700 Hz .. ~9.9 kHz
        break;
    }
    case CLIP: // rail clipper: hard, asymmetric with character; gentle op-amp slew LP after
        sh.kind = 5; sh.a = 1.0; sh.b = 1.0 - .6 * c;
        s.post2.lowpass(14000.0, fs);
        break;
    case FUZZ: { // starved transistor: high gain, cutoff floor, bias toward the floor gates quiet notes
        sh.kind = 6; sh.c = .5;
        s.pre_gain = std::pow(10.0, 18.0 / 20.0);
        s.bias = -.45 * c;
        s.pre1.highpass(80.0, fs); // small input coupling capacitor
        s.post2.lowpass(5000.0, fs);
        break;
    }
    default: { // FOLD: sine folder, blended toward a full-wave-rectified fold (octave up)
        sh.kind = 7; sh.mix = c * c;
        s.pre1.highpass(30.0, fs);
        s.post2.lowpass(8000.0, fs);
        break;
    }
    }
    auto active = [](const OnePole &p) { return p.b0 != 1 || p.b1 != 0 || p.a1 != 0; };
    s.has_pre1 = active(s.pre1);
    s.has_pre2 = active(s.pre2);
    s.has_post1 = active(s.post1);
    s.has_post2 = active(s.post2);
    s.bias_out = sh.f(s.bias);
    // Normalise small-signal slope at the operating point to 1 (not for fuzz, whose gate needs the floor).
    if (id != FUZZ && id != FOLD) {
        const double h = 1e-4;
        const double slope = (sh.f(s.bias + h) - sh.f(s.bias - h)) / (2 * h);
        s.norm = slope > 1e-6 ? 1.0 / slope : 1.0;
    }
}

// One sample of one circuit at the oversampled rate. u: driven input (after user emphasis).
// x_undriven: the same sample before drive (the diode's clean path). Returns the circuit output.
// inv_drive: 1 / drive gain (the diode's clean low path undoes the drive); sqrt_inv_drive: its square root (Fold).
inline double run_circuit(int id, const CircuitSetup &s, CircuitState &st, double u, double inv_drive,
                          double sqrt_inv_drive) {
    switch (id) {
    case DIODE: {
        const double hp = st.pre1.run(float(u));
        const double low = u - hp; // the part of the input below 720 Hz bypasses the clipper
        const double v = st.pre2.run(float(hp));
        const double y = st.adaa.run(s.shape, v) + low * inv_drive;
        return st.post2.run(float(y));
    }
    default: break;
    }
    double v = u * s.pre_gain;
    // The folder takes half the drive in dB (40 dB of drive = 20 dB into the sine, about 3 folds a side):
    // a full-drive sine fold makes harmonics far past what 4x plus first-order ADAA can hold.
    if (id == FOLD) v *= sqrt_inv_drive;
    if (s.has_pre1) v = st.pre1.run(float(v));
    if (s.has_pre2) v = st.pre2.run(float(v));
    double bias = s.bias;
    if (id == TUBE) {
        // Grid conduction charges the coupling capacitor: positive peaks push the bias negative. The
        // detector follows the signal's positive excursions only, so silence leaves the cap uncharged
        // (no start-up thump, silence in gives exactly silence out).
        bias -= s.block * st.block_env;
        const double grid = std::max(0.0, v); // grid current flows on positive swings
        st.block_env += (grid > st.block_env ? s.block_att : s.block_rel) * (grid - st.block_env);
        st.block_env = flushd(st.block_env);
    }
    double y = (st.adaa.run(s.shape, v + bias) - s.bias_out) * s.norm;
    if (s.has_post1) y = st.post1.run(float(y));
    if (s.use_bump) y = st.bump.run(float(y));
    if (s.has_post2) y = st.post2.run(float(y));
    return y;
}

// ---------------------------------------------------------------------------------------------
// Auto-gain: static compensation table, per circuit, over total drive (dB) and character, measured
// with the local tool on pink noise at -18 dBFS RMS (K-weighted loudness match; see DESIGN.md).
// Values are dB to add to the circuit output. Regenerate with app/local/ember/calibrate.py.
// ---------------------------------------------------------------------------------------------
constexpr int kAgDrive = 9, kAgChar = 5; // drive 0, 5, ... 40 dB; character 0, .25, ... 1
#include "autogain_table.inc"

inline float autogain_db(int circuit, float drive_db, float character) {
    const float dpos = std::min(float(kAgDrive - 1), std::max(0.f, drive_db / 5.f));
    const float cpos = std::min(float(kAgChar - 1), std::max(0.f, character * (kAgChar - 1)));
    const int d0 = std::min(kAgDrive - 2, int(dpos)), c0 = std::min(kAgChar - 2, int(cpos));
    const float fd = dpos - d0, fc = cpos - c0;
    const float *t = kAutoGain[circuit];
    auto at = [&](int d, int c) { return t[c * kAgDrive + d]; };
    const float lo = at(d0, c0) + (at(d0 + 1, c0) - at(d0, c0)) * fd;
    const float hi = at(d0, c0 + 1) + (at(d0 + 1, c0 + 1) - at(d0, c0 + 1)) * fd;
    float db = lo + (hi - lo) * fc;
    // Outside 0..40 dB of drive, follow the drive one for one (beyond the table the shaper is saturated
    // or linear, so loudness moves with drive at a slope of about 0 or 1; -1 dB per dB keeps it safe).
    if (drive_db < 0.f) db -= drive_db;
    if (drive_db > 40.f) db -= .9f * (drive_db - 40.f);
    return db;
}

// ---------------------------------------------------------------------------------------------
// Post filter: TPT state-variable filter (Zavalishin, The Art of VA Filter Design, ch. 4; the
// trapezoidal SVF form). LP/BP/HP/notch/peak are mixes of the same states, so a type change is a
// crossfade of output weights.
// ---------------------------------------------------------------------------------------------
struct Svf {
    double ic1 = 0, ic2 = 0;
    void clear() { ic1 = ic2 = 0; }
    // a1 = 1/(1+g(g+k)), a2 = g a1, a3 = g a2. Output = c0 x + c1 v1 + c2 v2.
    float run(float x, double a1, double a2, double a3, double c0, double c1, double c2) {
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = flushd(2 * v1 - ic1);
        ic2 = flushd(2 * v2 - ic2);
        return float(c0 * x + c1 * v1 + c2 * v2);
    }
};

// Per-circuit EQ voicing: shelf corners for the low and high bands (the Analog Heat's EQ is voiced
// per circuit; these corners are our own).
constexpr float kEqLow[kCircuits] = {100.f, 80.f, 70.f, 120.f, 200.f, 150.f, 150.f, 100.f};
constexpr float kEqHigh[kCircuits] = {8000.f, 9000.f, 6500.f, 5000.f, 3500.f, 4500.f, 3000.f, 6000.f};

} // namespace ember

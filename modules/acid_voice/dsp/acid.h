// SPDX-License-Identifier: GPL-3.0-only
// Acid voice kernel (essentials.acid_voice): the sound of one monophonic bassline voice, a rewrite of Open303's
// DSP core (Robin Schmidt, rs-met.com, MIT, copyright 2009; the notice is in ../LICENSE-MIT.txt, DESIGN.md says
// what was taken and what changed). Layer-1 code in the core2 sense (core2/docs/contract-a.md): standard library
// only, no SDK, no allocation, locks, I/O, logging or writable statics on the render path. The caller owns the
// memory: one Tables (about 200 KB, fill once with build(), then read-only and shareable) and one Voice per
// voice (brace defaults, reset(rate)).
//
// What is Open303 and what is not. Taken from Open303, same structure and same numbers: the oscillator (a
// 2048-point saw and tanh-shaped square, one band-limited copy per octave, linear interpolation, 4x oversampled),
// the TB-303 filter mode of its four-pole ladder (rational and polynomial coefficient fits, high-pass in the
// feedback path), the decay envelope with its measured envelope-mod mapping, the accent sweep (a second smoothed
// copy of the envelope), the amplitude envelope with the main envelope added in, the elliptic 12th-order
// quarter-band anti-alias filter, and the output coupling network (high-passes, all-pass, notch, de-click
// low-pass). Changed: nothing allocates (Open303's note list is gone: notes arrive as events from the adapter),
// tables are built with a small radix-2 FFT instead of fft4g, the per-sample pow() is exp2, the filter's unused
// modes and the sequencer are left out, the state is flat and visitable, and an output soft ceiling is added.
// Marked "Wirescape:" where it matters.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace acid {

constexpr double kPi = 3.14159265358979323846;
constexpr int kOversample = 4;
constexpr int kTableLength = 2048;
constexpr int kMipLevels = 12;
constexpr double kTiny = 1.17549435e-38; // Open303 adds FLT_MIN inside its one-pole and biquad sections
constexpr double kAccentThresholdVelocity = 100. / 127.; // Open303: velocity >= 100 of 127 is an accent

// ---------------------------------------------------------------------------------------------
// Tables: one saw and one square, each in 12 band-limited copies (copy t keeps harmonics below 1024 >> t).
// ---------------------------------------------------------------------------------------------
namespace detail {
// In-place radix-2 FFT, sign -1 forward, +1 inverse (unscaled). Control thread only (Tables::build).
inline void fft(double *re, double *im, int n, double sign) {
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
    }
    for (int len = 2; len <= n; len <<= 1) {
        const double ang = sign * 2. * kPi / len, wr = std::cos(ang), wi = std::sin(ang);
        for (int i = 0; i < n; i += len) {
            double cr = 1., ci = 0.;
            for (int k = 0; k < len / 2; ++k) {
                const int a = i + k, b = i + k + len / 2;
                const double tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
                re[b] = re[a] - tr; im[b] = im[a] - ti;
                re[a] += tr; im[a] += ti;
                const double nr = cr * wr - ci * wi;
                ci = cr * wi + ci * wr; cr = nr;
            }
        }
    }
}
} // namespace detail

struct Tables {
    float saw[kMipLevels][kTableLength + 4];
    float square[kMipLevels][kTableLength + 4];

    // Open303's SAW303 and SQUARE303 prototypes, then one band-limited copy per octave. Not for the render path.
    void build() {
        constexpr int N = kTableLength;
        static_assert((N & (N - 1)) == 0);
        std::array<double, N> proto{}, tmp{};
        // The saw: rises 0 -> 1 over the first half, jumps to -1, rises to 0 (symmetry 0.5, as Open303).
        const int n1 = N / 2, n2 = N - n1;
        for (int n = 0; n < n1; ++n) proto[n] = double(n) / (n1 - 1);
        for (int n = n1; n < N; ++n) proto[n] = -1. + double(n - n1) / n2;
        fill(saw, proto.data());
        // The square: the saw polarity-switched and driven through tanh with an offset (36.9 dB, 4.37), then
        // half a period (180 degrees) later so it lines up with the saw when the two are mixed.
        const double drive = std::pow(10., 36.9 / 20.), offset = 4.37;
        for (int n = 0; n < N; ++n) tmp[n] = -std::tanh(drive * proto[n] + offset);
        for (int n = 0; n < N; ++n) proto[(n + N / 2) % N] = tmp[n];
        fill(square, proto.data());
    }

private:
    static void fill(float (*set)[kTableLength + 4], const double *proto) {
        constexpr int N = kTableLength;
        std::array<double, N> re{}, im{}, sre{}, sim{};
        for (int n = 0; n < N; ++n) { re[n] = proto[n]; im[n] = 0.; }
        detail::fft(re.data(), im.data(), N, -1.);
        for (int t = 0; t < kMipLevels; ++t) {
            const int kmax = t == 0 ? N / 2 - 1 : (N / 2 >> t) - 1; // harmonics kept: 1..kmax
            for (int k = 0; k < N; ++k) { sre[k] = 0.; sim[k] = 0.; }
            for (int k = 1; k <= kmax; ++k) { // DC and Nyquist stay zero (as Open303)
                sre[k] = re[k]; sim[k] = im[k];
                sre[N - k] = re[N - k]; sim[N - k] = im[N - k];
            }
            detail::fft(sre.data(), sim.data(), N, +1.);
            for (int n = 0; n < N; ++n) set[t][n] = float(sre[n] / N);
            for (int n = 0; n < 4; ++n) set[t][N + n] = set[t][n];
        }
    }
};

// ---------------------------------------------------------------------------------------------
// Building blocks, all in double. Each has visit(f) so the whole voice state can be saved and restored.
// ---------------------------------------------------------------------------------------------
namespace detail {
// One-pole high-pass or all-pass (rosic_OnePoleFilter).
struct OnePole {
    double b0 = 1., b1 = 0., a1 = 0., x1 = 0., y1 = 0.;
    void highpass(double hz, double rate) {
        const double x = std::exp(-2. * kPi * std::min(hz, 20000.) / rate);
        b0 = .5 * (1. + x); b1 = -b0; a1 = x;
    }
    void allpass(double hz, double rate) {
        const double t = std::tan(kPi * hz / rate), x = (t - 1.) / (t + 1.);
        b0 = x; b1 = 1.; a1 = -x;
    }
    double tick(double in) {
        y1 = b0 * in + b1 * x1 + a1 * y1 + kTiny;
        x1 = in;
        return y1;
    }
    void clear() { x1 = 0.; y1 = 0.; }
    template <class F> void visit(F &f) { f(x1); f(y1); }
};

// Biquad, Open303's sign convention (y = b0 x + b1 x1 + b2 x2 + a1 y1 + a2 y2).
struct Biquad {
    double b0 = 1., b1 = 0., b2 = 0., a1 = 0., a2 = 0., x1 = 0., x2 = 0., y1 = 0., y2 = 0.;
    void lowpass12(double hz, double q, double rate) { // RBJ low-pass
        const double w = 2. * kPi * hz / rate, s = std::sin(w), c = std::cos(w), alpha = s / (2. * q), scale = 1. / (1. + alpha);
        a1 = 2. * c * scale; a2 = (alpha - 1.) * scale;
        b1 = (1. - c) * scale; b0 = .5 * b1; b2 = b0;
    }
    void notch(double hz, double octaves, double rate) { // RBJ band-reject, bandwidth in octaves
        const double w = 2. * kPi * hz / rate, s = std::sin(w), c = std::cos(w);
        const double alpha = s * std::sinh(.5 * std::log(2.) * octaves * w / s), scale = 1. / (1. + alpha);
        a1 = 2. * c * scale; a2 = (alpha - 1.) * scale;
        b0 = scale; b1 = -2. * c * scale; b2 = scale;
    }
    double tick(double in) {
        const double y = b0 * in + b1 * x1 + b2 * x2 + a1 * y1 + a2 * y2 + kTiny;
        x2 = x1; x1 = in; y2 = y1; y1 = y;
        return y;
    }
    void clear() { x1 = x2 = y1 = y2 = 0.; }
    template <class F> void visit(F &f) { f(x1); f(x2); f(y1); f(y2); }
};

// 12th-order elliptic quarter-band low-pass, direct form II (rosic_EllipticQuarterBandFilter), run at 4x.
struct QuarterBand {
    std::array<double, 12> w{};
    double tick(double in) {
        static constexpr double a[12] = {-9.1891604652189471, 40.177553696870497, -110.11636661771178,
                                         210.18506612078195, -293.84744771903240, 308.16345558359234,
                                         -244.06786780384243, 144.81877911392738, -62.770692151724198,
                                         18.867762095902137, -3.5327094230551848, 0.31183189275203149};
        static constexpr double b[13] = {0.00013671732099945628, -0.00055538501265606384, 0.0013681887636296387,
                                         -0.0022158566490711852, 0.0028320091007278322, -0.0029776933151090413,
                                         0.0030283628243514991, -0.0029776933151090413, 0.0028320091007278331,
                                         -0.0022158566490711861, 0.0013681887636296393, -0.00055538501265606384,
                                         0.00013671732099945636};
        double fb = 0., ff = 0.;
        for (int i = 0; i < 12; ++i) { fb += a[i] * w[i]; ff += b[i + 1] * w[i]; }
        const double tmp = (in + kTiny) - fb, y = b[0] * tmp + ff;
        for (int i = 11; i > 0; --i) w[i] = w[i - 1];
        w[0] = tmp;
        return y;
    }
    void clear() { w.fill(0.); }
    template <class F> void visit(F &f) { for (auto &v : w) f(v); }
};
} // namespace detail

// ---------------------------------------------------------------------------------------------
// The voice
// ---------------------------------------------------------------------------------------------
// Knobs, read at the start of each process() call (the adapter calls it in short blocks). Ranges are enforced
// here too, so a bad value from outside cannot make the filter unstable.
struct Controls {
    double waveform = 0.;          // 0 saw .. 1 square
    double cutoff = 800.;          // Hz, nominal (the envelope moves it)
    double resonance = 50.;        // percent
    double env_mod = 50.;          // percent
    double decay = 400.;           // ms, time constant of the filter envelope on normal notes (latched at note start)
    double accent = 70.;           // percent (latched at note start)
    double slide_ms = 60.;         // Open303's slide time (the glide's time constant is a fifth of it)
    double level_db = -9.;         // output level (Open303 at 0 dB peaks at 1.1 plain and 2.6 accented)
    double accent_decay = 200.;    // ms, filter envelope time constant on accented notes (latched)
    double attack_ms = 0.;         // soft attack: smoothing of the filter envelope (rc1; on accented notes it smooths the sweep too)
    double accent_attack_ms = 15.; // smoothing of the accent sweep
    double amp_decay_ms = 1230.;   // time constant of the amplitude envelope while the gate is held
    double fb_highpass = 150.;     // Hz, high-pass inside the filter's feedback path (lower = more bass under resonance)
};

struct Voice {
    // ---- events (from the adapter, between process() calls) ----
    // A new note. key is a MIDI note number (60 = C4, fractional allowed), tuning is the frequency of A4.
    // glide=true is Open303's slideToNote: the pitch glides, the envelopes keep running, nothing is retriggered;
    // if the gate had dropped meanwhile the amplitude envelope is re-opened from where it is.
    void note_on(const Controls &c, double key, double tuning, bool accent, bool glide) {
        const Controls k = clamp(c);
        accent_gain_ = accent ? k.accent * .01 : 0.;
        main_tau_ = accent ? k.accent_decay : k.decay;
        release_ms_ = accent ? kAccentRelease : kNormalRelease;
        key_ = key;
        osc_freq_ = freq_of(key, tuning);
        if (glide && !idle_) {
            // The gate had dropped a moment ago: the amplitude envelope was released meanwhile, so it comes back to
            // the level it had when the gate fell (a held gate would not have released it).
            if (!gate_) amp_ = std::max(amp_, amp_hold_);
            gate_ = true;
        } else {
            if (idle_) wake();
            slew_ = osc_freq_;
            main_ = 1.;           // DecayEnvelope::trigger: the next output is 1
            main_first_ = true;
            amp_first_ = true;    // AnalogEnvelope::noteOn with zero attack: next output is the peak
            gate_ = true;
        }
        idle_ = false;
    }
    void note_off() { if (gate_) amp_hold_ = amp_; gate_ = false; }
    // The pitch moved a little while a note is held (vibrato, a bend, a slewed CV): follow it without the glide
    // lag and without touching any envelope. A running glide keeps its shape (the filter state scales with it).
    void follow_pitch(double key, double tuning) {
        const double f = freq_of(key, tuning);
        if (osc_freq_ > 0.) slew_ *= f / osc_freq_;
        osc_freq_ = f;
        key_ = key;
    }

    bool gate() const { return gate_; }
    // True once the voice has been silent for a moment: process() then writes zeros and costs almost nothing.
    bool asleep() const { return idle_; }

    void reset(double rate) {
        *this = Voice{};
        rate_ = std::clamp(rate, 8000., 384000.);
        os_rate_ = rate_ * kOversample;
        // Fixed "back panel" values from Open303's constructor:
        hp1_.highpass(44.486, os_rate_);
        hp2_.highpass(24.167, rate_);
        allpass_.allpass(14.008, rate_);
        notch_.notch(7.5164, 4.7, rate_);
        declick_.lowpass12(200., std::sqrt(.5), rate_);
        fb_hp_.highpass(150., os_rate_);
        fb_hz_ = 150.;
    }

    // ---- audio ----
    // Writes n samples. Controls are constant over the call.
    void process(const Tables &tables, const Controls &c, float *out, int n) {
        if (idle_) {
            for (int i = 0; i < n; ++i) out[i] = 0.f;
            return;
        }
        const Controls k = clamp(c);
        prepare(k);
        const double level = std::pow(10., k.level_db / 20.);
        for (int i = 0; i < n; ++i) {
            const double y = tick(tables, k) * level;
            out[i] = float(ceiling(y));
            // Silent for kSleepAfterMs: sleep. The wait is longer than the adapter's slide window, so a glide that bridges
            // a short gate gap still finds a voice to glide from.
            if (!gate_ && amp_ < 1e-6 && std::abs(declick_.y1) < 1e-6 && !amp_first_) ++quiet_; else quiet_ = 0;
            if (quiet_ > uint32_t(kSleepAfterMs * .001 * rate_)) {
                idle_ = true;
                quiet_ = 0;
                for (int j = i + 1; j < n; ++j) out[j] = 0.f;
                return;
            }
        }
    }

    // The running DSP state in a fixed order, for save_state / load_state and for the C6-style tests.
    template <class F> void visit(F &f) {
        f(idle_); f(gate_); f(amp_first_); f(main_first_); f(quiet_);
        f(key_); f(osc_freq_); f(slew_); f(phase_);
        f(main_); f(main_tau_); f(rc1_); f(rc2_); f(accent_gain_); f(amp_); f(amp_hold_); f(release_ms_);
        hp1_.visit(f); hp2_.visit(f); allpass_.visit(f); notch_.visit(f); declick_.visit(f); fb_hp_.visit(f);
        aa_.visit(f);
        f(y1_); f(y2_); f(y3_); f(y4_);
    }
    // True if every loaded value is in the range the voice can reach. A state from outside must pass this before it is
    // used: a wild phase or time constant would read outside the tables or never settle.
    bool valid() const {
        const auto in = [](double v, double lo, double hi) { return std::isfinite(v) && v >= lo && v <= hi; };
        return in(phase_, 0., kTableLength) && in(key_, -200., 300.) && in(osc_freq_, 0., 40000.) && in(slew_, 0., 40000.) &&
               in(main_, 0., 2.) && in(main_tau_, 1., 10000.) && in(rc1_, -4., 4.) && in(rc2_, -4., 4.) &&
               in(accent_gain_, 0., 1.) && in(amp_, 0., 2.) && in(amp_hold_, 0., 2.) && in(release_ms_, 0., 1000.) &&
               in(y1_, -1e6, 1e6) && in(y2_, -1e6, 1e6) && in(y3_, -1e6, 1e6) && in(y4_, -1e6, 1e6) && finite() && small_state();
    }
    // Every saved value, filters included, is finite and far from overflow (a real state stays within a few units).
    bool small_state() const {
        struct Check {
            bool ok = true;
            void operator()(double v) { ok = ok && std::isfinite(v) && std::abs(v) < 1e6; }
            void operator()(bool) {}
            void operator()(uint32_t) {}
        } check;
        Voice copy = *this; // visit takes references
        copy.visit(check);
        return check.ok;
    }
    bool finite() const {
        return std::isfinite(phase_) && std::isfinite(y1_) && std::isfinite(y2_) && std::isfinite(y3_) &&
               std::isfinite(y4_) && std::isfinite(amp_) && std::isfinite(main_) && std::isfinite(slew_);
    }

    static constexpr double kSleepAfterMs = 40.;   // silence this long before the voice sleeps (> the 30 ms slide window)
    static constexpr double kNormalRelease = 1.;   // ms, amplitude release after a normal note (Open303)
    static constexpr double kAccentRelease = 50.;  // ms, after an accented note (Open303)
    static constexpr double kMainEnvToAmp = .45;   // Open303: the filter envelope is added to the amplitude...
    static constexpr double kAccentToAmp = 4.;     // ...and four times more, scaled by Accent, on accented notes
    static constexpr double kMinCutoff = 200., kMaxCutoff = 20000.; // the filter's own limits (Open303)
    // Wirescape: an output ceiling. Open303 has none; at 0 dB an accented note peaks at 2.6. Linear to 1, then a
    // smooth knee to 2 (a hot accent can pass full scale, which the Output module's limiter takes).
    static double ceiling(double x) {
        const double a = std::abs(x);
        if (!(a > 1.)) return x;
        const double y = 1. + std::tanh(a - 1.);
        return x < 0. ? -y : y;
    }

private:
    static Controls clamp(Controls c) {
        const auto fix = [](double v, double lo, double hi, double fallback) {
            return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
        };
        c.waveform = fix(c.waveform, 0., 1., 0.);
        c.cutoff = fix(c.cutoff, 20., 20000., 800.);
        c.resonance = fix(c.resonance, 0., 100., 50.);
        c.env_mod = fix(c.env_mod, 0., 100., 50.);
        c.decay = fix(c.decay, 1., 10000., 400.);
        c.accent = fix(c.accent, 0., 100., 70.);
        c.slide_ms = fix(c.slide_ms, 0., 2000., 60.);
        c.level_db = fix(c.level_db, -60., 24., -9.);
        c.accent_decay = fix(c.accent_decay, 1., 10000., 200.);
        c.attack_ms = fix(c.attack_ms, 0., 200., 0.);
        c.accent_attack_ms = fix(c.accent_attack_ms, 0., 200., 15.);
        c.amp_decay_ms = fix(c.amp_decay_ms, 1., 20000., 1230.);
        c.fb_highpass = fix(c.fb_highpass, 5., 2000., 150.);
        return c;
    }
    static double freq_of(double key, double tuning) {
        if (!std::isfinite(key)) key = 60.;
        return tuning * 0.018581361171917516667460937040007 * std::exp(0.057762265046662109118102676788181 * key);
    }
    static double leaky_coeff(double tau_ms, double rate) { return tau_ms > 0. ? std::exp(-1. / (rate * .001 * tau_ms)) : 0.; }
    static double flush(double v) { return std::abs(v) < 1e-30 ? 0. : v; }

    void wake() { // Open303's "idle" start: the oscillator and every filter begin from rest
        phase_ = 0.;
        y1_ = y2_ = y3_ = y4_ = 0.;
        fb_hp_.clear(); hp1_.clear(); hp2_.clear(); allpass_.clear(); notch_.clear(); aa_.clear(); declick_.clear();
        rc1_ = rc2_ = 0.; amp_ = 0.;
    }

    // Per-call derived values (a handful of exp/log, once per block).
    void prepare(const Controls &k) {
        blend_ = k.waveform;
        slew_coeff_ = leaky_coeff(.2 * k.slide_ms, rate_);
        rc1_coeff_ = leaky_coeff(k.attack_ms, rate_);
        rc2_coeff_ = leaky_coeff(k.accent_attack_ms, rate_);
        amp_decay_coeff_ = 1. - std::exp(-1. / (rate_ * .001 * k.amp_decay_ms));
        amp_release_coeff_ = 1. - std::exp(-1. / (rate_ * .001 * release_ms_));
        main_coeff_ = std::exp(-1. / (.001 * main_tau_ * rate_));
        if (k.fb_highpass != fb_hz_) { fb_hz_ = k.fb_highpass; fb_hp_.highpass(fb_hz_, os_rate_); }
        // Resonance, skewed (TeeBeeFilter::setResonance)
        const double r = .01 * k.resonance;
        res_ = (1. - std::exp(-3. * r)) / (1. - std::exp(-3.));
        // Envelope-mod mapping from Open303's measurements (calculateEnvModScalerAndOffset, "measured mapping")
        constexpr double c0 = 3.138152786059267e+002, c1 = 2.394411986817546e+003, oF = 0.048292930943553,
                         oC = 0.294391201442418, sLoF = 3.773996325111173, sLoC = 0.736965594166206,
                         sHiF = 4.194548788411135, sHiC = 0.864344900642434;
        const double e = k.env_mod * .01, cc = std::log(k.cutoff / c0) / std::log(c1 / c0);
        env_scaler_ = (1. - cc) * (sLoF * e + sLoC) + cc * (sHiF * e + sHiC);
        env_offset_ = oF * cc + oC;
    }

    // One output sample at the base rate (Open303::getSample).
    double tick(const Tables &tables, const Controls &k) {
        // Pitch: exponential approach in Hz (Open303's pitchSlewLimiter), then the oscillator's increment.
        slew_ = osc_freq_ + slew_coeff_ * (slew_ - osc_freq_);
        const double freq = slew_ > 0. && slew_ < 20000. ? slew_ : std::clamp(slew_, 1., 19999.);
        const double inc = double(kTableLength) * freq / os_rate_;
        const int mip = std::clamp(std::ilogb(inc) + 2, 0, kMipLevels - 1);

        // Filter envelope, its two smoothed copies, and the cutoff they set.
        double main_out;
        if (main_first_) { main_first_ = false; main_ = 1.; main_out = 1.; } // trigger(): first output is 1
        else { main_ = flush(main_ * main_coeff_); main_out = main_; }
        rc1_ = main_out + rc1_coeff_ * (rc1_ - main_out); rc1_ = flush(rc1_);
        const double acc_in = accent_gain_ > 0. ? main_out : 0.;
        rc2_ = acc_in + rc2_coeff_ * (rc2_ - acc_in); rc2_ = flush(rc2_);
        const double octaves = env_scaler_ * (rc1_ - env_offset_) + accent_gain_ * rc2_;
        const double cutoff = std::clamp(k.cutoff * std::exp2(octaves), kMinCutoff, kMaxCutoff);

        // Amplitude envelope (AnalogEnvelope with zero attack, zero sustain) plus the main envelope while held.
        if (amp_first_) { amp_first_ = false; amp_ = 1.; }
        else if (gate_) amp_ += amp_decay_coeff_ * (0. - amp_);
        else amp_ += amp_release_coeff_ * (0. - amp_);
        amp_ = flush(amp_);
        double amp_out = amp_;
        if (gate_) amp_out += kMainEnvToAmp * main_out + accent_gain_ * kAccentToAmp * main_out;
        amp_out = declick_.tick(amp_out);

        // TeeBeeFilter, TB-303 mode: coefficients from the cutoff (as a fraction of the 4x rate)
        const double fx = cutoff / os_rate_ * .70710678118654752440;
        const double b0 = (0.00045522346 + 6.1922189 * fx) / (1.0 + 12.358354 * fx + 4.4156345 * (fx * fx));
        double kk = fx * (fx * (fx * (fx * (fx * (fx + 7198.6997) - 5837.7917) - 476.47308) + 614.95611) + 213.87126) + 16.998792;
        double g = kk * 0.058823529411764705882352941176471;
        g = (g - 1.) * res_ + 1.;
        g *= (1. + res_);
        kk *= res_;

        // Four oversampled steps, the last one is the output (Open303 keeps the last quarter-band sample).
        const double wf = blend_;
        double s = 0.;
        for (int i = 0; i < kOversample; ++i) {
            while (phase_ >= kTableLength) phase_ -= kTableLength;
            const int ix = int(phase_);
            const double fr = phase_ - ix;
            const float *a = tables.saw[mip], *q = tables.square[mip];
            const double o1 = (1. - wf) * ((1. - fr) * a[ix] + fr * a[ix + 1]);
            const double o2 = wf * .5 * ((1. - fr) * q[ix] + fr * q[ix + 1]);
            phase_ += inc;
            double x = hp1_.tick(-(o1 + o2));
            const double y0 = x - fb_hp_.tick(kk * y4_);
            y1_ += 2. * b0 * (y0 - y1_ + y2_);
            y2_ += b0 * (y1_ - 2. * y2_ + y3_);
            y3_ += b0 * (y2_ - 2. * y3_ + y4_);
            y4_ += b0 * (y3_ - 2. * y4_);
            s = aa_.tick(2. * g * y4_);
        }
        s = allpass_.tick(s);
        s = hp2_.tick(s);
        s = notch_.tick(s);
        return s * amp_out;
    }

    // ---- state (everything below is saved) ----
    bool idle_ = true, gate_ = false, amp_first_ = false, main_first_ = false;
    uint32_t quiet_ = 0;
    double key_ = 60., osc_freq_ = 261.6255653, slew_ = 261.6255653, phase_ = 0.;
    double main_ = 0., main_tau_ = 400., rc1_ = 0., rc2_ = 0., accent_gain_ = 0., amp_ = 0., amp_hold_ = 0., release_ms_ = kNormalRelease;
    detail::OnePole hp1_, hp2_, allpass_, fb_hp_;
    detail::Biquad notch_, declick_;
    detail::QuarterBand aa_;
    double y1_ = 0., y2_ = 0., y3_ = 0., y4_ = 0.;
    // ---- derived, rebuilt by reset()/prepare() ----
    double rate_ = 48000., os_rate_ = 192000., fb_hz_ = 150.;
    double blend_ = 0., slew_coeff_ = 0., rc1_coeff_ = 0., rc2_coeff_ = 0., amp_decay_coeff_ = 0., amp_release_coeff_ = 0.,
           main_coeff_ = 0., res_ = 0., env_scaler_ = 0., env_offset_ = 0.;
};

} // namespace acid

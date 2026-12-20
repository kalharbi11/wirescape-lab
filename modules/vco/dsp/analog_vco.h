// SPDX-License-Identifier: GPL-3.0-only
// The VCO kernel: one voice of an analog-style oscillator. Plain C++17, standard library only:
// no SDK, no ports, no allocation, no I/O. The adapter (../dsp.h) turns the module's inputs and
// parameters into one render() call per sample. Written to the Core 2 kernel shape
// (core2/docs/author-guide.md step 2), so a Core 2 adapter can include this file unchanged.
//
// Waveforms and their phase alignment follow VCV Fundamental VCO (GPL-3.0-or-later); the Even
// wave is Befaco Even VCO's mix (GPL-3.0-or-later), rescaled. The anti-aliasing is our own
// two-point polyBLEP / polyBLAMP (Valimaki 2007; Esqueda, Valimaki, Bilbao 2016) applied at the
// exact sub-sample time of every edge, corner, sync reset and through-zero turn, with no added
// latency. See ../DESIGN.md.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace wirescape::analog_vco {

constexpr double kTau = 6.283185307179586476925286766559;
// Befaco's Even mix is 0.55 * (double saw + 1.27 * sine), peak 1.25. Scaled to peak 1.
constexpr double kEvenGain = .55 * .8, kEvenSine = 1.27;

enum Wave : uint32_t { kSine, kTriangle, kSaw, kSquare, kEven, kSub, kWaves };

// One sample of every waveform, each about -1..1.
struct Frame {
    std::array<float, kWaves> wave{};
};

// Naive (aliasing) shapes on normalised phase p in [0, 1). The sine starts at 0 rising, the others
// are aligned with it as in Fundamental's VCO.
inline double saw(double p) noexcept { double x = p + .5; x -= std::floor(x); return 2. * x - 1.; }
inline double tri(double p) noexcept { return 1. - 4. * std::min(std::abs(p - .25), 1.25 - p); }
inline double tri_slope(double p) noexcept { return (p > .25 && p < .75) ? -4. : 4.; }
inline double double_saw(double p) noexcept { double x = 2. * p; x -= std::floor(x); return 2. * x - 1.; }
inline double even(double p) noexcept { return kEvenGain * (double_saw(p) + kEvenSine * std::cos(kTau * p)); }

// A slow random wander, -1..1: smooth curves between random points 3 to 9 seconds apart.
class Drift {
public:
    void seed(uint64_t instance, uint32_t channel) noexcept {
        state_ = instance * 0x9E3779B97F4A7C15ull + (uint64_t(channel) + 1) * 0xBF58476D1CE4E5B9ull;
        from_ = to_ = at_ = 0.;
        pick();
    }
    double step(double seconds) noexcept {
        at_ += speed_ * seconds;
        if (at_ >= 1.) { at_ -= std::floor(at_); from_ = to_; pick(); }
        return from_ + (to_ - from_) * at_ * at_ * (3. - 2. * at_);
    }

private:
    double bipolar() noexcept {
        state_ = state_ * 6364136223846793005ull + 1442695040888963407ull;
        return double(state_ >> 11) * (2. / 9007199254740992.) - 1.;
    }
    void pick() noexcept { to_ = bipolar(); speed_ = 1. / (6. + 3. * bipolar()); }
    uint64_t state_ = 1;
    double from_ = 0., to_ = 0., at_ = 0., speed_ = .2;
};

class Voice {
public:
    void prepare(double rate) noexcept { rate_ = rate; reset(); }
    void reset() noexcept {
        phase_ = 0.;
        cur_.fill(0.); next_.fill(0.);
        square_level_ = 1.; sub_count_ = 0; sub_level_ = 1.; last_sync_ = 0.f;
    }

    // One sample. `hz` is the signed frequency (negative runs the phase backwards: through-zero FM),
    // already clamped by the caller to |hz| < rate / 2. `width` is the pulse width, 0..1 exclusive.
    // `sub_octaves` is 1 or 2. `sync` is read only when `sync_on`; a rising crossing through 0 resets
    // the phase (hard sync). The sine is exactly sin(phase) whenever no sync reset is near, so the
    // old VCO's output is unchanged bit for bit.
    Frame render(double hz, double width, uint32_t sub_octaves, bool sync_on, float sync) noexcept {
        const double p = phase_ / kTau;
        const double d = hz / rate_;
        const uint32_t sub_div = sub_octaves >= 2 ? 4u : 2u;

        // The square and the sub change level without a crossing when the width or the sub octave
        // moves: smooth that jump as an edge that falls right on this sample.
        const double sq = p < width ? 1. : -1.;
        if (sq != square_level_) { cur_[kSquare] -= .5 * (sq - square_level_); square_level_ = sq; }
        sub_count_ %= sub_div;
        const double sub = sub_count_ < sub_div / 2 ? 1. : -1.;
        if (sub != sub_level_) { cur_[kSub] -= .5 * (sub - sub_level_); sub_level_ = sub; }

        const double sine = std::sin(phase_), triangle = tri(p), ramp = saw(p), ev = even(p);

        // Find the next interval's events; they also correct this sample (two-point kernels).
        double ts = -1.;
        if (sync_on) {
            if (last_sync_ <= 0.f && sync > 0.f) ts = std::max(1.e-9, double(-last_sync_) / (double(sync) - last_sync_));
            last_sync_ = sync;
        }
        if (ts < 0.) {
            sweep(p, p + d, 0., 1., d, width, sub_div);
            phase_ += kTau * hz / rate_;  // the old VCO's accumulator, kept for its exact sine
            if (phase_ >= kTau) phase_ -= kTau;
            else if (phase_ < 0.) phase_ += kTau;
        } else {
            double ps = p + d * ts;
            sweep(p, ps, 0., ts, d, width, sub_div);
            ps -= std::floor(ps);
            reset_at(ps, ts, d);
            const double rest = d * (1. - ts);
            sweep(0., rest, ts, 1., d, width, sub_div);
            phase_ = kTau * (rest - std::floor(rest));
            if (phase_ >= kTau) phase_ = 0.;
        }
        // This sample = naive value + the corrections from both neighbouring intervals.
        Frame f;
        f.wave[kSine] = static_cast<float>(sine + cur_[kSine]);
        f.wave[kTriangle] = static_cast<float>(triangle + cur_[kTriangle]);
        f.wave[kSaw] = static_cast<float>(ramp + cur_[kSaw]);
        f.wave[kSquare] = static_cast<float>(sq + cur_[kSquare] + 2. * (.5 - width));  // DC removed, as Befaco does
        f.wave[kEven] = static_cast<float>(ev + cur_[kEven]);
        f.wave[kSub] = static_cast<float>(sub + cur_[kSub]);

        // The corrections for the next sample become current.
        cur_ = next_;
        next_.fill(0.);
        return f;
    }

    // State a rebuild should carry (Core 2 step 7). Corrections in flight are not carried.
    double phase() const noexcept { return phase_; }
    uint32_t sub_count() const noexcept { return sub_count_; }
    float last_sync() const noexcept { return last_sync_; }
    void restore(double phase, uint32_t sub_count, float last_sync) noexcept {
        reset();
        phase_ = phase; sub_count_ = sub_count % 4; last_sync_ = last_sync;
        sub_level_ = (sub_count_ & 1) ? -1. : 1.;  // settled by the first render either way
    }
    void set_phase(double phase) noexcept { phase_ = phase; }

private:
    // Band-limited step of height h at fraction t of the interval after this sample.
    void step(Wave w, double h, double t) noexcept {
        const double u = 1. - t;
        cur_[w] += .5 * h * u * u;
        next_[w] -= .5 * h * t * t;
    }
    // Band-limited corner: the slope (per sample) changes by m at fraction t.
    void corner(Wave w, double m, double t) noexcept {
        const double u = 1. - t;
        cur_[w] += m * u * u * u / 6.;
        next_[w] += m * t * t * t / 6.;
    }
    // Where the phase segment a -> b (unwrapped, |b - a| < 1, a in [0, 1)) crosses threshold th,
    // as a fraction 0..1 of the segment, or -1.
    static double crossing(double a, double b, double th) noexcept {
        if (b > a) { const double x = th > a ? th : th + 1.; return x <= b ? (x - a) / (b - a) : -1.; }
        if (b < a) { const double x = th <= a ? th : th - 1.; return x > b ? (a - x) / (a - b) : -1.; }
        return -1.;
    }
    // Every edge and corner on the segment a -> b, which spans fractions t0..t1 of the interval.
    void sweep(double a, double b, double t0, double t1, double d, double width, uint32_t sub_div) noexcept {
        if (a == b) return;
        const double dir = b > a ? 1. : -1., span = t1 - t0;
        const auto at = [&](double th) { const double c = crossing(a, b, th); return c < 0. ? -1. : t0 + c * span; };
        double t;
        if ((t = at(.5)) >= 0.) step(kSaw, -2. * dir, t);
        if ((t = at(.25)) >= 0.) corner(kTriangle, -8. * std::abs(d), t);
        if ((t = at(.75)) >= 0.) corner(kTriangle, 8. * std::abs(d), t);
        if ((t = at(.5)) >= 0.) step(kEven, -2. * kEvenGain * dir, t);
        const double wrap = at(0.);
        if (wrap >= 0.) {
            step(kEven, -2. * kEvenGain * dir, wrap);
            sub_count_ = (sub_count_ + (dir > 0. ? 1u : sub_div - 1u)) % sub_div;
            const double sub = sub_count_ < sub_div / 2 ? 1. : -1.;
            if (sub != sub_level_) { step(kSub, sub - sub_level_, wrap); sub_level_ = sub; }
        }
        // The square's two edges, in time order, so its level stays right.
        const double edge = at(width);
        const double first = (wrap >= 0. && (edge < 0. || wrap <= edge)) ? wrap : edge;
        const double second = first == wrap ? edge : wrap;
        for (const double e : {first, second}) {
            if (e < 0.) continue;
            const double level = (e == wrap) == (dir > 0.) ? 1. : -1.;
            if (level != square_level_) { step(kSquare, level - square_level_, e); square_level_ = level; }
        }
    }
    // Hard sync at fraction t: the phase jumps from ps to 0. Every wave steps to its value at 0, and
    // the smooth ones also change slope.
    void reset_at(double ps, double t, double d) noexcept {
        step(kSaw, saw(0.) - saw(ps), t);
        step(kTriangle, tri(0.) - tri(ps), t);
        corner(kTriangle, (4. - tri_slope(ps)) * d, t);
        const double s = std::sin(kTau * ps), c = std::cos(kTau * ps);
        step(kSine, -s, t);
        corner(kSine, kTau * (1. - c) * d, t);
        step(kEven, even(0.) - even(ps), t);
        corner(kEven, kEvenGain * kEvenSine * kTau * s * d, t);
        if (square_level_ != 1.) { step(kSquare, 1. - square_level_, t); square_level_ = 1.; }
    }

    double rate_ = 48000., phase_ = 0.;
    std::array<double, kWaves> cur_{}, next_{};
    double square_level_ = 1., sub_level_ = 1.;
    uint32_t sub_count_ = 0;
    float last_sync_ = 0.f;
};

} // namespace wirescape::analog_vco

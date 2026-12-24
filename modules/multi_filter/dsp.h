// SPDX-License-Identifier: GPL-3.0-only
// essentials.multi_filter: low-pass, band-pass and high-pass filter, stereo and per voice.
// This file holds the controls and the SDK adapter; the filter itself is in filter.h. See DESIGN.md.
#pragma once
#include "wirescape_sdk.h"
#include "filter.h"

namespace multi_filter {
enum Param { P_MODE, P_CUTOFF, P_RESONANCE, P_SLOPE, P_DRIVE, P_SPREAD, P_DRIFT, P_TRACK, P_COUNT };
enum Input { I_LEFT, I_RIGHT, I_PITCH };

constexpr uint32_t kTick = 16;        // samples between control updates
constexpr double kSmooth = .006;      // seconds, for every control except cutoff (the host smooths that one)
constexpr double kMinDamping = .04;   // at resonance 1: Q 25
constexpr double kDriftOctaves = 1.2; // furthest wander at drift 1

// Two one-poles in a row: the value starts and ends moving gently, then lands exactly.
struct Glide {
    double value = 0., middle = 0.;
    void snap(double target) { value = middle = target; }
    void step(double target, double amount) {
        if (value == target && middle == target) return;
        middle += amount * (target - middle);
        value += amount * (middle - value);
        if (std::abs(target - middle) < 1.e-6 && std::abs(target - value) < 1.e-6) snap(target);
    }
};

// A slow random path: smooth curves between random points 4 to 11 seconds apart. Starts at 0.
struct Wander {
    ws::Random random;
    double from = 0., to = 0., at = 0., speed = 0.;
    void reset(uint64_t seed, uint32_t channel) {
        random.seed(seed, channel);
        from = at = 0.;
        pick();
    }
    void pick() {
        to = random.bipolar();
        speed = 1. / (7.5 + 3.5 * random.bipolar());
    }
    double step(double seconds) {
        at += speed * seconds;
        if (at >= 1.) { at -= 1.; from = to; pick(); }
        return from + (to - from) * at * at * (3. - 2. * at);
    }
};

struct Voice {
    Side left, right;
    Glide resonance, drive, spread, drift, track, slope;
    std::array<Glide, kModes> tap;
    Wander centre, width;
    Shape shape, shape_step, target;
    double ratio_l = 1., ratio_r = 1., step_l = 0., step_r = 0., end_l = 1., end_r = 1.;
    uint32_t left_in_tick = 0;
    bool fresh = true, moving = false, mono = true;
};

struct MultiFilter {
    static constexpr ws::Info info{"essentials.multi_filter", "Multi Filter", 1};
    static constexpr std::array inputs{ws::port("left", "In L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                       ws::port("right", "In R", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                       ws::port("pitch", "Pitch", WS2_PITCH, WS2_POLY)};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo")};
    static constexpr uint32_t kKnob = WS2_MODULATABLE | WS2_AUTOMATABLE | WS2_PER_VOICE;
    static constexpr uint32_t kChoice = WS2_STEPPED | WS2_MODULATABLE | WS2_AUTOMATABLE;
    // IDs, order and legacy indices are permanent once on main.
    static constexpr std::array params{
        ws::param("mode", "Mode", 0.f, 2.f, 0.f, "", kChoice, WS2_LINEAR, 0, 4, 1),
        ws::param("cutoff", "Cutoff", 20.f, 20000.f, 1000.f, "Hz", kKnob | WS2_AUDIO_RATE_OK, WS2_LOG, 1),
        ws::param("resonance", "Resonance", 0.f, 1.f, .2f, "", kKnob, WS2_LINEAR, 2),
        ws::param("slope", "Slope", 0.f, 1.f, 1.f, "", kChoice, WS2_LINEAR, 3, 4, 1),
        ws::param("drive", "Drive", 0.f, 1.f, .15f, "", kKnob, WS2_LINEAR, 4),
        ws::param("spread", "Spread", 0.f, 2.f, 0.f, "oct", kKnob, WS2_LINEAR, 5),
        ws::param("drift", "Drift", 0.f, 1.f, 0.f, "", kKnob, WS2_LINEAR, 6),
        ws::param("track", "Key Track", 0.f, 1.f, 1.f, "", kKnob, WS2_LINEAR, 7)};
    static_assert(params.size() == P_COUNT);

    void prepare(const ws::Setup &s) {
        rate_ = s.sample_rate();
        seed_ = s.config.seed;
        amount_ = 1. - std::exp(-double(kTick) / (kSmooth * rate_));
        reset();
    }
    void reset() {
        active_ = 0;
        for (uint32_t c = 0; c < WS2_MAX_CHANNELS; ++c) start(c);
    }

    void process(ws::Block &b) {
        const uint32_t voices = b.channels(), frames = b.frames();
        auto l = b.out(0), r = b.out(1);
        l.set_channels(voices);
        r.set_channels(voices);
        for (uint32_t c = active_; c < voices; ++c) start(c); // a voice that comes back starts clean
        active_ = voices;

        bool asleep = quiet_input(b.in(I_LEFT)) && quiet_input(b.in(I_RIGHT));
        for (uint32_t c = 0; asleep && c < voices; ++c) asleep = voices_[c].left.silent() && voices_[c].right.silent();
        l.mark_constant(asleep);
        r.mark_constant(asleep);
        for (uint32_t c = 0; c < voices; ++c) {
            float *lo = l.ch(c), *ro = r.ch(c);
            if (asleep) {
                lo[0] = ro[0] = 0.f;
                idle(b, voices_[c], c, frames);
            } else {
                run(b, voices_[c], c, frames, lo, ro);
            }
        }
    }

private:
    static bool quiet_input(const ws::Signal &s) {
        if (!s.constant()) return false;
        for (uint32_t c = 0; c < std::max(1u, s.channels()); ++c) if (s.value(c, 0) != 0.f) return false;
        return true;
    }
    static double clean(float x) { return std::isfinite(x) ? std::clamp(double(x), -1.e6, 1.e6) : 0.; }

    void start(uint32_t c) {
        voices_[c] = Voice{};
        voices_[c].centre.reset(seed_, 2 * c);
        voices_[c].width.reset(seed_, 2 * c + 1);
    }

    // Everything but the cutoff itself is worked out every kTick samples and ramped in between. The counter is
    // the voice's own, so the result does not depend on the block size.
    void control(const ws::Block &b, Voice &v, uint32_t c, uint32_t i) {
        const auto at = [&](Param p) { return double(b.param(p).value(c, i)); };
        const int mode = int(std::lround(at(P_MODE)));
        const bool snap = v.fresh;
        const auto go = [&](Glide &g, double target) { snap ? g.snap(target) : g.step(target, amount_); };
        go(v.resonance, std::clamp(at(P_RESONANCE), 0., 1.));
        go(v.drive, std::clamp(at(P_DRIVE), 0., 1.));
        go(v.spread, std::clamp(at(P_SPREAD), 0., 2.));
        go(v.drift, std::clamp(at(P_DRIFT), 0., 1.));
        go(v.track, std::clamp(at(P_TRACK), 0., 1.));
        go(v.slope, at(P_SLOPE) >= .5 ? 1. : 0.);
        for (int m = 0; m < kModes; ++m) go(v.tap[m], m == std::clamp(mode, 0, kModes - 1) ? 1. : 0.);

        Shape next;
        next.second = v.slope.value;
        for (int m = 0; m < kModes; ++m) next.tap[m] = v.tap[m].value;
        // Q 0.707 (12 dB) or 1.307 (24 dB, with the flat second stage) at resonance 0: no bump. Even steps in log Q.
        const double open = 1.4142135623730951 + v.slope.value * (.7653668647301796 - 1.4142135623730951);
        const double narrow = kMinDamping / open;
        next.k = open * std::pow(narrow, v.resonance.value);
        next.squash = .5 * v.resonance.value;
        // Peak gain 1 at resonance 0. Narrower bands get a louder centre, so the loudness stays closer.
        next.band = next.k * std::pow(narrow, -.4 * v.resonance.value);
        const double d = v.drive.value;
        if (d > 0.) {
            next.gain = std::pow(10., 1.2 * d); // up to 24 dB
            // Level-matched for a peak of 0.5.
            next.makeup = std::sqrt(1. + .25 * next.gain * next.gain) / next.gain;
            const double x = std::min(1., d / .05);
            next.wet = x * x * (3. - 2. * x);
        } else {
            next.gain = v.shape.gain;
            next.makeup = v.shape.makeup;
        }

        const double seconds = kTick / rate_;
        const double wander = v.centre.step(seconds), sway = v.width.step(seconds);
        const double reach = kDriftOctaves * v.drift.value;
        const double pitch = b.in(I_PITCH).value(c, i);
        const double centre = v.track.value * (std::isfinite(pitch) ? pitch : 0.) + reach * .7 * wander;
        const double side = .5 * v.spread.value + reach * .3 * sway;
        const double rl = std::exp2(std::clamp(centre - side, -12., 12.));
        const double rr = side == 0. ? rl : std::exp2(std::clamp(centre + side, -12., 12.));

        if (v.fresh) {
            v.shape = next;
            v.ratio_l = rl;
            v.ratio_r = rr;
            v.fresh = false;
        }
        const double f = 1. / kTick;
        const Shape &s = v.shape;
        Shape &t = v.shape_step;
        t.k = (next.k - s.k) * f;
        t.squash = (next.squash - s.squash) * f;
        t.gain = (next.gain - s.gain) * f;
        t.makeup = (next.makeup - s.makeup) * f;
        t.wet = (next.wet - s.wet) * f;
        t.second = (next.second - s.second) * f;
        t.band = (next.band - s.band) * f;
        v.moving = t.k != 0. || t.squash != 0. || t.gain != 0. || t.makeup != 0. || t.wet != 0. || t.second != 0. || t.band != 0.;
        for (int m = 0; m < kModes; ++m) {
            t.tap[m] = (next.tap[m] - s.tap[m]) * f;
            v.moving = v.moving || t.tap[m] != 0.;
        }
        v.target = next;
        v.step_l = (rl - v.ratio_l) * f;
        v.step_r = (rr - v.ratio_r) * f;
        v.end_l = rl;
        v.end_r = rr;

        if (v.mono) v.right = v.left; // the right side wasn't run since the last update
        v.left.trim();
        v.right.trim();
        if (v.slope.value == 0. && s.second == 0.) v.left.two = v.right.two = Svf{};
        // One side is enough while both would be the same.
        const bool same = !b.in(I_RIGHT).connected() && rl == rr && v.ratio_l == v.ratio_r;
        if (!same) v.mono = false;
        else if (v.left.distance(v.right) < 1.e-9) v.mono = true;
        v.left_in_tick = kTick;
    }

    static void ramp(Voice &v) {
        Shape &s = v.shape;
        const Shape &t = v.shape_step;
        s.k += t.k;
        s.squash += t.squash;
        s.gain += t.gain;
        s.makeup += t.makeup;
        s.wet += t.wet;
        s.second += t.second;
        s.band += t.band;
        for (int m = 0; m < kModes; ++m) s.tap[m] += t.tap[m];
    }
    // Land exactly on the target, so rounding never accumulates.
    static void finish(Voice &v, uint32_t n) {
        v.left_in_tick -= n;
        if (v.left_in_tick) return;
        v.shape = v.target;
        v.ratio_l = v.end_l;
        v.ratio_r = v.end_r;
    }
    void idle(const ws::Block &b, Voice &v, uint32_t c, uint32_t frames) {
        for (uint32_t i = 0, n; i < frames; i += n) {
            if (!v.left_in_tick) control(b, v, c, i);
            n = std::min(v.left_in_tick, frames - i);
            for (uint32_t k = 0; k < n; ++k) {
                if (v.moving) ramp(v);
                v.ratio_l += v.step_l;
                v.ratio_r += v.step_r;
            }
            finish(v, n);
        }
    }
    void run(const ws::Block &b, Voice &v, uint32_t c, uint32_t frames, float *lo, float *ro) {
        const auto inl = b.in(I_LEFT).ch(c), cutoff = b.param(P_CUTOFF).ch(c);
        const auto inr = b.in(I_RIGHT).connected() ? b.in(I_RIGHT).ch(c) : inl;
        const bool swept = !cutoff.is_constant;
        const double top = .45 * rate_, scale = kPi / rate_;
        const auto coefficient = [&](double hz) { return warp(scale * std::clamp(hz, 5., top)); };
        for (uint32_t i = 0, n; i < frames; i += n) {
            if (!v.left_in_tick) control(b, v, c, i);
            n = std::min(v.left_in_tick, frames - i);
            const bool steady = !swept && v.step_l == 0. && v.step_r == 0.;
            double gl = 0., gr = 0.;
            if (steady) {
                gl = coefficient(cutoff[0] * v.ratio_l);
                gr = v.ratio_r == v.ratio_l ? gl : coefficient(cutoff[0] * v.ratio_r);
            }
            for (uint32_t j = i; j < i + n; ++j) {
                if (v.moving) ramp(v);
                if (!steady) {
                    v.ratio_l += v.step_l;
                    gl = coefficient(cutoff[j] * v.ratio_l);
                    if (!v.mono) {
                        v.ratio_r += v.step_r;
                        gr = coefficient(cutoff[j] * v.ratio_r);
                    }
                }
                lo[j] = v.left.tick(clean(inl[j]), gl, v.shape);
                ro[j] = v.mono ? lo[j] : v.right.tick(clean(inr[j]), gr, v.shape);
            }
            finish(v, n);
        }
    }

    double rate_ = 48000., amount_ = 1.;
    uint64_t seed_ = 0;
    uint32_t active_ = 0;
    std::array<Voice, WS2_MAX_CHANNELS> voices_{};
};
} // namespace multi_filter

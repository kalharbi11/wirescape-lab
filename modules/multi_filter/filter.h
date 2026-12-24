// SPDX-License-Identifier: GPL-3.0-only
// One side (left or right) of one voice of essentials.multi_filter: a soft drive stage and up to two
// state-variable stages. No SDK dependency. Equations and sources: DESIGN.md.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace multi_filter {
enum Mode { LowPass, BandPass, HighPass, kModes };
constexpr double kPi = 3.14159265358979323846;

// tan(x) for 0 <= x <= 0.45 pi (Pade 5/4, relative error below 2e-5 there). Cheap enough for audio-rate sweeps.
inline double warp(double x) {
    const double q = x * x;
    return x * (945. - 105. * q + q * q) / (945. - 420. * q + 15. * q * q);
}

// What the two sides of a voice share at one sample. Ramped linearly between control ticks.
struct Shape {
    double k = 1.414;              // damping (1/Q) of the resonant stage
    double squash = 0.;            // how strongly a loud resonance damps itself
    double gain = 1., makeup = 1.; // drive stage
    double wet = 0.;               // 0: the drive stage is bypassed
    double second = 1.;            // 0: 12 dB, second stage off; 1: 24 dB
    std::array<double, kModes> tap{1., 0., 0.}; // which output is heard; one-hot unless a switch is fading
    double band = 1.;              // level of the band-pass output
};
constexpr double kFlatDamping = 1.8477590650225735; // second stage, Q 0.5412 (4-pole Butterworth pair)

struct Svf {
    double s1 = 0., s2 = 0.;
    // Trapezoidal state-variable filter. low, band and high come out of the same two integrators, so a mode
    // costs nothing extra and switching keeps the state.
    void tick(double x, double g, double k, double squash, double &low, double &band, double &high) {
        if (squash != 0.) {
            const double e = squash * s1 * s1;
            k += e / (1. + .5 * e); // extra damping only, at most 2: never less stable than the plain filter
        }
        high = (x - (k + g) * s1 - s2) / (1. + g * (g + k));
        const double a = g * high;
        band = a + s1;
        s1 = a + band;
        const double b = g * band;
        low = b + s2;
        s2 = b + low;
    }
    bool silent() const { return s1 == 0. && s2 == 0.; }
    void trim() { if (std::abs(s1) < 1.e-15 && std::abs(s2) < 1.e-15) s1 = s2 = 0.; }
    double distance(const Svf &o) const { return std::max(std::abs(s1 - o.s1), std::abs(s2 - o.s2)); }
};

struct Side {
    Svf one, two;
    double last = 0.; // previous drive input, for the antialiased curve

    float tick(double x, double g, const Shape &s) {
        if (s.wet != 0.) {
            // u/sqrt(1+u^2), averaged over the step from the last sample to this one (first-order
            // antiderivative antialiasing). For this curve the quotient simplifies and never divides by zero.
            const double u = x * s.gain;
            const double y = (u + last) / (std::sqrt(1. + u * u) + std::sqrt(1. + last * last)) * s.makeup;
            last = u;
            x += s.wet * (y - x);
        } else {
            last = 0.;
        }
        double low, band, high;
        one.tick(x, g, s.k, s.squash, low, band, high);
        double y = s.tap[LowPass] * low + s.tap[BandPass] * s.band * band + s.tap[HighPass] * high;
        if (s.second != 0.) {
            two.tick(y, g, kFlatDamping, 0., low, band, high);
            const double z = s.tap[LowPass] * low + s.tap[BandPass] * kFlatDamping * band + s.tap[HighPass] * high;
            y += s.second * (z - y);
        }
        return static_cast<float>(y);
    }
    bool silent() const { return one.silent() && two.silent() && last == 0.; }
    void trim() { one.trim(); two.trim(); if (std::abs(last) < 1.e-15) last = 0.; }
    double distance(const Side &o) const {
        return std::max({one.distance(o.one), two.distance(o.two), std::abs(last - o.last)});
    }
};
} // namespace multi_filter

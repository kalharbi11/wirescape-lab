// SPDX-License-Identifier: GPL-3.0-only
// Low-pass gate kernel: a vactrol model driving the Buchla 292 gate filter.
// Written for Wirescape from the equations in J. Parker and S. D'Angelo, "A digital model of the
// Buchla lowpass-gate", DAFx-13 (2013). No code is copied from any implementation.
//
// Layer 1 code in the core2 sense: C++17 and the standard library, floats in and floats out, no
// ports, IDs, engine or allocation. Everything it needs is an argument. Used by essentials.vca
// (Vactrol, Combo, Low-pass modes) and essentials.quad_vca (LPG mode).
//
// Moving to core2 (notes/items/lpg.md, "Moving to core2"): this file becomes the shared
// core2/dsp/include/wirescape/dsp/lpg.h (two modules use it, and a kernel may not include another
// module), the include of "signals.h" becomes "wirescape/dsp/schmitt.h" and ws::Schmitt becomes
// wirescape::dsp::Schmitt (the same class, moved). Nothing else changes.
#pragma once
#include "signals.h" // ws::Schmitt only: std-only MIT helper, = wirescape::dsp::Schmitt in core2
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace wirescape::dsp::lpg {

enum class Shape : uint32_t { Vactrol = 0, Combo = 1, Lowpass = 2 };
constexpr uint32_t kShapes = 3;

// Read-only coefficient tables, filled once off the render thread by prepare(rate).
// One instance serves every voice (the adapter keeps one).
class Tables {
  public:
    static constexpr uint32_t kTable = 256;
    static constexpr float kMaxLight = 1.25f; // control above 1 drives the cell a little harder
    static constexpr float kTail = .25f;      // measured: Decay ~ time for a 440 Hz tone to fall 40 dB

    void prepare(double rate) {
        dt_ = float(1.0 / rate);
        strike_frames_ = std::max<uint32_t>(1, uint32_t(.005 * rate + .5)); // 5 ms pulse
        fade_step_ = float(1.0 / std::max(1.0, .010 * rate));              // 10 ms shape fade
        const double pi = 3.14159265358979323846;
        // Paper, Table 1: C1 = 1 nF, C2 = 220 pF; C3 = 4.7 nF in low-pass mode;
        // R_alpha = 5 kOhm (the paper's VCA mode) or 5 MOhm (combo, low-pass). Resonance a = 0.
        struct Circuit { double c1, c2, c3, ra; };
        const Circuit circuits[kShapes] = {{1e-9, 220e-12, 0, 5e3}, {1e-9, 220e-12, 0, 5e6}, {1e-9, 220e-12, 4.7e-9, 5e6}};
        const double top = .45 * rate;
        for (uint32_t m = 0; m < kShapes; ++m) {
            const Circuit &c = circuits[m];
            const double norm = 1 + 2 * resistance(1.0) / c.ra; // unity gain at drive 1
            for (uint32_t j = 0; j <= kTable; ++j) {
                const double u = double(j) / kTable;
                const double light = kMaxLight * u * u * u * u;
                const double rf = resistance(light);
                // H(s) = 1 / (a1 + a2 s + a3 s^2), the paper's 292 model with a = 0.
                const double a1 = 1 + 2 * rf / c.ra;
                const double a2 = rf * (2 * c.c1 + c.c2 + c.c3 + (c.c2 + c.c3) * rf / c.ra);
                const double a3 = rf * rf * c.c1 * (c.c2 + c.c3);
                const double w0 = std::sqrt(a1 / a3);
                const double fc = std::min(top, w0 / (2 * pi));
                g_[m][j] = float(std::tan(pi * fc / rate));
                k_[m][j] = float(a2 / std::sqrt(a1 * a3)); // 2 * zeta
                gain_[m][j] = float(norm / a1);            // DC gain R_alpha / (R_alpha + 2 R), normalised
            }
        }
        for (uint32_t i = 0; i <= 256; ++i) response_[i] = float(.060 * std::pow(25.0, double(i) / 256.0));
    }

    // A 0..1 release control (Quad VCA's Response) to Decay seconds, 60 ms .. 1.5 s, exponential.
    float response_seconds(float r) const noexcept {
        const float scaled = std::clamp(r, 0.f, 1.f) * 256.f;
        const uint32_t i = std::min<uint32_t>(uint32_t(scaled), 255u);
        return response_[i] + (response_[i + 1] - response_[i]) * (scaled - float(i));
    }

    // Vactrol resistance (Ohm) for drive 0..kMaxLight. LED current is taken as proportional to
    // drive, 40 mA at drive 1 (the paper's upper clamp). Paper eq. (39): R = A / I^1.4 + B.
    static double resistance(double light) {
        const double current = std::max(.040 * light, 1e-9);
        return 3.4645912 / std::pow(current, 1.4) + 1136.2129956;
    }

  private:
    friend class Gate;
    float dt_ = 1.f / 48000.f, fade_step_ = 1.f / 480.f;
    uint32_t strike_frames_ = 240;
    std::array<std::array<float, kTable + 1>, kShapes> g_{}, k_{}, gain_{};
    std::array<float, 257> response_{};
};

// One voice of the gate. Brace defaults and reset(); the adapter keeps one per channel (16).
class Gate {
  public:
    void reset() noexcept { *this = Gate{}; }

    // One sample. control: the level, 0..1 nominal (it lights the vactrol). strike: a trigger or gate;
    // each rising edge through 0.5 lights the cell fully for 5 ms. decay_s: the vactrol's let-go,
    // seconds. A shape change fades from the old shape to the new one over 10 ms.
    float step(const Tables &t, float x, float control, float strike, float decay_s, Shape shape) noexcept {
        if (!started_) { shape_ = shape; started_ = true; } // a fresh voice starts in its shape
        else if (shape != shape_) { before_ = now_; old_ = shape_; shape_ = shape; morph_ = 1.f; }
        const bool high = schmitt_.process(strike);
        if (high && !strike_high_) pulse_ = t.strike_frames_;
        strike_high_ = high;
        if (pulse_) { --pulse_; control += 1.f; }
        if (!(control == control)) control = 0.f; // NaN in: treat as dark, never latch it
        if (!(x == x)) x = 0.f;
        decay_s = std::max(decay_s, .01f);
        float y = cell(t, now_, x, control, decay_s, shape_);
        if (morph_ > 0.f) {
            const float old = cell(t, before_, x, control, decay_s, old_);
            morph_ = std::max(0.f, morph_ - t.fade_step_);
            y += morph_ * (old - y);
        }
        return y;
    }

    // A row of n samples. strike may be null (unpatched).
    void render(const Tables &t, const float *audio, const float *control, const float *strike, const float *decay_s,
                Shape shape, float *out, uint32_t n) noexcept {
        for (uint32_t i = 0; i < n; ++i) out[i] = step(t, audio[i], control[i], strike ? strike[i] : 0.f, decay_s[i], shape);
    }

  private:
    struct Cell {
        float light = 0;        // vactrol drive state, 0 (dark) .. kMaxLight
        float ic1 = 0, ic2 = 0; // filter integrator states
    };
    static float cell(const Tables &t, Cell &v, float x, float control, float decay_s, Shape shape) noexcept {
        // LED current follows control squared, so the knob and CV spread over the dark end,
        // where the vactrol's resistance (and the sound) changes most.
        const float c = std::clamp(control, 0.f, 1.118f);
        const float target = c * c;
        // Vactrol: a one-pole whose time constant depends on direction and is faster when the cell
        // is lit (the paper: about 12 ms rise, a slow fall). The fall slows as it darkens: a quick
        // drop, then a long tail.
        const float lit = std::min(v.light, 1.f);
        const float tau = target > v.light ? .012f * (1.f - .8f * lit)
                                           : Tables::kTail * decay_s * (.2f + .8f * (1.f - lit));
        const float a = t.dt_ / (2.f * tau);
        v.light += (target - v.light) * (2.f * a / (1.f + a));
        if (v.light < 1e-12f) v.light = 0.f;
        // Table index: the fourth root spreads the dark end, where the resistance changes fastest.
        const float pos = std::sqrt(std::sqrt(v.light * (1.f / Tables::kMaxLight))) * float(Tables::kTable);
        const uint32_t i = std::min<uint32_t>(uint32_t(pos), Tables::kTable - 1);
        const float f = pos - float(i);
        const uint32_t m = uint32_t(shape);
        const auto &G = t.g_[m], &K = t.k_[m], &A = t.gain_[m];
        const float g = G[i] + (G[i + 1] - G[i]) * f, k = K[i] + (K[i + 1] - K[i]) * f;
        const float gain = A[i] + (A[i + 1] - A[i]) * f;
        // Trapezoidal (topology-preserving) state-variable low-pass, stable under fast modulation.
        const float a1 = 1.f / (1.f + g * (g + k));
        const float v1 = (v.ic1 + g * (x - v.ic2)) * a1;
        const float v2 = v.ic2 + g * v1;
        v.ic1 = 2.f * v1 - v.ic1;
        v.ic2 = 2.f * v2 - v.ic2;
        if (std::abs(v.ic1) < 1e-20f) v.ic1 = 0.f;
        if (std::abs(v.ic2) < 1e-20f) v.ic2 = 0.f;
        return v2 * gain;
    }

    Cell now_{}, before_{};
    Shape shape_ = Shape::Combo, old_ = Shape::Combo;
    float morph_ = 0.f;
    uint32_t pulse_ = 0;
    bool started_ = false, strike_high_ = false;
    ws::Schmitt schmitt_{};
};

} // namespace wirescape::dsp::lpg

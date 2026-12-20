// SPDX-License-Identifier: GPL-3.0-only
// Drum Machine kernel: small DSP helpers. Plain C++17, no SDK dependency (core2-ready).
// Original code. The state-variable filter follows Andrew Simper's published "linear trapezoidal
// integrated SVF" derivation (Cytomic technical paper, 2013); polyBLEP follows Valimaki/Huovilainen
// (IEEE SPM 2007). See DESIGN.md "Sources".
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace drum {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

// Counter-keyed randomness (splitmix64 finaliser): the same seed, track and counter always give the
// same value, so nothing random is stored between hits and transport jumps cost nothing.
inline uint64_t mix64(uint64_t x) noexcept {
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}
// Uniform in [0, 1).
inline float hash01(uint64_t seed, uint32_t track, uint64_t counter, uint32_t stream) noexcept {
    const uint64_t key = mix64(seed * UINT64_C(0x9e3779b97f4a7c15) + (uint64_t(track) << 8) + stream + 1);
    return float(mix64(key + UINT64_C(0x9e3779b97f4a7c15) * (counter + 1)) >> 40) * (1.f / 16777216.f);
}
inline uint32_t hash32(uint64_t seed, uint32_t track, uint64_t counter, uint32_t stream) noexcept {
    const uint64_t key = mix64(seed * UINT64_C(0x9e3779b97f4a7c15) + (uint64_t(track) << 8) + stream + 1);
    return uint32_t(mix64(key ^ (counter * UINT64_C(0xd1b54a32d192ed03))) >> 32);
}

// White noise in [-1, 1): xorshift32. Seeded per hit from hash32, so every hit differs but renders
// are deterministic.
struct Noise {
    uint32_t s = 0x2545f491u;
    void seed(uint32_t v) noexcept { s = v ? v : 0x2545f491u; }
    float next() noexcept {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return float(int32_t(s)) * (1.f / 2147483648.f);
    }
};

// Topology-preserving state-variable filter (Simper). Coefficients are set once per hit.
struct Svf {
    float k = 1.414f, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set(float hz, float q, float rate) noexcept {
        hz = std::clamp(hz, 10.f, rate * 0.45f);
        const float g = std::tan(kPi * hz / rate);
        k = 1.f / std::max(q, 0.05f);
        a1 = 1.f / (1.f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void clear() noexcept { ic1 = ic2 = 0; }
    struct Out { float lp, bp, hp; };
    Out tick(float v0) noexcept {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.f * v1 - ic1;
        ic2 = 2.f * v2 - ic2;
        return {v2, v1, v0 - k * v1 - v2};
    }
    float lp(float v) noexcept { return tick(v).lp; }
    float hp(float v) noexcept { return tick(v).hp; }
    // Band-pass normalised to 0 dB at the centre.
    float bp(float v) noexcept { return tick(v).bp * k; }
};

// Two-point polynomial band-limited step residual.
inline float poly_blep(float t, float dt) noexcept {
    if (t < dt) { t /= dt; return t + t - t * t - 1.f; }
    if (t > 1.f - dt) { t = (t - 1.f) / dt; return t * t + t + t + 1.f; }
    return 0.f;
}
// Band-limited square (polyBLEP at both edges). inc = hz / rate, below 0.5.
struct BlepSquare {
    float phase = 0, inc = 0;
    float tick() noexcept {
        float v = phase < 0.5f ? 1.f : -1.f;
        v += poly_blep(phase, inc);
        float t = phase + 0.5f;
        if (t >= 1.f) t -= 1.f;
        v -= poly_blep(t, inc);
        phase += inc;
        if (phase >= 1.f) phase -= 1.f;
        return v;
    }
};

// Smooth odd soft clip: a rational tanh approximation, exact at 0, slope 1, flat at |x| = 3.
inline float soft(float x) noexcept {
    x = std::clamp(x, -3.f, 3.f);
    return x * (27.f + x * x) / (27.f + 9.f * x * x);
}
// Track drive: 0 = clean. Gain up to 8x into the soft clip, normalised so a full-scale input stays
// full scale (quieter parts come up: the "gentle drive" density).
inline float drive(float x, float amount) noexcept {
    if (!(amount > 0.f)) return x;
    const float g = 1.f + 7.f * std::min(amount, 1.f);
    return soft(x * g) / soft(g);
}

// Per-sample multiplier that falls by 60 dB in `seconds` (T60).
inline float t60_coef(float seconds, float rate) noexcept {
    return std::exp(-6.907755f / (std::max(seconds, 1e-4f) * rate));
}
// Per-sample multiplier for a time constant.
inline float tau_coef(float seconds, float rate) noexcept {
    return std::exp(-1.f / (std::max(seconds, 1e-5f) * rate));
}
inline float semitones(float st) noexcept { return std::exp2(st * (1.f / 12.f)); }
inline float clamp01(float x) noexcept { return std::isfinite(x) ? std::clamp(x, 0.f, 1.f) : 0.f; }

// Schmitt trigger for trigger inputs: high above 0.5, low below 0.25 (the SDK's thresholds).
struct Schmitt {
    bool high = false;
    // Returns true on a rising edge.
    bool rise(float v) noexcept {
        if (!high && v > 0.5f) { high = true; return true; }
        if (high && v < 0.25f) high = false;
        return false;
    }
};

}  // namespace drum

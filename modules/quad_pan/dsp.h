// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace quad_pan {
// Constant-power 2-D panner: one (poly) input to four corner outputs.
// x: -1 left .. +1 right; y: -1 front .. +1 back. Per voice, audio-rate OK.
// Gains: FL = cos(tx)cos(ty), FR = sin(tx)cos(ty), RL = cos(tx)sin(ty), RR = sin(tx)sin(ty),
// tx = (x+1)pi/4, ty = (y+1)pi/4, so FL^2+FR^2+RL^2+RR^2 = 1 everywhere.
struct QuadPan {
    static constexpr ws::Info info{"essentials.quad_pan", "Quad Pan", 1};
    static constexpr std::array inputs{ws::port("audio", "Audio", WS2_AUDIO)};
    static constexpr std::array outputs{ws::port("fl", "Front L", WS2_AUDIO), ws::port("fr", "Front R", WS2_AUDIO),
                                        ws::port("rl", "Rear L", WS2_AUDIO), ws::port("rr", "Rear R", WS2_AUDIO)};
    static constexpr uint32_t kPos = WS2_MODULATABLE | WS2_PER_VOICE | WS2_AUDIO_RATE_OK | WS2_AUTOMATABLE;
    static constexpr std::array params{ws::param("x", "Left/Right", -1, 1, 0, "", kPos, WS2_LINEAR, 0),
                                       ws::param("y", "Front/Back", -1, 1, 0, "", kPos, WS2_LINEAR, 1)};

    void prepare(const ws::Setup &) {
        for (uint32_t i = 0; i <= 256; ++i)
            sine_[i] = float(std::sin(1.57079632679489661923 * double(i) / 256.0)); // sin(p*pi/2)
    }
    void reset() {}
    void process(ws::Block &b) {
        const uint32_t voices = std::min<uint32_t>(b.channels(), uint32_t(16));
        const auto in = b.in(0);
        const auto px = b.param(0), py = b.param(1);
        const bool constant = in.constant() && px.constant() && py.constant();
        for (uint32_t k = 0; k < 4; ++k) {
            b.out(k).set_channels(voices);
            b.out(k).mark_constant(constant);
        }
        const uint32_t frames = constant ? 1u : b.frames();
        const uint32_t xc = std::max<uint32_t>(px.channels(), 1u), yc = std::max<uint32_t>(py.channels(), 1u);
        for (uint32_t v = 0; v < voices; ++v) {
            const ws::Channel src = in.ch(v); // unconnected -> reads 0; mono broadcasts
            const ws::Channel xs = px.ch(v < xc ? v : 0), ys = py.ch(v < yc ? v : 0);
            float *fl = b.out(0).ch(v), *fr = b.out(1).ch(v), *rl = b.out(2).ch(v), *rr = b.out(3).ch(v);
            if (!fl || !fr || !rl || !rr) continue;
            for (uint32_t i = 0; i < frames; ++i) {
                const float ux = .5f * (std::clamp(xs[i], -1.f, 1.f) + 1.f); // 0 left .. 1 right
                const float uy = .5f * (std::clamp(ys[i], -1.f, 1.f) + 1.f); // 0 front .. 1 back
                const float gl = lookup(1.f - ux), gr = lookup(ux);         // cos, sin
                const float gf = lookup(1.f - uy), gb = lookup(uy);
                const float s = src[i];
                fl[i] = s * gl * gf;
                fr[i] = s * gr * gf;
                rl[i] = s * gl * gb;
                rr[i] = s * gr * gb;
            }
        }
    }

  private:
    float lookup(float p) const noexcept { // sin(p*pi/2), p in [0,1]
        const float scaled = std::clamp(p, 0.f, 1.f) * 256.f;
        const uint32_t i = std::min<uint32_t>(uint32_t(scaled), 255u);
        return sine_[i] + (sine_[i + 1] - sine_[i]) * (scaled - float(i));
    }
    std::array<float, 257> sine_{};
};
} // namespace quad_pan

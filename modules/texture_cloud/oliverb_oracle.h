// SPDX-License-Identifier: GPL-3.0-only
// The Oliverb oracle's shared stimulus, settings and hash. Included by tests.cpp (the module's
// Shimmer stage) and oliverb_reference.cpp (Parasites' own Oliverb, built against the Parasites
// tree), so both executables feed bit-identical input and controls. No upstream header here.
#pragma once
#include "core.h"
#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

namespace texture_cloud::oracle {
constexpr double kRate = 32000., kSeconds = 4.;
constexpr uint64_t kSeed = 42;
inline uint32_t rng() { return static_cast<uint32_t>(kSeed ^ (kSeed >> 32) ^ 0x9e3779b9u); } // dsp.h rng_seed
constexpr int kCases = 3;
inline const char *name(int which) { return which == 0 ? "plain" : which == 1 ? "shimmer+12" : "freeze"; }

// Settings after the adapter's clamping. Freeze turns on at 1.5 s in the freeze case.
inline Controls setting(int which, double t) {
    Controls c;
    c.mode = kShimmerMode;
    if (which == 0) {
        c.size = .6f; c.pitch = 0.f; c.density = .7f; c.texture = .4f; c.spread = .6f; c.feedback = .3f; c.reverb = .4f;
    } else if (which == 1) {
        c.size = .8f; c.pitch = 12.f; c.density = .75f; c.texture = .45f; c.spread = .8f; c.feedback = .3f; c.reverb = .3f;
    } else {
        c.size = .5f; c.pitch = -7.f; c.density = .6f; c.texture = .7f; c.spread = .4f; c.feedback = .6f; c.reverb = .7f;
        c.freeze = t >= 1.5;
    }
    return c;
}

// Stereo plucks through the int16 codec boundary, as the processor reads them (/32768).
inline std::unique_ptr<FrameF[]> input() {
    constexpr double pi = 3.14159265358979323846;
    constexpr double notes[4] = {220., 329.63, 261.63, 392.};
    const size_t n = size_t(kRate * kSeconds);
    auto x = std::make_unique<FrameF[]>(n);
    auto q = [](double v) {
        const double s = std::clamp(std::floor(v * 32768. + .5), -32768., 32767.);
        return static_cast<float>(static_cast<int16_t>(s)) / 32768.0f;
    };
    for (size_t i = 0; i < n; ++i) {
        const double t = double(i) / kRate, tn = std::fmod(t, .5), f = notes[size_t(t / .5) % 4];
        const double env = std::exp(-7. * tn);
        x[i] = {q(env * .5 * std::sin(2. * pi * f * tn)), q(env * .45 * std::sin(2. * pi * f * 1.003 * tn + .4))};
    }
    return x;
}

struct Result { uint64_t hash = 0xcbf29ce484222325ull; double rms = 0; };

// Runs one case through `engine(const Controls &, FrameF *io, size_t frames)` in 32-frame blocks,
// controls read at each block's first frame. Hashes the float output bits (FNV-1a 64).
template <class Engine> Result run(int which, Engine &&engine) {
    const auto x = input();
    constexpr size_t kFrames = size_t(kRate * kSeconds);
    Result r;
    double energy = 0;
    FrameF io[kBlock];
    for (size_t start = 0; start + kBlock <= kFrames; start += kBlock) {
        std::copy_n(x.get() + start, kBlock, io);
        engine(setting(which, double(start) / kRate), io, size_t(kBlock));
        for (const FrameF &f : io) {
            for (float v : {f.l, f.r}) {
                uint32_t bits;
                std::memcpy(&bits, &v, 4);
                for (int b = 0; b < 4; ++b) {
                    r.hash ^= (bits >> (8 * b)) & 0xffu;
                    r.hash *= 0x100000001b3ull;
                }
                energy += double(v) * v;
            }
        }
    }
    r.rms = std::sqrt(energy / double(2 * kFrames));
    return r;
}

inline void print(int which, const Result &r) {
    std::printf("oliverb %s fnv1a64 %016" PRIx64 "\n", name(which), r.hash);
}
} // namespace texture_cloud::oracle

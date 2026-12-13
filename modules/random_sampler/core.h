// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The adapter's only view of the upstream generators. No upstream header is included here, so
// module wrappers compiled in the built-in registry (which see other ports' include paths and
// forced includes) never parse upstream code. core.cpp holds everything that does, including the
// firmware glue copied from marbles/marbles.cc.
#include <cstddef>
#include <cstdint>

namespace random_sampler {
constexpr uint32_t kBlock = 5;              // marbles/io_buffer.h kBlockSize
constexpr uint32_t kCoreRate = 32000;       // marbles/marbles.cc kSampleRate
constexpr uint32_t kGateDelay = 2;          // marbles/marbles.cc kGateDelay
constexpr size_t kEngineBytes = 32768;      // >= sizeof(Engine), checked in core.cpp
constexpr uint32_t kCvOutputs = 4;          // X1, X2, X3, Y
constexpr uint32_t kGateOutputs = 3;        // T1, T2, T3

// stmlib::GateFlags bits (stmlib/utils/gate_flags.h); core.cpp checks they match.
enum : uint8_t { kGateLow = 0, kGateHigh = 1, kGateRising = 2, kGateFalling = 4 };
inline uint8_t gate_flags(uint8_t previous, bool current) {
    previous &= kGateHigh;
    if (current) return previous ? uint8_t(kGateHigh) : uint8_t(kGateRising | kGateHigh);
    return previous ? uint8_t(kGateFalling) : uint8_t(kGateLow);
}

// What the firmware's cv_reader and settings supply once per core block. The adapter fills it
// from the parameters' effective values at the block's first frame (unclamped; Core::run clamps
// to the ranges cv_reader.cc and settings.cc allow).
struct Controls {
    float rate = 0.f, t_bias = .5f, t_jitter = 0.f, deja_vu = 0.f, length = .5f;
    float x_spread = .5f, x_bias = .5f, x_steps = .5f;
    int32_t t_deja_vu = 0, x_deja_vu = 0, t_model = 0, t_range = 1;
    int32_t x_mode = 0, x_range = 2, x_scale = 0, external = 0;
    float pw_mean = .5f, pw_random = 0.f, y_spread = .5f, y_bias = .5f, y_steps = 0.f, y_divider = .5f;
    int32_t y_range = 2;
    float x_ext = 0.f;                   // external X voltage, volts (the X-spread jack's raw CV)
    bool t_patched = false, xy_patched = false;
    bool reset = false;                  // a reset edge arrived since the previous block
};

// One block of firmware outputs before unit scaling: volts in X1, X2, X3, Y order, and the
// three gates after the firmware's 2-frame gate delay.
struct BlockOut {
    float cv[kBlock][kCvOutputs]{};
    uint8_t gate[kBlock][kGateOutputs]{};
};

// TGenerator + XYGenerator and the firmware glue state, in caller storage.
class Core {
public:
    Core() = default;
    Core(const Core &) = delete;
    Core &operator=(const Core &) = delete;
    ~Core();
    // Zero storage, placement-new, then marbles.cc Init(): note filter, Déjà vu length
    // quantiser, RandomGenerator::Init(seed), RandomStream, both generators at 32 kHz, scales.
    void init(uint32_t seed);
    bool ready() const { return engine_ != nullptr; }
    // marbles.cc Process() for one block. t_clock and xy_clock are per-frame gate flags.
    void run(const Controls &c, const uint8_t *t_clock, const uint8_t *xy_clock, BlockOut &out);
    bool deja_vu_lock() const;
    int deja_vu_length() const; // the quantised loop length of the last block

private:
    alignas(16) unsigned char storage_[kEngineBytes]{};
    void *engine_ = nullptr;
};
} // namespace random_sampler

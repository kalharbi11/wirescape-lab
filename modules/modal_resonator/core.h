// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The adapter's only view of the upstream resonator. No upstream header is included here, so
// module wrappers compiled in the built-in registry (which see other ports' include paths and
// forced includes) never parse upstream code. core.cpp holds everything that does.
#include <cstddef>
#include <cstdint>

namespace modal_resonator {
constexpr uint32_t kBlock = 24;                // rings/dsp/dsp.h kMaxBlockSize
constexpr double kCoreRate = 48000.;           // rings/dsp/dsp.h kSampleRate
constexpr size_t kReverbWords = 32768;         // rings/rings.cc reverb_buffer
constexpr int32_t kChordModel = 6;             // the string-synth ("easter egg") part
constexpr int32_t kModels = 7;
constexpr int32_t kChords = 11;                // rings/dsp/performance_state.h kNumChords

// Layout mirrors of rings::PerformanceState and rings::Patch, checked in core.cpp.
struct Performance {
    bool strum = false, internal_exciter = true, internal_strum = true, internal_note = true;
    float tonic = 12.f, note = 0.f, fm = 0.f;
    int32_t chord = 0;
};
struct Patch { float structure = 0.f, brightness = 0.f, damping = 0.f, position = 0.f; };

// Strummer + Part + StringSynthPart + reverb buffer in one caller-owned WS2_LARGE block.
// Every upstream Init and Process runs inside the per-instance RNG scope.
class Core {
public:
    static size_t storage_bytes();        // bytes for attach(), 64-byte aligned
    Core() = default;
    Core(const Core &) = delete;
    Core &operator=(const Core &) = delete;
    ~Core();
    void attach(void *storage) { storage_ = static_cast<unsigned char *>(storage); }
    bool attached() const { return storage_ != nullptr; }
    // Zero the storage, placement-new all three objects and Init them as rings.cc:136-138 does,
    // then set polyphony (voices 1, 2 or 4) and model.
    void rebuild(uint32_t &rng, int32_t model, int32_t voices);
    // One 24-frame block (rings.cc FillBuffer, without the int16 output stage). `ps.strum` holds
    // the strum input's rising edge on entry and the Strummer's decision on return. A switch into
    // or out of the chord model re-Inits the part being entered (they share the reverb buffer).
    void run(uint32_t &rng, Performance &ps, const Patch &patch, int32_t model, int32_t voices,
             const float *in, float *out, float *aux);
    // Read-only views for tests.
    int32_t part_model() const;
    int32_t part_polyphony() const;
    bool chord_active() const { return chord_active_; }
    uint32_t reinits() const { return reinits_; }

private:
    void configure(int32_t model, int32_t voices);
    unsigned char *storage_ = nullptr;
    void *strummer_ = nullptr, *part_ = nullptr, *synth_ = nullptr;
    uint16_t *reverb_ = nullptr;
    float gated_[kBlock]{};
    float in_level_ = 0.f;        // rings.cc in_level (noise-gate follower)
    int32_t voices_ = 1;
    bool chord_active_ = false;
    uint32_t reinits_ = 0;
};
} // namespace modal_resonator

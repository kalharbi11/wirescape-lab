// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The adapter's only view of the upstream voice. No upstream header is included here, so module
// wrappers compiled in the built-in registry (which see other ports' include paths and forced
// includes) never parse upstream code. core.cpp holds everything that does.
#include <cstddef>
#include <cstdint>

namespace modal_voice {
constexpr uint32_t kBlock = 16; // elements/dsp/dsp.h kMaxBlockSize; the firmware's codec block

// sizeof(elements::Voice) for this build (about 107 KiB); the voice lives in caller storage.
size_t voice_bytes();
// The firmware's output codec stage, as core.cpp applies it (exposed for the tests' oracle).
float codec(float x);

// What one 16-frame core block reads, captured at the block's first frame. Values are the
// unclamped parameter sums; Core::run clamps them as upstream's control scaler does.
struct Controls {
    int32_t model = 0;            // 0 modal, 1 string, 2 strings (elements/dsp/voice.h:50)
    float envelope = 1.f, bow = 0.f, bow_timbre = .5f;
    float blow = 0.f, flow = .5f, blow_timbre = .5f;
    float strike = .8f, mallet = .5f, strike_timbre = .5f;
    float geometry = .2f, brightness = .5f, damping = .25f, position = .3f;
    float space = .5f, strength = .5f;
    float note = 60.f;            // MIDI note, before Part::Process's (note + 48) * 256 lookup
    bool gate = false;
    float bow_slope = 6.f; // Stage 2: the bow table slope (bow-slope.patch); 6 is upstream's
};

// One elements::Voice plus the per-voice part of Part::Process (space law, mixdown, soft limit,
// metering and panic). All upstream calls run inside the voice's RNG scope.
class Core {
public:
    Core() = default;
    Core(const Core &) = delete;
    Core &operator=(const Core &) = delete;
    ~Core();
    void attach(void *storage) {
        storage_ = storage;
        voice_ = nullptr; // a re-prepare drops the voice built in the previous arena (trivial destructor)
    }
    bool attached() const { return storage_ != nullptr; }
    // Zero the storage, placement-new, Init (as the firmware's static Part, which starts zeroed).
    void rebuild(uint32_t &rng);
    // One core block: kBlock frames of blow/strike in, left/right out.
    void run(uint32_t &rng, const Controls &c, const float *blow, const float *strike, float *left, float *right);
    float resonator_level() const { return resonator_level_; }

private:
    void *storage_ = nullptr;
    void *voice_ = nullptr;
    float resonator_level_ = 0.f;
    bool panic_ = false;
};
} // namespace modal_voice

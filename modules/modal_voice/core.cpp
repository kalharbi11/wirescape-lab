// SPDX-License-Identifier: GPL-3.0-only
// The only adapter translation unit that includes upstream headers. Built into
// modal_voice_upstream with the same flags and forced include as the upstream sources.
#include "rng_scope.hpp"
#include "elements/dsp/voice.h"
#include "elements/resources.h"
#include "stmlib/dsp/dsp.h"
#include "core.h"
#include <algorithm>
#include <cstring>
#include <new>

namespace modal_voice {
static_assert(alignof(elements::Voice) <= 32, "voice alignment");
static_assert(kBlock == elements::kMaxBlockSize, "core block");

namespace {
elements::Voice &get(void *p) { return *static_cast<elements::Voice *>(p); }
// cv_scaler.cc:172-186: most fields are constrained to [0, 0.9995], strike timbre to 0.995.
float knob(float v, float high = .9995f) { return std::clamp(v, 0.f, high); }
float unit(float v) { return std::clamp(v, 0.f, 1.f); }
} // namespace

// The firmware's codec stage (elements/elements.cc:105-106, stmlib SoftConvert) without the int16
// rounding: soft limit at half gain, clipped to full scale. It bounds the output at +-1.
float codec(float x) { return std::clamp(stmlib::SoftLimit(x * 0.5f), -1.f, 1.f); }

size_t voice_bytes() { return sizeof(elements::Voice); }

Core::~Core() {
    if (voice_) get(voice_).~Voice();
}

void Core::rebuild(uint32_t &rng) {
    RngScope scope(rng);
    if (voice_) get(voice_).~Voice();
    voice_ = nullptr;
    // The firmware's Part (and its voices) are static, so zeroed before Init.
    std::memset(storage_, 0, sizeof(elements::Voice));
    voice_ = new (storage_) elements::Voice();
    get(voice_).Init();
    resonator_level_ = 0.f;
    panic_ = false;
}

void Core::run(uint32_t &rng, const Controls &c, const float *blow, const float *strike, float *left, float *right) {
    elements::Voice &voice = get(voice_);
    RngScope scope(rng);
    // Part::Process (elements/dsp/part.cc:150-212) for one voice, without the reverb and the
    // Ominous voice. A panicked voice resets its resonator and passes the inputs for one block.
    if (panic_) {
        voice.Panic();
        resonator_level_ = 0.f;
        panic_ = false;
        for (uint32_t j = 0; j < kBlock; ++j) {
            left[j] = codec(blow[j]);
            right[j] = codec(strike[j]);
        }
        return;
    }
    elements::Patch patch{};
    // Part::Init's values for the fields the hardware never exposes (part.cc:39-58).
    patch.exciter_signature = 0.f;
    patch.resonator_modulation_frequency = .5f / elements::kSampleRate;
    patch.resonator_modulation_offset = .1f;
    patch.reverb_diffusion = .625f;
    patch.reverb_lp = .7f;
    patch.modulation_frequency = 0.f;
    patch.exciter_envelope_shape = unit(c.envelope);
    patch.exciter_bow_level = unit(c.bow);
    patch.exciter_bow_timbre = knob(c.bow_timbre);
    patch.exciter_blow_level = unit(c.blow);
    patch.exciter_blow_meta = knob(c.flow);
    patch.exciter_blow_timbre = knob(c.blow_timbre);
    patch.exciter_strike_level = unit(c.strike);
    patch.exciter_strike_meta = knob(c.mallet);
    patch.exciter_strike_timbre = knob(c.strike_timbre, .995f);
    patch.resonator_geometry = knob(c.geometry);
    patch.resonator_brightness = knob(c.brightness);
    patch.resonator_damping = knob(c.damping);
    patch.resonator_position = knob(c.position);
    patch.space = unit(c.space);

    float space = patch.space >= 1.0f ? 1.0f : patch.space;
    const float raw_gain = space <= 0.05f ? 1.0f : (space <= 0.1f ? 2.0f - space * 20.0f : 0.0f);
    space = space >= 0.1f ? space - 0.1f : 0.0f;
    const float spread = space <= 0.7f ? space : 0.7f;

    int32_t pitch = static_cast<int32_t>((c.note + 48.0f) * 256.0f);
    if (pitch < 0) {
        pitch = 0;
    } else if (pitch >= 65535) {
        pitch = 65535;
    }
    voice.set_bow_slope(c.bow_slope);
    voice.set_resonator_model(static_cast<elements::ResonatorModel>(std::clamp(c.model, 0, 2)));
    float raw[kBlock], center[kBlock], sides[kBlock];
    voice.Process(patch, elements::lut_midi_to_f_high[pitch >> 8] * elements::lut_midi_to_f_low[pitch & 0xff],
                  unit(c.strength), c.gate, blow, strike, raw, center, sides, kBlock);
    // Mixdown: main is the right jack, aux the left (elements/elements.cc:103-106).
    float level = resonator_level_;
    // In silence the resonator's output falls to about 1e-25. The soft limiters square it, and the panic meter
    // settles on main squared and then takes differences of such numbers: both give denormal numbers, which
    // WebAssembly can't flush to zero and which are very slow. On the web the buses start at kFloor (-360 dB)
    // instead of zero and the meter's square gets kSquareFloor (-200 dB), so everything stays normal.
#ifdef __EMSCRIPTEN__
    constexpr float kFloor = 1e-18f, kSquareFloor = 1e-20f;
#else
    constexpr float kFloor = 0.f, kSquareFloor = 0.f; // the engine flushes denormals to zero here
#endif
    for (uint32_t j = 0; j < kBlock; ++j) {
        const float side = sides[j] * spread;
        const float r = center[j] - side;
        const float l = center[j] + side;
        float main = kFloor, aux = kFloor; // the part's mix buses start at zero (part.cc:166-167)
        main += r;
        aux += l + (raw[j] - l) * raw_gain;
        main = stmlib::SoftLimit(main);
        right[j] = codec(main);
        left[j] = codec(stmlib::SoftLimit(aux));
        const float error = main * main + kSquareFloor - level;
        level += error * (error > 0.0f ? 0.05f : 0.0005f);
    }
    resonator_level_ = level;
    if (level >= 200.0f) panic_ = true;
}
} // namespace modal_voice

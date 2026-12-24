// SPDX-License-Identifier: GPL-3.0-only
// The only adapter translation unit that includes upstream headers. Built into
// modal_resonator_upstream with the same flags and forced include as the upstream sources.
#include "rng_scope.hpp"
#include "rings/dsp/part.h"
#include "rings/dsp/string_synth_part.h"
#include "rings/dsp/strummer.h"
#include "core.h"
#include <algorithm>
#include <cstring>
#include <new>

namespace modal_resonator {
static_assert(kBlock == rings::kMaxBlockSize, "core block");
static_assert(rings::kMaxPolyphony == 4 && rings::kNumChords == kChords, "upstream constants");
static_assert(sizeof(Performance) == sizeof(rings::PerformanceState)
                  && offsetof(Performance, internal_exciter) == offsetof(rings::PerformanceState, internal_exciter)
                  && offsetof(Performance, internal_strum) == offsetof(rings::PerformanceState, internal_strum)
                  && offsetof(Performance, internal_note) == offsetof(rings::PerformanceState, internal_note)
                  && offsetof(Performance, tonic) == offsetof(rings::PerformanceState, tonic)
                  && offsetof(Performance, note) == offsetof(rings::PerformanceState, note)
                  && offsetof(Performance, fm) == offsetof(rings::PerformanceState, fm)
                  && offsetof(Performance, chord) == offsetof(rings::PerformanceState, chord),
              "PerformanceState layout");
static_assert(sizeof(Patch) == sizeof(rings::Patch) && offsetof(Patch, damping) == offsetof(rings::Patch, damping)
                  && offsetof(Patch, position) == offsetof(rings::Patch, position),
              "Patch layout");

namespace {
constexpr size_t kAlign = 64;
constexpr size_t up(size_t n) { return (n + kAlign - 1) / kAlign * kAlign; }
constexpr size_t kStrummerAt = 0;
constexpr size_t kPartAt = kStrummerAt + up(sizeof(rings::Strummer));
constexpr size_t kSynthAt = kPartAt + up(sizeof(rings::Part));
constexpr size_t kReverbAt = kSynthAt + up(sizeof(rings::StringSynthPart));
constexpr size_t kTotal = kReverbAt + up(kReverbWords * sizeof(uint16_t));
static_assert(alignof(rings::Part) <= kAlign && alignof(rings::StringSynthPart) <= kAlign
                  && alignof(rings::Strummer) <= kAlign, "alignment");
const float kNoiseGateThreshold = 0.00003f; // rings/rings.cc:85

rings::Strummer &strummer(void *p) { return *static_cast<rings::Strummer *>(p); }
rings::Part &part(void *p) { return *static_cast<rings::Part *>(p); }
const rings::Part &part(const void *p) { return *static_cast<const rings::Part *>(p); }
rings::StringSynthPart &synth(void *p) { return *static_cast<rings::StringSynthPart *>(p); }
rings::ResonatorModel resonator(int32_t model) {
    return static_cast<rings::ResonatorModel>(std::clamp(model, 0, int32_t(rings::RESONATOR_MODEL_LAST) - 1));
}
} // namespace

size_t Core::storage_bytes() { return kTotal; }

Core::~Core() {
    if (synth_) synth(synth_).~StringSynthPart();
    if (part_) part(part_).~Part();
    if (strummer_) strummer(strummer_).~Strummer();
}

void Core::rebuild(uint32_t &rng, int32_t model, int32_t voices) {
    RngScope scope(rng);
    if (synth_) synth(synth_).~StringSynthPart();
    if (part_) part(part_).~Part();
    if (strummer_) strummer(strummer_).~Strummer();
    // The firmware's objects and reverb buffer are static, so zeroed: Init leaves members such as
    // Part::step_counter_ to that.
    std::memset(storage_, 0, kTotal);
    strummer_ = new (storage_ + kStrummerAt) rings::Strummer();
    part_ = new (storage_ + kPartAt) rings::Part();
    synth_ = new (storage_ + kSynthAt) rings::StringSynthPart();
    reverb_ = reinterpret_cast<uint16_t *>(storage_ + kReverbAt);
    // rings/rings.cc:136-138, then Ui::Init's polyphony and model (ui.cc:69-71).
    strummer(strummer_).Init(0.01f, rings::kSampleRate / rings::kMaxBlockSize);
    part(part_).Init(reverb_);
    synth(synth_).Init(reverb_);
    voices_ = voices;
    part(part_).set_polyphony(voices);
    synth(synth_).set_polyphony(voices);
    part(part_).set_model(resonator(model));
    std::fill_n(gated_, kBlock, 0.f);
    in_level_ = 0.f;
    chord_active_ = false;
    reinits_ = 0;
}

void Core::configure(int32_t model, int32_t voices) {
    if (voices != voices_) {
        voices_ = voices;
        part(part_).set_polyphony(voices);
        synth(synth_).set_polyphony(voices);
    }
    if (model != kChordModel) part(part_).set_model(resonator(model));
}

void Core::run(uint32_t &rng, Performance &ps, const Patch &patch, int32_t model, int32_t voices,
               const float *in, float *out, float *aux) {
    RngScope scope(rng);
    const bool chord = model == kChordModel;
    if (chord != chord_active_) {
        // The two parts share the reverb buffer: Init the one being entered (its FX engines clear
        // the buffer), then restore its polyphony (and the part's model) as Ui::Init would.
        // A polyphony change in the same block then reaches both parts through configure().
        if (chord) {
            synth(synth_).Init(reverb_);
            synth(synth_).set_polyphony(voices_);
        } else {
            part(part_).Init(reverb_);
            part(part_).set_polyphony(voices_);
        }
        chord_active_ = chord;
        ++reinits_;
    }
    configure(model, voices);
    auto &state = *reinterpret_cast<rings::PerformanceState *>(&ps);
    const auto &settings = *reinterpret_cast<const rings::Patch *>(&patch);
    if (chord) {
        // rings.cc:98-103: no noise gate, no onset detection.
        strummer(strummer_).Process(nullptr, kBlock, &state);
        synth(synth_).Process(state, settings, in, out, aux, kBlock);
    } else {
        // rings.cc:104-114: the input noise gate. On the web kFloor (-360 dB) keeps its follower and the onset
        // detector's filters out of the denormal range in silence, as patches/denormal-floor.patch does for the voices.
#ifdef __EMSCRIPTEN__
        constexpr float kFloor = 1e-18f;
#else
        constexpr float kFloor = 0.f; // the engine flushes denormals to zero here
#endif
        for (uint32_t i = 0; i < kBlock; ++i) {
            const float in_sample = in[i];
            const float error = in_sample * in_sample + kFloor - in_level_;
            in_level_ += error * (error > 0.0f ? 0.1f : 0.0001f);
            const float gain = in_level_ <= kNoiseGateThreshold ? (1.0f / kNoiseGateThreshold) * in_level_ : 1.0f;
            gated_[i] = gain * in_sample + kFloor;
        }
        strummer(strummer_).Process(gated_, kBlock, &state);
        part(part_).Process(state, settings, gated_, out, aux, kBlock);
    }
}

int32_t Core::part_model() const { return int32_t(part(part_).model()); }
int32_t Core::part_polyphony() const { return part(part_).polyphony(); }
} // namespace modal_resonator

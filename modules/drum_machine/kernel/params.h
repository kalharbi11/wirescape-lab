// SPDX-License-Identifier: GPL-3.0-only
// Drum Machine kernel: the parameter table (contract: notes/items/drum-module-contract.md).
// Plain C++17, no SDK dependency. The adapter turns this table into the ABI descriptor.
// IDs are permanent once on main: never rename, only add.
#pragma once
#include <array>
#include <cstdint>

namespace drum {

constexpr uint32_t kTracks = 8;
enum Track : uint32_t { kKick, kSnare, kClap, kClosedHat, kOpenHat, kCymbal, kModel1, kModel2 };
inline constexpr const char *kTrackIds[kTracks] = {"kick", "snare", "clap", "ch", "oh", "cym", "m1", "m2"};

// Per-track common parameters, in this order at the start of every track's block.
enum Common : uint32_t { cLevel, cPan, cDrive, cRandom, cSwing, cMute, cMix, cLfoRate, cLfoDepth, cLfoDest, kCommon };
// Sound parameters (what a voice reads at a hit).
enum Sound : uint8_t { sTune, sDecay, sAttack, sTone, sSweep, sSnappy, sModel, sNone = 0xff };
enum Mix : uint32_t { kMixAuto, kMixOn, kMixOff };
enum LfoDest : uint32_t { dLevel, dPan, dTune, dDecay, dTone, dDrive };

// Sound parameters per track, in contract order (this is also the lock-slot order after Level,
// Pan, Drive).
inline constexpr uint8_t kSoundOrder[kTracks][5] = {
    {sTune, sDecay, sAttack, sTone, sSweep},      // kick
    {sTune, sDecay, sTone, sSnappy, sNone},       // snare
    {sDecay, sTone, sNone, sNone, sNone},         // clap
    {sTune, sDecay, sTone, sNone, sNone},         // closed hat
    {sTune, sDecay, sTone, sNone, sNone},         // open hat
    {sTune, sDecay, sTone, sNone, sNone},         // cymbal
    {sModel, sTune, sDecay, sTone, sSweep},       // model 1
    {sModel, sTune, sDecay, sTone, sSweep},       // model 2
};
inline constexpr uint32_t kSoundCount[kTracks] = {5, 4, 2, 3, 3, 3, 5, 5};
inline constexpr uint32_t kTrackBase[kTracks] = {0, 15, 29, 41, 54, 67, 80, 95};
constexpr uint32_t pLevel = 110, pAccent = 111, pClockPpq = 112, pSeed = 113;
constexpr uint32_t kParamCount = 114;
static_assert(kTrackBase[7] + kCommon + kSoundCount[7] == pLevel);

constexpr uint32_t kLockSlots = 8;
inline constexpr uint32_t lock_slot_count(uint32_t t) { return 3 + kSoundCount[t]; }
// The parameter index a lock slot replaces.
inline constexpr uint32_t lock_param(uint32_t t, uint32_t slot) {
    return kTrackBase[t] + (slot < 3 ? slot : kCommon + (slot - 3));
}
// Index of a track's sound parameter, or UINT32_MAX when the track has none of that kind.
inline constexpr uint32_t sound_param(uint32_t t, uint8_t s) {
    for (uint32_t i = 0; i < kSoundCount[t]; ++i)
        if (kSoundOrder[t][i] == s) return kTrackBase[t] + kCommon + i;
    return UINT32_MAX;
}

inline constexpr const char *kMixOptions[] = {"Auto", "On", "Off"};
inline constexpr const char *kLfoRateOptions[] = {"1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars",
                                                  "8 bars", "16 bars", "1/8T", "1/4T", "1/2T"};
// LFO period in beats for each rate option.
inline constexpr double kLfoBeats[12] = {0.25, 0.5, 1, 2, 4, 8, 16, 32, 64, 1. / 3, 2. / 3, 4. / 3};
inline constexpr const char *kLfoDestOptions[] = {"Level", "Pan", "Tune", "Decay", "Tone", "Drive"};
inline constexpr const char *kModelOptions[] = {"Tom", "Conga", "Rim", "Cowbell", "Clave", "FM", "Metal"};

struct ParamSpec {
    const char *id, *name;
    float minimum, maximum, initial;
    const char *unit;
    bool log, stepped;
    const char *const *options;
    uint32_t option_count;
};

#define DM_OPT(a) a, uint32_t(sizeof(a) / sizeof(a[0]))
#define DM_COMMON(t, T, pan)                                                                   \
    {t "_level", T " Level", 0, 1, 0.75f, "", false, false, nullptr, 0},                       \
    {t "_pan", T " Pan", -1, 1, pan, "", false, false, nullptr, 0},                             \
    {t "_drive", T " Drive", 0, 1, 0, "", false, false, nullptr, 0},                            \
    {t "_random", T " Random", 0, 1, 0, "", false, false, nullptr, 0},                          \
    {t "_swing", T " Swing", 0, 1, 0, "", false, false, nullptr, 0},                            \
    {t "_mute", T " Mute", 0, 1, 0, "", false, true, nullptr, 0},                               \
    {t "_mix", T " Mix", 0, 2, 0, "", false, true, DM_OPT(kMixOptions)},                        \
    {t "_lfo_rate", T " LFO Rate", 0, 11, 4, "", false, true, DM_OPT(kLfoRateOptions)},         \
    {t "_lfo_depth", T " LFO Depth", -1, 1, 0, "", false, false, nullptr, 0},                   \
    {t "_lfo_dest", T " LFO Dest", 0, 5, 1, "", false, true, DM_OPT(kLfoDestOptions)}
#define DM_TUNE(t, T) {t "_tune", T " Tune", -24, 24, 0, "st", false, false, nullptr, 0}
#define DM_DECAY(t, T, lo, hi, d) {t "_decay", T " Decay", lo, hi, d, "s", true, false, nullptr, 0}
#define DM_TONE(t, T, d) {t "_tone", T " Tone", 0, 1, d, "", false, false, nullptr, 0}
#define DM_SWEEP(t, T) {t "_sweep", T " Sweep", 0, 1, 0.5f, "", false, false, nullptr, 0}
#define DM_MODEL(t, T, d) {t "_model", T " Model", 0, 6, d, "", false, true, DM_OPT(kModelOptions)}

inline constexpr ParamSpec kParams[kParamCount] = {
    DM_COMMON("kick", "Kick", 0.f), DM_TUNE("kick", "Kick"), DM_DECAY("kick", "Kick", 0.05f, 2.f, 0.5f),
    {"kick_attack", "Kick Attack", 0, 1, 0.4f, "", false, false, nullptr, 0},
    DM_TONE("kick", "Kick", 0.5f), DM_SWEEP("kick", "Kick"),

    DM_COMMON("snare", "Snare", 0.f), DM_TUNE("snare", "Snare"), DM_DECAY("snare", "Snare", 0.05f, 1.f, 0.25f),
    DM_TONE("snare", "Snare", 0.5f), {"snare_snappy", "Snare Snappy", 0, 1, 0.6f, "", false, false, nullptr, 0},

    DM_COMMON("clap", "Clap", 0.f), DM_DECAY("clap", "Clap", 0.05f, 2.f, 0.3f), DM_TONE("clap", "Clap", 0.5f),

    DM_COMMON("ch", "Closed Hat", -0.15f), DM_TUNE("ch", "Closed Hat"),
    DM_DECAY("ch", "Closed Hat", 0.005f, 0.5f, 0.05f), DM_TONE("ch", "Closed Hat", 0.6f),

    DM_COMMON("oh", "Open Hat", 0.15f), DM_TUNE("oh", "Open Hat"),
    DM_DECAY("oh", "Open Hat", 0.05f, 2.f, 0.4f), DM_TONE("oh", "Open Hat", 0.6f),

    DM_COMMON("cym", "Cymbal", 0.f), DM_TUNE("cym", "Cymbal"), DM_DECAY("cym", "Cymbal", 0.2f, 4.f, 1.5f),
    DM_TONE("cym", "Cymbal", 0.5f),

    DM_COMMON("m1", "Model 1", 0.f), DM_MODEL("m1", "Model 1", 0), DM_TUNE("m1", "Model 1"),
    DM_DECAY("m1", "Model 1", 0.02f, 2.f, 0.4f), DM_TONE("m1", "Model 1", 0.5f), DM_SWEEP("m1", "Model 1"),

    DM_COMMON("m2", "Model 2", 0.f), DM_MODEL("m2", "Model 2", 2), DM_TUNE("m2", "Model 2"),
    DM_DECAY("m2", "Model 2", 0.02f, 2.f, 0.08f), DM_TONE("m2", "Model 2", 0.5f), DM_SWEEP("m2", "Model 2"),

    {"level", "Level", 0, 1, 0.8f, "", false, false, nullptr, 0},
    {"accent", "Accent", 0, 1, 0.5f, "", false, false, nullptr, 0},
    {"clock_ppq", "Clock PPQ", 1, 24, 4, "", false, true, nullptr, 0},
    {"seed", "Seed", 0, 65535, 0, "", false, true, nullptr, 0},
};
#undef DM_OPT
#undef DM_COMMON
#undef DM_TUNE
#undef DM_DECAY
#undef DM_TONE
#undef DM_SWEEP
#undef DM_MODEL

}  // namespace drum

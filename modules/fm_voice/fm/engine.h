// SPDX-License-Identifier: GPL-3.0-only
// FM Voice engine: a six-operator, DX7-patch-compatible FM voice. A port of Plaits' fm/ folder
// (pichenettes/eurorack, commit f4cfa7697095a28d292bff758beb51deb49b5a86: plaits/dsp/fm/{algorithms,dx_units,
// envelope,lfo,operator,patch,voice}.h/.cc and plaits/dsp/oscillator/sine_oscillator.h), MIT, copyright 2021
// Emilie Gillet. The MIT notice is in ../LICENSE-MIT.txt; ../DESIGN.md says what changed and why.
//
// Plain C++17 with no SDK, stmlib or global state, so it lifts into Core 2 as it is. Nothing here allocates,
// locks or does I/O. Changes from upstream, all marked "Wirescape:":
//   - tuning from the real sample rate (upstream assumed the hardware's 47872 Hz codec);
//   - the patch's transpose applied to the key number (pitch, level and rate scaling), as on the DX7;
//   - DX7 Mark I pitch-dependent detune (formula from Dexed's source/msfa/dx7note.cc, Apache-2.0);
//   - player controls: per-stage envelope time scales with minimum times, a brightness offset on modulators,
//     velocity-sensitivity scale, continuous feedback offset, extra per-operator detune;
//   - "sustain"/scrub mode removed; LFO sample-and-hold draws from a per-voice generator;
//   - idle detection so a released voice stops costing CPU.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fm_voice::fm {

constexpr int kNumOperators = 6;
constexpr int kNumAlgorithms = 32;
constexpr int kMaxBlock = 32; // frames per render call

// ---------------------------------------------------------------- tables
struct SineTable {
    float v[513];
    SineTable() {
        for (int i = 0; i < 513; ++i) v[i] = float(std::sin(2.0 * 3.14159265358979323846 * double(i) / 512.0));
    }
};
// Filled once when the module loads (dynamic initialisation of a const), never on the render thread.
inline const SineTable kSineTable{};
inline const float *sine_table() { return kSineTable.v; }

constexpr float kLutCoarse[32] = {-12.000000f, 0.000000f, 12.000000f, 19.019550f, 24.000000f, 27.863137f,
    31.019550f, 33.688259f, 36.000000f, 38.039100f, 39.863137f, 41.513180f, 43.019550f, 44.405276f, 45.688259f,
    46.882687f, 48.000000f, 49.049554f, 50.039100f, 50.975130f, 51.863137f, 52.707809f, 53.513180f, 54.282743f,
    55.019550f, 55.726274f, 56.405276f, 57.058650f, 57.688259f, 58.295772f, 58.882687f, 59.450356f};
constexpr float kLutAmpModSensitivity[4] = {0.0f, 0.2588f, 0.4274f, 1.0f};
constexpr float kLutPitchModSensitivity[8] = {0.0f, 0.0781250f, 0.1562500f, 0.2578125f, 0.4296875f, 0.7187500f,
                                              1.1953125f, 2.0f};
constexpr float kLutCubeRoot[17] = {0.0f, 0.39685062976f, 0.50000000000f, 0.57235744065f, 0.62996081605f,
    0.67860466725f, 0.72112502092f, 0.75914745216f, 0.79370070937f, 0.82548197054f, 0.85498810729f, 0.88258719406f,
    0.90856038354f, 0.93312785379f, 0.95646563396f, 0.97871693135f, 1.0f};

inline float semitones_to_ratio(float s) { return std::exp2(s * (1.0f / 12.0f)); }

// ---------------------------------------------------------------- patch (DX7 voice, 128-byte packed form)
struct Patch {
    static constexpr int kPackedSize = 128;
    struct Envelope { uint8_t rate[4]; uint8_t level[4]; };
    struct KeyboardScaling { uint8_t break_point, left_depth, right_depth, left_curve, right_curve; };
    struct Operator {
        Envelope envelope;
        KeyboardScaling keyboard_scaling;
        uint8_t rate_scaling, amp_mod_sensitivity, velocity_sensitivity, level;
        uint8_t mode, coarse, fine, detune;
    } op[6]; // op[0] is operator 6, as in the SysEx data
    Envelope pitch_envelope;
    uint8_t algorithm, feedback, reset_phase;
    struct Modulations {
        uint8_t rate, delay, pitch_mod_depth, amp_mod_depth, reset_phase, waveform, pitch_mod_sensitivity;
    } modulations;
    uint8_t transpose;
    char name[11];

    // Every field is clamped: files in the wild hold out-of-range bytes.
    void unpack(const uint8_t *data) {
        const auto lim = [](int v, int hi) { return uint8_t(std::min(v, hi)); };
        for (int i = 0; i < 6; ++i) {
            Operator &o = op[i];
            const uint8_t *d = &data[i * 17];
            for (int j = 0; j < 4; ++j) {
                o.envelope.rate[j] = lim(d[j] & 0x7f, 99);
                o.envelope.level[j] = lim(d[4 + j] & 0x7f, 99);
            }
            o.keyboard_scaling.break_point = lim(d[8] & 0x7f, 99);
            o.keyboard_scaling.left_depth = lim(d[9] & 0x7f, 99);
            o.keyboard_scaling.right_depth = lim(d[10] & 0x7f, 99);
            o.keyboard_scaling.left_curve = d[11] & 0x3;
            o.keyboard_scaling.right_curve = (d[11] >> 2) & 0x3;
            o.rate_scaling = d[12] & 0x7;
            o.detune = lim((d[12] >> 3) & 0xf, 14);
            o.amp_mod_sensitivity = d[13] & 0x3;
            o.velocity_sensitivity = (d[13] >> 2) & 0x7;
            o.level = lim(d[14] & 0x7f, 99);
            o.mode = d[15] & 0x1;
            o.coarse = (d[15] >> 1) & 0x1f;
            o.fine = lim(d[16] & 0x7f, 99);
        }
        for (int j = 0; j < 4; ++j) {
            pitch_envelope.rate[j] = lim(data[102 + j] & 0x7f, 99);
            pitch_envelope.level[j] = lim(data[106 + j] & 0x7f, 99);
        }
        algorithm = data[110] & 0x1f;
        feedback = data[111] & 0x7;
        reset_phase = (data[111] >> 3) & 0x1;
        modulations.rate = lim(data[112] & 0x7f, 99);
        modulations.delay = lim(data[113] & 0x7f, 99);
        modulations.pitch_mod_depth = lim(data[114] & 0x7f, 99);
        modulations.amp_mod_depth = lim(data[115] & 0x7f, 99);
        modulations.reset_phase = data[116] & 0x1;
        modulations.waveform = lim((data[116] >> 1) & 0x7, 5);
        modulations.pitch_mod_sensitivity = (data[116] >> 4) & 0x7;
        transpose = lim(data[117] & 0x7f, 48);
        for (int i = 0; i < 10; ++i) {
            const char c = char(data[118 + i] & 0x7f);
            name[i] = c >= 32 && c < 127 ? c : ' ';
        }
        name[10] = 0;
    }
};

// ---------------------------------------------------------------- DX units
template <int order>
inline float pow2_fast(float x) {
    union { float f; int32_t w; } r;
    if (order == 1) {
        r.w = int32_t(float(1 << 23) * (127.0f + x));
        return r.f;
    }
    int32_t x_integral = static_cast<int32_t>(x);
    if (x < 0.0f) --x_integral;
    x -= static_cast<float>(x_integral);
    if (order == 2) r.f = 1.0f + x * (0.6565f + x * 0.3435f);
    else r.f = 1.0f + x * (0.6958f + x * (0.2251f + x * 0.0791f));
    r.w += static_cast<int32_t>(static_cast<uint32_t>(x_integral) << 23);
    return r.f;
}

// Operator level 0-99 to the complement of the "TL" value.
inline int operator_level(int level) {
    int tlc = level;
    if (level < 20) tlc = tlc < 15 ? (tlc * (36 - tlc)) >> 3 : 27 + tlc;
    else tlc += 28;
    return tlc;
}
// Pitch envelope level 0-99 to octaves (50 = 0).
inline float pitch_envelope_level(int level) {
    const float l = (float(level) - 50.0f) / 32.0f;
    const float tail = std::max(std::fabs(l + 0.02f) - 1.0f, 0.0f);
    return l * (1.0f + tail * tail * 5.3056f);
}
inline float operator_envelope_increment(int rate) {
    const int rate_scaled = (rate * 41) >> 6;
    const int mantissa = 4 + (rate_scaled & 3);
    const int exponent = 2 + (rate_scaled >> 2);
    return float(mantissa << exponent) / float(1 << 24);
}
inline float pitch_envelope_increment(int rate) {
    const float r = float(rate) * 0.01f;
    return (1.0f + 192.0f * r * (r * r * r * r + 0.3333f)) / (21.3f * 44100.0f);
}
constexpr float kMinLFOFrequency = 0.005865f;
inline float lfo_frequency(int rate) {
    int rate_scaled = rate == 0 ? 1 : (rate * 165) >> 6;
    rate_scaled *= rate_scaled < 160 ? 11 : (11 + ((rate_scaled - 160) >> 4));
    return float(rate_scaled) * kMinLFOFrequency;
}
inline void lfo_delay(int delay, float increments[2]) {
    if (delay == 0) {
        increments[0] = increments[1] = 100000.0f;
    } else {
        int d = 99 - delay;
        d = (16 + (d & 15)) << (1 + (d >> 4));
        increments[0] = float(d) * kMinLFOFrequency;
        increments[1] = float(std::max(0x80, d & 0xff80)) * kMinLFOFrequency;
    }
}
inline float normalize_velocity(float velocity) {
    const float x = std::clamp(velocity, 0.0f, 1.0f) * 16.0f;
    const int i = std::min(int(x), 15);
    const float cube_root = kLutCubeRoot[i] + (kLutCubeRoot[i + 1] - kLutCubeRoot[i]) * (x - float(i));
    return 16.0f * (cube_root - 0.918f);
}
inline float rate_scaling(float note, int scaling) {
    return pow2_fast<1>(float(scaling) * (note * 0.33333f - 7.0f) * 0.03125f);
}
inline float keyboard_scaling(float note, const Patch::KeyboardScaling &ks) {
    const float x = note - float(ks.break_point) - 15.0f;
    const int curve = x > 0.0f ? ks.right_curve : ks.left_curve;
    float t = std::fabs(x);
    if (curve == 1 || curve == 2) {
        t = std::min(t * 0.010467f, 1.0f);
        t = t * t * t * 96.0f;
    }
    if (curve < 2) t = -t;
    const float depth = float(x > 0.0f ? ks.right_depth : ks.left_depth);
    return t * depth * 0.02677f;
}
// Wirescape: DX7 Mark I ratio-mode detune in semitones per detune step at this note. Measured on a DX7 by
// Pascal Gauthier (Dexed, source/msfa/dx7note.cc, Apache-2.0): octaves = 0.0209 exp(-0.396 log2 f) / 7 log2 f.
inline float detune_semitones_per_step(float note) {
    const float log2_f = std::max((note - 69.0f) / 12.0f + 8.78136f, 1.0f);
    return 12.0f * 0.0209f / 7.0f * std::exp(-0.396f * log2_f) * log2_f;
}
// Frequency ratio (ratio mode) or frequency in Hz (fixed mode). Ratio-mode detune is applied per note.
inline float frequency_ratio(const Patch::Operator &op) {
    const float fine = op.mode == 0 && op.fine ? 1.0f + 0.01f * float(op.fine) : 1.0f;
    float base = op.mode == 0 ? kLutCoarse[op.coarse] : float(int(op.coarse & 3) * 100 + op.fine) * 0.39864f;
    // Wirescape: fixed mode, +0.96 cents per step above 7 only (Dexed/MSFA, Apache-2.0).
    if (op.mode != 0 && op.detune > 7) base += float(op.detune - 7) * 0.0096250f;
    return semitones_to_ratio(base) * fine;
}

// ---------------------------------------------------------------- sine with phase modulation
inline float sine_pm(uint32_t phase, float pm) {
    constexpr float max_uint32 = 4294967296.0f;
    constexpr int max_index = 32;
    constexpr float offset = float(max_index);
    constexpr float scale = max_uint32 / float(max_index * 2);
    pm = std::clamp(pm, -offset + 1e-3f, offset - 1e-3f);
    phase += static_cast<uint32_t>((pm + offset) * scale) * uint32_t(max_index * 2);
    const uint32_t integral = phase >> (32 - 9);
    const float fractional = static_cast<float>(phase << 9) / max_uint32;
    const float *lut = sine_table();
    const float a = lut[integral], b = lut[integral + 1];
    return a + (b - a) * fractional;
}

// ---------------------------------------------------------------- envelopes
// Wirescape: per-stage time scales. scale[s] multiplies stage s's increment; floor[s] (per-sample increment
// of a full 0..1 phase) caps how fast a stage may go, so "Attack" can slow even an instant attack.
struct EnvelopeShape {
    float scale[4] = {1.f, 1.f, 1.f, 1.f};
    float cap[4] = {1e9f, 1e9f, 1e9f, 1e9f};
};

template <bool reshape_ascending>
class Envelope {
public:
    static constexpr int kStages = 4;
    static constexpr float kPreviousLevel = -100.0f;
    void init(float scale) {
        scale_ = scale;
        stage_ = kStages - 1;
        phase_ = 1.0f;
        start_ = 0.0f;
        for (int i = 0; i < kStages; ++i) {
            increment_[i] = 0.001f;
            level_[i] = 1.0f / float(1 << i);
        }
        level_[kStages - 1] = 0.0f;
    }
    // size: frames this call; rate_scale: the operator's keyboard rate scaling. The cap applies after rate scaling.
    float render(bool gate, float size, float rate_scale, const EnvelopeShape &shape) {
        if (gate) {
            if (stage_ == kStages - 1) {
                start_ = value();
                stage_ = 0;
                phase_ = 0.0f;
            }
        } else if (stage_ != kStages - 1) {
            start_ = value();
            stage_ = kStages - 1;
            phase_ = 0.0f;
        }
        const float inc = std::min(increment_[stage_] * shape.scale[stage_] * rate_scale, shape.cap[stage_]);
        phase_ += inc * size;
        if (phase_ >= 1.0f) {
            if (stage_ >= kStages - 2) {
                phase_ = 1.0f;
            } else {
                phase_ = 0.0f;
                ++stage_;
            }
            start_ = kPreviousLevel;
        }
        return value();
    }
    bool finished() const { return stage_ == kStages - 1 && phase_ >= 1.0f; }
    // Jumps to the end of the release (a voice going idle), so the next note starts from the resting level.
    void finish() {
        stage_ = kStages - 1;
        phase_ = 1.0f;
        start_ = kPreviousLevel;
    }
    // Restart from the current value (a new note on a voice that still sounds).
    void retrigger() {
        start_ = value();
        stage_ = 0;
        phase_ = 0.0f;
    }

protected:
    float value() const { return value(stage_, phase_, start_); }
    float value(int stage, float phase, float start_level) const {
        float from = start_level == kPreviousLevel ? level_[(stage - 1 + kStages) % kStages] : start_level;
        float to = level_[stage];
        if (reshape_ascending && from < to) {
            from = std::max(6.7f, from);
            to = std::max(6.7f, to);
            phase *= (2.5f - phase) * 0.666667f;
        }
        return phase * (to - from) + from;
    }
    int stage_ = 3;
    float phase_ = 1.0f, start_ = 0.0f;
    float increment_[kStages] = {};
    float level_[kStages] = {};
    float scale_ = 1.0f;
};

class OperatorEnvelope : public Envelope<true> {
public:
    void set(const uint8_t rate[4], const uint8_t level[4], int global_level) {
        for (int i = 0; i < kStages; ++i) {
            int level_scaled = operator_level(level[i]);
            level_scaled = (level_scaled & ~1) + global_level - 133;
            level_[i] = 0.125f * (level_scaled < 1 ? 0.5f : float(level_scaled));
        }
        for (int i = 0; i < kStages; ++i) {
            float increment = operator_envelope_increment(rate[i]);
            float from = level_[(i - 1 + kStages) % kStages];
            float to = level_[i];
            if (from == to) {
                increment *= 0.6f; // plateaux
                if (i == 0 && !level[i]) increment *= 20.0f;
            } else if (from < to) {
                from = std::max(6.7f, from);
                to = std::max(6.7f, to);
                increment = from == to ? 1.0f : increment * 7.2f / (to - from);
            } else {
                increment *= 1.0f / (from - to);
            }
            increment_[i] = increment * scale_;
        }
    }
};

class PitchEnvelope : public Envelope<false> {
public:
    void set(const uint8_t rate[4], const uint8_t level[4]) {
        for (int i = 0; i < kStages; ++i) level_[i] = pitch_envelope_level(level[i]);
        for (int i = 0; i < kStages; ++i) {
            const float from = level_[(i - 1 + kStages) % kStages], to = level_[i];
            float increment = pitch_envelope_increment(rate[i]);
            if (from != to) increment *= 1.0f / std::fabs(from - to);
            else if (i != kStages - 1) increment = 0.2f;
            increment_[i] = increment * scale_;
        }
    }
    bool flat() const { return level_[0] == 0.f && level_[1] == 0.f && level_[2] == 0.f && level_[3] == 0.f; }
};

// ---------------------------------------------------------------- operators and algorithms
struct Operator {
    uint32_t phase = 0;
    float amplitude = 0.0f;
    void reset() { phase = 0; amplitude = 0.0f; }
};

using RenderFn = void (*)(Operator *ops, const float *f, const float *a, float *fb_state, float fb_scale,
                          const float *modulation, float *out, size_t size);

// Renders n chained operators. modulation_source: -2 external buffer, -1 none, >=0 feedback from that operator.
template <int n, int modulation_source, bool additive>
void render_operators(Operator *ops, const float *f, const float *a, float *fb_state, float fb_scale,
                      const float *modulation, float *out, size_t size) {
    float previous_0 = 0.0f, previous_1 = 0.0f;
    if (modulation_source >= 0) {
        previous_0 = fb_state[0];
        previous_1 = fb_state[1];
    }
    uint32_t frequency[n], phase[n];
    float amplitude[n], amplitude_increment[n];
    const float scale = 1.0f / float(size);
    for (int i = 0; i < n; ++i) {
        frequency[i] = static_cast<uint32_t>(std::min(f[i], 0.5f) * 4294967296.0f);
        phase[i] = ops[i].phase;
        amplitude[i] = ops[i].amplitude;
        amplitude_increment[i] = (std::min(a[i], 4.0f) - amplitude[i]) * scale;
    }
    while (size--) {
        float pm = 0.0f;
        if (modulation_source >= 0) pm = (previous_0 + previous_1) * fb_scale;
        else if (modulation_source == -2) pm = *modulation++;
        for (int i = 0; i < n; ++i) {
            phase[i] += frequency[i];
            pm = sine_pm(phase[i], pm) * amplitude[i];
            amplitude[i] += amplitude_increment[i];
            if (i == modulation_source) {
                previous_1 = previous_0;
                previous_0 = pm;
            }
        }
        if (additive) *out++ += pm;
        else *out++ = pm;
    }
    for (int i = 0; i < n; ++i) {
        ops[i].phase = phase[i];
        ops[i].amplitude = amplitude[i];
    }
    if (modulation_source >= 0) {
        fb_state[0] = previous_0;
        fb_state[1] = previous_1;
    }
}

// The 32 DX7 algorithms as opcodes, one per operator from op 6 down to op 1 (upstream algorithms.cc).
namespace op {
constexpr uint8_t kDestMask = 0x03, kSourceMask = 0x30, kSourceFeedback = 0x30, kAdditive = 0x04,
                  kFeedbackSource = 0x40;
constexpr uint8_t MOD(int n) { return uint8_t(n << 4); }
constexpr uint8_t ADD(int n) { return uint8_t(n | kAdditive); }
constexpr uint8_t OUT(int n) { return uint8_t(n); }
constexpr uint8_t FB_SRC = kFeedbackSource, FB_DST = 0x30, FB = 0x70, NO_MOD = 0, OUTPUT = ADD(0);
} // namespace op

inline constexpr uint8_t kOpcodes[kNumAlgorithms][kNumOperators] = {
    {op::FB | op::OUT(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::OUTPUT, op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::NO_MOD | op::OUT(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::OUTPUT, op::FB | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::FB | op::OUT(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::OUTPUT, op::NO_MOD | op::OUT(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::FB_DST | op::NO_MOD | op::OUT(1), op::MOD(1) | op::OUT(1), op::FB_SRC | op::MOD(1) | op::OUTPUT, op::NO_MOD | op::OUT(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::FB | op::OUT(1), op::MOD(1) | op::OUTPUT, op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0), op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::FB_DST | op::NO_MOD | op::OUT(1), op::FB_SRC | op::MOD(1) | op::OUTPUT, op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0), op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::FB | op::OUT(1), op::MOD(1) | op::OUT(1), op::NO_MOD | op::ADD(1), op::MOD(1) | op::OUTPUT, op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::NO_MOD | op::OUT(1), op::MOD(1) | op::OUT(1), op::FB | op::ADD(1), op::MOD(1) | op::OUTPUT, op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::NO_MOD | op::OUT(1), op::MOD(1) | op::OUT(1), op::NO_MOD | op::ADD(1), op::MOD(1) | op::OUTPUT, op::FB | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::NO_MOD | op::OUT(1), op::NO_MOD | op::ADD(1), op::MOD(1) | op::OUTPUT, op::FB | op::OUT(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::FB | op::OUT(1), op::NO_MOD | op::ADD(1), op::MOD(1) | op::OUTPUT, op::NO_MOD | op::OUT(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::NO_MOD | op::OUT(1), op::NO_MOD | op::ADD(1), op::NO_MOD | op::ADD(1), op::MOD(1) | op::OUTPUT, op::FB | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::FB | op::OUT(1), op::NO_MOD | op::ADD(1), op::NO_MOD | op::ADD(1), op::MOD(1) | op::OUTPUT, op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::FB | op::OUT(1), op::NO_MOD | op::ADD(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::OUTPUT, op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::NO_MOD | op::OUT(1), op::NO_MOD | op::ADD(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::OUTPUT, op::FB | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::FB | op::OUT(1), op::MOD(1) | op::OUT(1), op::NO_MOD | op::OUT(2), op::MOD(2) | op::ADD(1), op::NO_MOD | op::ADD(1), op::MOD(1) | op::OUTPUT},
    {op::NO_MOD | op::OUT(1), op::MOD(1) | op::OUT(1), op::NO_MOD | op::OUT(2), op::MOD(2) | op::ADD(1), op::FB | op::ADD(1), op::MOD(1) | op::OUTPUT},
    {op::NO_MOD | op::OUT(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::OUT(1), op::FB | op::ADD(1), op::NO_MOD | op::ADD(1), op::MOD(1) | op::OUTPUT},
    {op::FB | op::OUT(1), op::MOD(1) | op::OUTPUT, op::MOD(1) | op::ADD(0), op::NO_MOD | op::OUT(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::NO_MOD | op::OUT(1), op::NO_MOD | op::ADD(1), op::MOD(1) | op::OUTPUT, op::FB | op::OUT(1), op::MOD(1) | op::ADD(0), op::MOD(1) | op::ADD(0)},
    {op::NO_MOD | op::OUT(1), op::MOD(1) | op::OUTPUT, op::MOD(1) | op::ADD(0), op::FB | op::OUT(1), op::MOD(1) | op::ADD(0), op::MOD(1) | op::ADD(0)},
    {op::FB | op::OUT(1), op::MOD(1) | op::OUTPUT, op::MOD(1) | op::ADD(0), op::MOD(1) | op::ADD(0), op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::FB | op::OUT(1), op::MOD(1) | op::OUTPUT, op::MOD(1) | op::ADD(0), op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0), op::NO_MOD | op::ADD(0)},
    {op::FB | op::OUT(1), op::MOD(1) | op::OUTPUT, op::MOD(1) | op::ADD(0), op::MOD(1) | op::ADD(0), op::NO_MOD | op::ADD(0), op::NO_MOD | op::ADD(0)},
    {op::FB | op::OUT(1), op::MOD(1) | op::OUTPUT, op::MOD(1) | op::ADD(0), op::NO_MOD | op::ADD(0), op::NO_MOD | op::ADD(0), op::NO_MOD | op::ADD(0)},
    {op::FB | op::OUT(1), op::NO_MOD | op::ADD(1), op::MOD(1) | op::OUTPUT, op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0), op::NO_MOD | op::ADD(0)},
    {op::NO_MOD | op::OUT(1), op::NO_MOD | op::ADD(1), op::MOD(1) | op::OUTPUT, op::FB | op::OUT(1), op::MOD(1) | op::ADD(0), op::NO_MOD | op::ADD(0)},
    {op::NO_MOD | op::OUTPUT, op::FB | op::OUT(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::ADD(0), op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0)},
    {op::FB | op::OUT(1), op::MOD(1) | op::OUTPUT, op::NO_MOD | op::OUT(1), op::MOD(1) | op::ADD(0), op::NO_MOD | op::ADD(0), op::NO_MOD | op::ADD(0)},
    {op::NO_MOD | op::OUTPUT, op::FB | op::OUT(1), op::MOD(1) | op::OUT(1), op::MOD(1) | op::ADD(0), op::NO_MOD | op::ADD(0), op::NO_MOD | op::ADD(0)},
    {op::FB | op::OUT(1), op::MOD(1) | op::OUTPUT, op::NO_MOD | op::ADD(0), op::NO_MOD | op::ADD(0), op::NO_MOD | op::ADD(0), op::NO_MOD | op::ADD(0)},
    {op::FB | op::OUTPUT, op::NO_MOD | op::ADD(0), op::NO_MOD | op::ADD(0), op::NO_MOD | op::ADD(0), op::NO_MOD | op::ADD(0), op::NO_MOD | op::ADD(0)}};

// The algorithms compiled into render calls: built once by init(), read-only afterwards, shared by all voices.
class Algorithms {
public:
    struct RenderCall { RenderFn render_fn = nullptr; int n = 1; int input_index = 0; int output_index = 0; };
    void init() {
        for (int i = 0; i < kNumAlgorithms; ++i) compile(i);
    }
    const RenderCall &render_call(int algorithm, int o) const { return calls_[algorithm][o]; }
    // True when the operator feeds another operator rather than the output.
    static bool is_modulator(int algorithm, int o) { return (kOpcodes[algorithm][o] & op::kDestMask) != 0; }

private:
    struct Spec { int n, source; bool additive; RenderFn fn; };
    static RenderFn renderer(int n, int source, bool additive) {
        static constexpr Spec specs[] = {
            {1, -2, false, &render_operators<1, -2, false>}, {1, -2, true, &render_operators<1, -2, true>},
            {1, -1, false, &render_operators<1, -1, false>}, {1, -1, true, &render_operators<1, -1, true>},
            {1, 0, false, &render_operators<1, 0, false>},   {1, 0, true, &render_operators<1, 0, true>},
            {3, 2, true, &render_operators<3, 2, true>},     {2, 1, true, &render_operators<2, 1, true>}};
        for (const Spec &s : specs)
            if (s.n == n && s.source == source && s.additive == additive) return s.fn;
        return nullptr;
    }
    void compile(int algorithm) {
        const uint8_t *opcodes = kOpcodes[algorithm];
        for (int i = 0; i < kNumOperators;) {
            const uint8_t opcode = opcodes[i];
            int n = 1;
            while (i + n < kNumOperators) {
                const uint8_t from = opcodes[i + n - 1];
                const uint8_t to = (opcodes[i + n] & op::kSourceMask) >> 4;
                const bool has_additive = from & op::kAdditive;
                const bool broken = (from & op::kDestMask) != to;
                if (has_additive || broken) {
                    if (to == (opcode & op::kDestMask)) n = 1;
                    break;
                }
                ++n;
            }
            for (int attempt = 0; attempt < 2; ++attempt) {
                const uint8_t out_opcode = opcodes[i + n - 1];
                const bool additive = out_opcode & op::kAdditive;
                int source = -3;
                if (!(opcode & op::kSourceMask)) source = -1;
                else if ((opcode & op::kSourceMask) != op::kSourceFeedback) source = -2;
                else
                    for (int j = 0; j < n; ++j)
                        if (opcodes[i + j] & op::kFeedbackSource) source = j;
                if (RenderFn fn = renderer(n, source, additive)) {
                    RenderCall &call = calls_[algorithm][i];
                    call.render_fn = fn;
                    call.n = n;
                    call.input_index = (opcode & op::kSourceMask) >> 4;
                    call.output_index = out_opcode & op::kDestMask;
                    break;
                }
                n = 1;
            }
            i += n;
        }
    }
    RenderCall calls_[kNumAlgorithms][kNumOperators] = {};
};

// ---------------------------------------------------------------- LFO
class Lfo {
public:
    enum Waveform { TRIANGLE, RAMP_DOWN, RAMP_UP, SQUARE, SINE, S_AND_H };
    void init(float sample_rate, uint32_t seed) {
        phase_ = 0.0f;
        frequency_ = 0.1f;
        delay_phase_ = 0.0f;
        delay_increment_[0] = delay_increment_[1] = 0.1f;
        random_value_ = value_ = 0.0f;
        one_hz_ = 1.0f / sample_rate;
        amp_mod_depth_ = pitch_mod_depth_ = 0.0f;
        waveform_ = TRIANGLE;
        reset_phase_ = false;
        rng_ = seed ? seed : 1u;
    }
    void set(const Patch::Modulations &m) {
        frequency_ = lfo_frequency(m.rate) * one_hz_;
        lfo_delay(m.delay, delay_increment_);
        delay_increment_[0] *= one_hz_;
        delay_increment_[1] *= one_hz_;
        waveform_ = Waveform(m.waveform);
        reset_phase_ = m.reset_phase != 0;
        amp_mod_depth_ = float(m.amp_mod_depth) * 0.01f;
        pitch_mod_depth_ = float(m.pitch_mod_depth) * 0.01f * kLutPitchModSensitivity[m.pitch_mod_sensitivity];
    }
    void reset() {
        if (reset_phase_) phase_ = 0.0f;
        delay_phase_ = 0.0f;
    }
    void step(float scale) {
        phase_ += scale * frequency_;
        if (phase_ >= 1.0f) {
            phase_ -= 1.0f;
            rng_ = rng_ * 1664525u + 1013904223u;
            random_value_ = float(rng_ >> 8) * (1.0f / 16777216.0f);
        }
        value_ = value();
        delay_phase_ += scale * delay_increment_[(delay_phase_ < 0.5f) ? 0 : 1];
        if (delay_phase_ >= 1.0f) delay_phase_ = 1.0f;
    }
    float value() const {
        switch (waveform_) {
        case TRIANGLE: return 2.0f * (phase_ < 0.5f ? 0.5f - phase_ : phase_ - 0.5f);
        case RAMP_DOWN: return 1.0f - phase_;
        case RAMP_UP: return phase_;
        case SQUARE: return phase_ < 0.5f ? 0.0f : 1.0f;
        case SINE: return 0.5f + 0.5f * std::sin(6.2831853f * (phase_ + 0.5f));
        case S_AND_H: return random_value_;
        }
        return 0.0f;
    }
    float delay_ramp() const { return delay_phase_ < 0.5f ? 0.0f : (delay_phase_ - 0.5f) * 2.0f; }
    float pitch_mod() const { return (value_ - 0.5f) * delay_ramp() * pitch_mod_depth_; }
    float amp_mod() const { return (1.0f - value_) * delay_ramp() * amp_mod_depth_; }

private:
    float phase_ = 0, frequency_ = 0, delay_phase_ = 0, delay_increment_[2] = {}, value_ = 0, random_value_ = 0;
    float one_hz_ = 0, amp_mod_depth_ = 0, pitch_mod_depth_ = 0;
    Waveform waveform_ = TRIANGLE;
    bool reset_phase_ = false;
    uint32_t rng_ = 1;
};

// ---------------------------------------------------------------- voice
class Voice {
public:
    // Player controls, all neutral at their defaults. Times are applied as scales on top of the patch.
    struct Parameters {
        bool gate = false;
        float note = 60.0f;         // MIDI note, before the patch's transpose
        float velocity = 0.8f;      // 0..1, sampled at note-on
        float brightness = 0.0f;    // modulator level offset, in DX level units x8 (8 = 6 dB)
        float velocity_scale = 1.0f;
        float feedback = 0.0f;      // offset in feedback steps
        float pitch_mod = 0.0f;     // octaves (LFO, vibrato)
        float amp_mod = 0.0f;       // 0..1
        float detune_cents = 0.0f;  // extra spread across operators
        EnvelopeShape shape;
    };

    void init(const Algorithms *algorithms, float sample_rate) {
        algorithms_ = algorithms;
        sample_rate_ = sample_rate;
        one_hz_ = 1.0f / sample_rate;
        a0_ = 55.0f / sample_rate;
        const float envelope_scale = 44100.0f * one_hz_;
        for (int i = 0; i < kNumOperators; ++i) {
            operator_[i].reset();
            operator_envelope_[i].init(envelope_scale);
        }
        pitch_envelope_.init(envelope_scale);
        feedback_state_[0] = feedback_state_[1] = 0.0f;
        patch_ = nullptr;
        gate_ = false;
        note_ = 48.0f;
        normalized_velocity_ = 10.0f;
        detune_per_step_ = detune_semitones_per_step(note_);
        for (int i = 0; i < kNumOperators; ++i) detune_[i] = 0.0f;
        idle_ = true;
    }

    // Takes effect at once (call it at note-on): envelope constants and frequency ratios.
    void set_patch(const Patch *patch) {
        if (patch == patch_ || !patch) return;
        patch_ = patch;
        pitch_envelope_.set(patch_->pitch_envelope.rate, patch_->pitch_envelope.level);
        for (int i = 0; i < kNumOperators; ++i) {
            const Patch::Operator &o = patch_->op[i];
            const int level = operator_level(o.level);
            operator_envelope_[i].set(o.envelope.rate, o.envelope.level, level);
            level_headroom_[i] = float(127 - level);
            const float sign = o.mode == 0 ? 1.0f : -1.0f;
            ratios_[i] = sign * frequency_ratio(o);
            detune_[i] = o.mode == 0 ? float(o.detune) - 7.0f : 0.0f;
        }
    }
    const Patch *patch() const { return patch_; }
    bool idle() const { return idle_; }
    bool gate() const { return gate_; }

    // Adds this voice into out[0..size). temp needs 2 * size floats.
    void render(const Parameters &p, float *out, float *temp, size_t size) {
        if (!patch_) return;
        const bool note_on = p.gate && !gate_;
        if (idle_ && !note_on) return;
        idle_ = false;
        const float envelope_rate = float(size);
        const EnvelopeShape flat_shape{};
        const float pitch_mod = pitch_envelope_.render(p.gate, envelope_rate, 1.0f, flat_shape) + p.pitch_mod;
        // Wirescape: the patch's transpose (24 = none) moves the key number, as on the DX7.
        const float note = p.note + float(patch_->transpose) - 24.0f;
        const float f0 = a0_ * 0.25f * semitones_to_ratio(note - 9.0f + pitch_mod * 12.0f);
        gate_ = p.gate;
        if (note_on) {
            normalized_velocity_ = normalize_velocity(p.velocity);
            note_ = note;
            detune_per_step_ = detune_semitones_per_step(note_);
            if (patch_->reset_phase)
                for (auto &o : operator_) o.phase = 0;
        }
        float f[kNumOperators], a[kNumOperators];
        bool audible = !gate_ ? false : true;
        for (int i = 0; i < kNumOperators; ++i) {
            const Patch::Operator &o = patch_->op[i];
            f[i] = ratios_[i] * (ratios_[i] < 0.0f ? -one_hz_ : f0);
            const float spread = kSpread[i] * p.detune_cents * (o.mode == 0 ? 0.01f : 0.0f);
            if (detune_[i] != 0.0f || spread != 0.0f)
                f[i] *= semitones_to_ratio(detune_[i] * detune_per_step_ + spread);
            const float rs = rate_scaling(note_, o.rate_scaling);
            float level = operator_envelope_[i].render(p.gate, envelope_rate, rs, p.shape);
            const float kb = keyboard_scaling(note_, o.keyboard_scaling);
            const float vel = normalized_velocity_ * float(o.velocity_sensitivity) * p.velocity_scale;
            const bool modulator = Algorithms::is_modulator(patch_->algorithm, i);
            const float bright = modulator ? p.brightness : 0.0f;
            level += 0.125f * std::min(kb + vel + bright, level_headroom_[i]);
            const float sensitivity = kLutAmpModSensitivity[o.amp_mod_sensitivity];
            const float log_level_mod = sensitivity * p.amp_mod - 1.0f;
            const float level_mod = 1.0f - pow2_fast<2>(6.4f * log_level_mod);
            a[i] = pow2_fast<2>(-14.0f + level * level_mod);
            if (!modulator && (!operator_envelope_[i].finished() || a[i] > 2e-4f || operator_[i].amplitude > 2e-4f))
                audible = true;
        }
        const float feedback = std::clamp(float(patch_->feedback) + p.feedback, 0.0f, 7.0f);
        const float fb_scale = feedback > 0.0f ? std::exp2(feedback) / 512.0f : 0.0f;
        float *buffers[4] = {out, temp, temp + size, temp + size};
        for (int i = 0; i < kNumOperators;) {
            const Algorithms::RenderCall &call = algorithms_->render_call(patch_->algorithm, i);
            (*call.render_fn)(&operator_[i], &f[i], &a[i], feedback_state_, fb_scale, buffers[call.input_index],
                              buffers[call.output_index], size);
            i += call.n;
        }
        if (!audible) {
            idle_ = true;
            for (auto &o : operator_) o.amplitude = 0.0f;
            for (auto &e : operator_envelope_) e.finish();
            pitch_envelope_.finish();
            feedback_state_[0] = feedback_state_[1] = 0.0f;
        }
    }

private:
    // Wirescape: how the Detune control spreads the operators (cents per unit), alternating sides.
    static constexpr float kSpread[kNumOperators] = {0.55f, -0.8f, 0.35f, -0.45f, 1.0f, -0.65f};

    const Algorithms *algorithms_ = nullptr;
    float sample_rate_ = 48000.0f, one_hz_ = 0.0f, a0_ = 0.0f;
    bool gate_ = false, idle_ = true;
    Operator operator_[kNumOperators] = {};
    OperatorEnvelope operator_envelope_[kNumOperators] = {};
    PitchEnvelope pitch_envelope_ = {};
    float normalized_velocity_ = 10.0f, note_ = 48.0f;
    float ratios_[kNumOperators] = {}, detune_[kNumOperators] = {}, detune_per_step_ = 0.0f;
    float level_headroom_[kNumOperators] = {};
    float feedback_state_[2] = {};
    const Patch *patch_ = nullptr;
};

} // namespace fm_voice::fm

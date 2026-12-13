// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "core.h"
#include "resampler.h"
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace modal_voice {
// Parameter slots: the descriptor order. Append only (COMMON.md rule 2).
enum Param : uint32_t {
    MODEL, ENVELOPE, BOW, BOW_TIMBRE, BLOW, FLOW, BLOW_TIMBRE, STRIKE, MALLET, STRIKE_TIMBRE,
    GEOMETRY, BRIGHTNESS, DAMPING, POSITION, SPACE, STRENGTH, COARSE, FINE,
    VIBRATO_DEPTH, VIBRATO_RATE, VIBRATO_DELAY, BOW_PRESSURE, COUNT
};
enum Input : uint32_t { IN_PITCH, IN_GATE, IN_STRENGTH, IN_BLOW, IN_STRIKE };
constexpr uint32_t kVoices = 8;
constexpr uint32_t kFlags = WS2_MODULATABLE | WS2_AUTOMATABLE | WS2_PER_VOICE;
constexpr double kCoreRate = 32000.;
constexpr float kGateHigh = .5f;

// One register per voice, mixed from ws2_config.seed as Macro Oscillator does.
inline uint32_t voice_seed(uint64_t seed, uint32_t c) {
    return static_cast<uint32_t>(seed ^ (seed >> 32) ^ (uint64_t(c + 1) * 0x9e3779b9u));
}
// The MIDI note one voice plays: 0 V on the pitch input is middle C, as Macro Oscillator.
// The clamp only keeps the float-to-int conversion in Part::Process defined; its own clamp to
// the table range is reached first for any value inside this one.
inline float voice_note(float coarse, float fine, float volts) {
    const float note = 60.f + coarse + fine + 12.f * volts;
    return note == note ? std::clamp(note, -64.f, 224.f) : 60.f;
}

// bow_pressure 0..1 -> the bow table slope 2..12, exponential, with exactly upstream's 6 at 0.5.
inline float bow_slope(float pressure) {
    if (!(pressure == pressure)) pressure = .5f;
    pressure = std::clamp(pressure, 0.f, 1.f);
    if (pressure == .5f) return 6.f;
    return 2.f + 8.f * (std::pow(2.25f, pressure) - 1.f);
}

// Adapter-only vibrato (Stage 2): an offset in semitones added to one voice's note once per core
// block. After each gate rise it waits `delay` seconds, then fades in over 0.2 s. Each voice has a
// small fixed rate offset (+-3%) and a random start phase per gate rise, both drawn from its own
// drift register, so the upstream random stream is untouched. Depth 0 leaves the note alone.
struct Vibrato {
    static constexpr double kStep = 16. / 32000.; // one core block, in seconds
    static constexpr double kFade = .2;
    uint32_t drift = 1;
    float rate_scale = 1.f;
    double phase = 0., since_rise = 1e9;
    bool gate = false;
    uint32_t next() {
        drift ^= drift << 13;
        drift ^= drift >> 17;
        drift ^= drift << 5;
        return drift;
    }
    float unit() { return float(next() >> 8) * (1.f / 16777216.f); }
    void reset(uint32_t voice_register) {
        drift = (voice_register ^ 0x6a09e667u) | 1u;
        rate_scale = 1.f + .06f * (unit() - .5f);
        phase = 0.;
        since_rise = 1e9;
        gate = false;
    }
    // Advances one core block; returns the note offset in semitones.
    float step(bool gate_now, float depth_cents, float rate_hz, float delay_s) {
        if (gate_now && !gate) {
            since_rise = 0.;
            phase = unit();
        }
        gate = gate_now;
        const double t = since_rise;
        const double rate = double(std::clamp(rate_hz == rate_hz ? rate_hz : 5.5f, 3.f, 8.f)) * rate_scale;
        const double now = phase;
        phase += rate * kStep;
        phase -= std::floor(phase);
        since_rise += kStep;
        if (!(depth_cents > 0.f)) return 0.f;
        const double delay = std::clamp(delay_s == delay_s ? double(delay_s) : .25, 0., 1.);
        const double fade = std::clamp((t - delay) / kFade, 0., 1.);
        if (fade <= 0.) return 0.f;
        const double cents = std::min(double(depth_cents), 50.);
        return float(cents * .01 * fade * std::sin(6.283185307179586 * now));
    }
};

struct ModalVoice {
    static constexpr ws::Info info{"ports.modal_voice", "Modal Voice", 1};
    static constexpr std::array inputs{ws::port("pitch", "Pitch", WS2_PITCH),
                                       ws::port("gate", "Gate", WS2_GATE),
                                       ws::port("strength", "Strength", WS2_CV_UNI),
                                       ws::port("blow", "Blow In", WS2_AUDIO, WS2_SUM),
                                       ws::port("strike", "Strike In", WS2_AUDIO, WS2_SUM)};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0, "stereo")};
    static constexpr std::array params{
        ws::param("model", "Model", 0, 2, 0, "", WS2_STEPPED | kFlags, WS2_LINEAR, MODEL, 4, 1),
        ws::param("envelope", "Envelope", 0, 1, 1, "", kFlags, WS2_LINEAR, ENVELOPE),
        ws::param("bow", "Bow", 0, 1, 0, "", kFlags, WS2_LINEAR, BOW),
        ws::param("bow_timbre", "Bow timbre", 0, 1, .5f, "", kFlags, WS2_LINEAR, BOW_TIMBRE),
        ws::param("blow", "Blow", 0, 1, 0, "", kFlags, WS2_LINEAR, BLOW),
        ws::param("flow", "Flow", 0, 1, .5f, "", kFlags, WS2_LINEAR, FLOW),
        ws::param("blow_timbre", "Blow timbre", 0, 1, .5f, "", kFlags, WS2_LINEAR, BLOW_TIMBRE),
        ws::param("strike", "Strike", 0, 1, .8f, "", kFlags, WS2_LINEAR, STRIKE),
        ws::param("mallet", "Mallet", 0, 1, .5f, "", kFlags, WS2_LINEAR, MALLET),
        ws::param("strike_timbre", "Strike timbre", 0, 1, .5f, "", kFlags, WS2_LINEAR, STRIKE_TIMBRE),
        ws::param("geometry", "Geometry", 0, 1, .2f, "", kFlags, WS2_LINEAR, GEOMETRY),
        ws::param("brightness", "Brightness", 0, 1, .5f, "", kFlags, WS2_LINEAR, BRIGHTNESS),
        ws::param("damping", "Damping", 0, 1, .25f, "", kFlags, WS2_LINEAR, DAMPING),
        ws::param("position", "Position", 0, 1, .3f, "", kFlags, WS2_LINEAR, POSITION),
        ws::param("space", "Space", 0, 1, .5f, "", kFlags, WS2_LINEAR, SPACE),
        ws::param("strength", "Strength", 0, 1, .5f, "", kFlags, WS2_LINEAR, STRENGTH),
        ws::param("coarse", "Coarse", -48, 48, 0, "st", kFlags, WS2_LINEAR, COARSE),
        ws::param("fine", "Fine", -1, 1, 0, "st", kFlags, WS2_LINEAR, FINE),
        ws::param("vibrato_depth", "Vibrato depth", 0, 50, 0, "cents", kFlags, WS2_LINEAR, VIBRATO_DEPTH),
        ws::param("vibrato_rate", "Vibrato rate", 3, 8, 5.5f, "Hz", kFlags, WS2_LINEAR, VIBRATO_RATE),
        ws::param("vibrato_delay", "Vibrato delay", 0, 1, .25f, "s", kFlags, WS2_LINEAR, VIBRATO_DELAY),
        ws::param("bow_pressure", "Bow pressure", 0, 1, .5f, "", kFlags, WS2_LINEAR, BOW_PRESSURE)};

    struct Voice {
        Core core;
        uint32_t rng = 1;
        Controls controls{};
        float vibrato_depth = 0.f, vibrato_rate = 5.5f, vibrato_delay = .25f;
        Vibrato vibrato{};
        // The previous core block's output, drained one frame per core frame.
        float out_l[kBlock]{}, out_r[kBlock]{};
        RateConverter::State up_state{};
        bool active = false;
    };
    std::array<Voice, kVoices> voices{};
    uint32_t capacity = 0;
    uint64_t seed = 1;
    // Core clock shared by every voice: blow/strike (mono, fed to all voices) fill one FIFO.
    float in_blow[kBlock]{}, in_strike[kBlock]{};
    uint32_t fill = 0;
    RateConverter::Frame tick_out[kVoices]{};
    // Host <-> 32 kHz conversion; disabled (bypass) when the host runs at 32 kHz. One input
    // converter carries blow (l) and strike (r); each voice has its own output ring.
    RateConverter down{}, up{};
    RateConverter::State down_state{};
    uint64_t host_frames = 0, core_frames = 0;
    double host_rate = kCoreRate;

    static bool bypass(double rate) { return rate == kCoreRate; }
    static uint32_t voice_count(uint32_t max_channels) { return std::clamp(max_channels, 1u, kVoices); }
    static ws2_memory memory_requirements(const ws2_config &c) {
        ws2_memory m{};
        m.struct_size = sizeof(m);
        m.alignment = 32;
        const size_t n = voice_count(c.max_channels);
        m.large_bytes = n * (voice_bytes() + 32);
        if (!bypass(c.sample_rate)) {
            m.large_bytes += RateConverter::table_bytes(c.sample_rate, kCoreRate)
                + RateConverter::table_bytes(kCoreRate, c.sample_rate)
                + RateConverter::ring_bytes(c.sample_rate, kCoreRate)
                + n * (RateConverter::ring_bytes(kCoreRate, c.sample_rate) + 32) + 3 * 32;
        }
        return m;
    }
    bool prepare(const ws::Setup &setup) {
        const double rate = setup.sample_rate();
        if (!std::isfinite(rate) || rate < 8000. || rate > 192000.) return false;
        // A re-prepare must not keep memory owned by a previous host arena.
        down = RateConverter{};
        up = RateConverter{};
        down_state = RateConverter::State{};
        for (auto &v : voices) {
            v.up_state = RateConverter::State{};
            v.core.attach(nullptr);
        }
        host_rate = rate;
        seed = setup.config.seed;
        capacity = voice_count(setup.max_channels());
        for (uint32_t c = 0; c < capacity; ++c) {
            void *storage = setup.alloc(voice_bytes(), 32, WS2_LARGE);
            if (!storage) return false;
            voices[c].core.attach(storage);
        }
        if (!bypass(rate)) {
            auto *down_table = static_cast<float *>(setup.alloc(RateConverter::table_bytes(rate, kCoreRate), 32, WS2_LARGE));
            auto *up_table = static_cast<float *>(setup.alloc(RateConverter::table_bytes(kCoreRate, rate), 32, WS2_LARGE));
            down_state.history = static_cast<RateConverter::Frame *>(
                setup.alloc(RateConverter::ring_bytes(rate, kCoreRate), 32, WS2_LARGE));
            if (!down_table || !up_table || !down_state.history) return false;
            for (uint32_t c = 0; c < capacity; ++c) {
                voices[c].up_state.history = static_cast<RateConverter::Frame *>(
                    setup.alloc(RateConverter::ring_bytes(kCoreRate, rate), 32, WS2_LARGE));
                if (!voices[c].up_state.history) return false;
            }
            down.prepare(down_table, rate, kCoreRate);
            up.prepare(up_table, kCoreRate, rate);
        }
        return true;
    }
    void reset() {
        if (!capacity || !voices[0].core.attached()) return; // not prepared
        for (uint32_t c = 0; c < capacity; ++c) {
            auto &v = voices[c];
            v.rng = voice_seed(seed, c);
            v.core.rebuild(v.rng);
            v.controls = Controls{};
            v.vibrato.reset(voice_seed(seed, c));
            std::fill_n(v.out_l, kBlock, 0.f);
            std::fill_n(v.out_r, kBlock, 0.f);
            up.reset(v.up_state);
            v.active = false;
        }
        std::fill_n(in_blow, kBlock, 0.f);
        std::fill_n(in_strike, kBlock, 0.f);
        std::fill_n(tick_out, kVoices, RateConverter::Frame{});
        fill = 0;
        down.reset(down_state);
        host_frames = core_frames = 0;
    }
    // Gate to output: the 16-frame FIFO plus the output converter, in host frames. The blow and
    // strike inputs add the input converter's delay (DESIGN.md).
    uint32_t latency_frames() const {
        if (!up.enabled()) return kBlock;
        return static_cast<uint32_t>(std::lround((up.delay_input() + kBlock) * host_rate / kCoreRate));
    }
    void capture(ws::Block &b, uint32_t c, uint32_t i) {
        auto p = [&](uint32_t slot) { return b.param(slot).value(c, i); };
        Controls &k = voices[c].controls;
        const float model = p(MODEL);
        k.model = model == model ? static_cast<int32_t>(std::lround(std::clamp(model, 0.f, 2.f))) : 0;
        k.envelope = p(ENVELOPE);
        k.bow = p(BOW);
        k.bow_timbre = p(BOW_TIMBRE);
        k.blow = p(BLOW);
        k.flow = p(FLOW);
        k.blow_timbre = p(BLOW_TIMBRE);
        k.strike = p(STRIKE);
        k.mallet = p(MALLET);
        k.strike_timbre = p(STRIKE_TIMBRE);
        k.geometry = p(GEOMETRY);
        k.brightness = p(BRIGHTNESS);
        k.damping = p(DAMPING);
        k.position = p(POSITION);
        k.space = p(SPACE);
        k.strength = p(STRENGTH) + b.in(IN_STRENGTH).value(c, i);
        k.note = voice_note(p(COARSE), p(FINE), b.in(IN_PITCH).value(c, i));
        k.gate = b.in(IN_GATE).value(c, i) >= kGateHigh;
        k.bow_slope = bow_slope(p(BOW_PRESSURE));
        voices[c].vibrato_depth = p(VIBRATO_DEPTH);
        voices[c].vibrato_rate = p(VIBRATO_RATE);
        voices[c].vibrato_delay = p(VIBRATO_DELAY);
    }
    // One 32 kHz frame for every active voice; runs the cores when the FIFO fills.
    void core_tick(ws::Block &b, uint32_t i, RateConverter::Frame x) {
        if (fill == 0)
            for (uint32_t c = 0; c < capacity; ++c)
                if (voices[c].active) capture(b, c, i);
        in_blow[fill] = x.l;
        in_strike[fill] = x.r;
        for (uint32_t c = 0; c < capacity; ++c) tick_out[c] = {voices[c].out_l[fill], voices[c].out_r[fill]};
        if (++fill == kBlock) {
            for (uint32_t c = 0; c < capacity; ++c) {
                auto &v = voices[c];
                if (!v.active) continue;
                const float offset = v.vibrato.step(v.controls.gate, v.vibrato_depth, v.vibrato_rate, v.vibrato_delay);
                if (offset == 0.f) {
                    v.core.run(v.rng, v.controls, in_blow, in_strike, v.out_l, v.out_r);
                } else {
                    Controls k = v.controls;
                    k.note += offset;
                    v.core.run(v.rng, k, in_blow, in_strike, v.out_l, v.out_r);
                }
            }
            fill = 0;
        }
    }
    void process(ws::Block &b) {
        const uint32_t n = std::max(b.channels(), 1u);
        auto left = b.out(0), right = b.out(1);
        left.set_channels(n);
        right.set_channels(n);
        left.mark_constant(false);
        right.mark_constant(false);
        for (uint32_t c = capacity; c < n; ++c) {
            std::fill_n(left.ch(c), b.frames(), 0.f);
            std::fill_n(right.ch(c), b.frames(), 0.f);
        }
        for (uint32_t c = 0; c < capacity; ++c) {
            auto &v = voices[c];
            const bool active = c < n;
            if (active && !v.active) {
                // A voice that was idle starts from silence, not from its stale last block.
                std::fill_n(v.out_l, kBlock, 0.f);
                std::fill_n(v.out_r, kBlock, 0.f);
                up.reset(v.up_state);
                v.active = true;
                capture(b, c, 0);
            }
            v.active = active;
        }
        const uint32_t used = std::min(n, capacity);
        const double core_per_host = kCoreRate / host_rate, host_per_core = host_rate / kCoreRate;
        for (uint32_t i = 0; i < b.frames(); ++i) {
            const RateConverter::Frame x{b.in(IN_BLOW).value(0, i), b.in(IN_STRIKE).value(0, i)};
            if (!down.enabled()) {
                core_tick(b, i, x);
                for (uint32_t c = 0; c < used; ++c) {
                    left.ch(c)[i] = tick_out[c].l;
                    right.ch(c)[i] = tick_out[c].r;
                }
                continue;
            }
            down.push(down_state, x);
            const double now = double(host_frames) * core_per_host;
            while (double(core_frames) <= now + RateConverter::kEpsilon) {
                core_tick(b, i, down.at(down_state, double(core_frames) * host_per_core));
                for (uint32_t c = 0; c < used; ++c) up.push(voices[c].up_state, tick_out[c]);
                ++core_frames;
            }
            for (uint32_t c = 0; c < used; ++c) {
                const auto y = up.at(voices[c].up_state, now);
                left.ch(c)[i] = y.l;
                right.ch(c)[i] = y.r;
            }
            ++host_frames;
        }
    }
    int save_state(ws::Writer writer) { return writer.u32(1) ? WS2_OK : WS2_CAPACITY; }
    int load_state(ws::Reader reader) {
        uint32_t version;
        if (!reader.u32(version)) return WS2_INVALID;
        if (version != 1) return WS2_UNSUPPORTED;
        reset();
        return WS2_OK;
    }
};
} // namespace modal_voice

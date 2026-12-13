// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "core.h"
#include "resampler.h"
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace modal_resonator {
enum Param : uint32_t { MODEL, POLYPHONY, FREQUENCY, STRUCTURE, BRIGHTNESS, DAMPING, POSITION, FM_AMOUNT, COUNT };
enum Input : uint32_t { IN_AUDIO, IN_STRUM, IN_PITCH, IN_FM };
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;
// Lab pitch 0 (C4, MIDI 60) with `frequency` at its default 30: tonic = 12 + 30, so
// note = 60 - 42 = 18 (DESIGN.md "Pitch").
constexpr float kNoteOffset = 18.f;
// Every SemitonesToRatio argument upstream stays inside its 257-entry table when tonic is
// 12..72, fm is -48..48 and the note is in this range (DESIGN.md "Limitations").
constexpr float kNoteMin = -11.f, kNoteMax = 52.f;

inline float finite_or(float x, float fallback) { return std::isfinite(x) ? x : fallback; }
// Per-instance register, mixed from ws2_config.seed as Macro Oscillator does for its voice 0.
inline uint32_t rng_seed(uint64_t seed) {
    return static_cast<uint32_t>(seed ^ (seed >> 32) ^ 0x9e3779b9u);
}
inline int32_t voices_for(float polyphony) {
    const int32_t step = static_cast<int32_t>(std::lround(std::clamp(finite_or(polyphony, 2.f), 0.f, 2.f)));
    return 1 << step; // 0, 1, 2 -> 1, 2, 4 voices
}
inline int32_t model_for(float model) {
    return static_cast<int32_t>(std::lround(std::clamp(finite_or(model, 0.f), 0.f, float(kModels - 1))));
}

// What the firmware's CvScaler::Read (rings/cv_scaler.cc:174-225) derives once per block, from
// the effective values at the block's first frame. Holds the three hysteresis/slew registers.
struct Controls {
    float frequency = 30.f, structure = .25f, brightness = .5f, damping = .7f, position = .75f;
    float fm_amount = 0.f, fm = 0.f, pitch = 0.f;
    bool strum = false, in_connected = false, strum_connected = false, pitch_connected = false;
};
struct Scaler {
    int32_t transpose = 0, chord = 0;
    float fm_cv = 0.f;
    void reset() { *this = Scaler{}; }
    void read(const Controls &c, Patch &patch, Performance &ps) {
        patch.structure = std::clamp(finite_or(c.structure, 0.f), 0.f, .9995f);
        patch.brightness = std::clamp(finite_or(c.brightness, 0.f), 0.f, 1.f);
        patch.damping = std::clamp(finite_or(c.damping, 0.f), 0.f, 1.f);
        patch.position = std::clamp(finite_or(c.position, 0.f), 0.f, 1.f);
        // cv_scaler.cc:179-187: slewed FM CV times the attenuverter.
        const float fm = finite_or(c.fm, 0.f) * 48.f;
        const float error = fm - fm_cv;
        if (std::fabs(error) >= .8f) fm_cv = fm;
        else fm_cv += .02f * error;
        ps.fm = std::clamp(fm_cv * finite_or(c.fm_amount, 0.f), -48.f, 48.f);
        // cv_scaler.cc:189-191: transpose quantised with hysteresis.
        const float transpose_value = std::clamp(finite_or(c.frequency, 30.f), 0.f, 60.f);
        const float hysteresis = transpose_value - float(transpose) > 0.f ? -.3f : .3f;
        transpose = static_cast<int32_t>(transpose_value + hysteresis + .5f);
        ps.note = std::clamp(12.f * finite_or(c.pitch, 0.f) + kNoteOffset, kNoteMin, kNoteMax);
        ps.tonic = 12.f + float(transpose);
        ps.internal_exciter = !c.in_connected;
        ps.internal_strum = !c.strum_connected;
        ps.internal_note = !c.pitch_connected;
        ps.strum = c.strum;
        if (ps.internal_note) { // cv_scaler.cc:210-213
            ps.note = 0.f;
            ps.tonic = 12.f + transpose_value;
        }
        // cv_scaler.cc:216-225: chord from structure with hysteresis.
        const float chord_value = finite_or(c.structure, 0.f) * float(kChords - 1);
        const float chord_hysteresis = chord_value - float(chord) > 0.f ? -.1f : .1f;
        chord = std::clamp(static_cast<int32_t>(chord_value + chord_hysteresis + .5f), 0, kChords - 1);
        ps.chord = chord;
    }
};

struct ModalResonator {
    static constexpr ws::Info info{"ports.modal_resonator", "Modal Resonator", 1};
    static constexpr std::array inputs{ws::port("in", "In", WS2_AUDIO, WS2_SUM),
                                       ws::port("strum", "Strum", WS2_GATE, WS2_FIRST),
                                       ws::port("pitch", "Pitch", WS2_PITCH, WS2_FIRST),
                                       ws::port("fm", "FM", WS2_CV_BI, WS2_FIRST)};
    static constexpr std::array outputs{ws::port("left", "Odd", WS2_AUDIO, WS2_POLY, 0, "stereo"),
                                        ws::port("right", "Even", WS2_AUDIO, WS2_POLY, 0, "stereo")};
    static constexpr std::array params{
        ws::param("model", "Model", 0, 6, 0, "", WS2_STEPPED | kMod, WS2_LINEAR, MODEL, 4, 1),
        ws::param("polyphony", "Polyphony", 0, 2, 2, "", WS2_STEPPED | WS2_AUTOMATABLE, WS2_LINEAR, POLYPHONY, 4, 1),
        ws::param("frequency", "Frequency", 0, 60, 30, "st", kMod, WS2_LINEAR, FREQUENCY),
        ws::param("structure", "Structure", 0, 1, .25f, "", kMod, WS2_LINEAR, STRUCTURE),
        ws::param("brightness", "Brightness", 0, 1, .5f, "", kMod, WS2_LINEAR, BRIGHTNESS),
        ws::param("damping", "Damping", 0, 1, .7f, "", kMod, WS2_LINEAR, DAMPING),
        ws::param("position", "Position", 0, 1, .75f, "", kMod, WS2_LINEAR, POSITION),
        ws::param("fm_amount", "FM Amount", -1, 1, 0, "", kMod, WS2_LINEAR, FM_AMOUNT)};

    Core core;
    Scaler scaler;
    uint32_t rng = 1;
    uint64_t seed = 1;
    // 24-frame FIFO around the core: input fills `in`, output drains the previous block's out/aux.
    float in[kBlock]{}, out[kBlock]{}, aux[kBlock]{};
    uint32_t fill = 0;
    ws::Schmitt strum_schmitt;
    bool strum_high = false, strum_latched = false;
    // Read-only views for tests: the last block's performance state and the strum count.
    Performance last{};
    uint64_t strums = 0;
    // Host <-> 48 kHz conversion; both disabled (bypass) when the host runs at 48 kHz.
    RateConverter down{}, up{};
    RateConverter::State down_state{}, up_state{};
    uint64_t host_frames = 0, core_frames = 0;
    double host_rate = kCoreRate;

    static bool bypass(double rate) { return rate == kCoreRate; }
    static ws2_memory memory_requirements(const ws2_config &c) {
        ws2_memory m{};
        m.struct_size = sizeof(m);
        m.alignment = 64;
        m.large_bytes = Core::storage_bytes() + 64;
        if (!bypass(c.sample_rate)) {
            m.large_bytes += RateConverter::table_bytes(c.sample_rate, kCoreRate)
                + RateConverter::table_bytes(kCoreRate, c.sample_rate)
                + RateConverter::ring_bytes(c.sample_rate, kCoreRate)
                + RateConverter::ring_bytes(kCoreRate, c.sample_rate) + 4 * 32;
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
        up_state = RateConverter::State{};
        host_rate = rate;
        seed = setup.config.seed;
        void *storage = setup.alloc(Core::storage_bytes(), 64, WS2_LARGE);
        if (!storage) return false;
        core.attach(storage);
        if (!bypass(rate)) {
            auto *down_table = static_cast<float *>(setup.alloc(RateConverter::table_bytes(rate, kCoreRate), 32, WS2_LARGE));
            auto *up_table = static_cast<float *>(setup.alloc(RateConverter::table_bytes(kCoreRate, rate), 32, WS2_LARGE));
            down_state.history = static_cast<RateConverter::Frame *>(
                setup.alloc(RateConverter::ring_bytes(rate, kCoreRate), 32, WS2_LARGE));
            up_state.history = static_cast<RateConverter::Frame *>(
                setup.alloc(RateConverter::ring_bytes(kCoreRate, rate), 32, WS2_LARGE));
            if (!down_table || !up_table || !down_state.history || !up_state.history) return false;
            down.prepare(down_table, rate, kCoreRate);
            up.prepare(up_table, kCoreRate, rate);
        }
        return true;
    }
    void reset() {
        if (!core.attached()) return; // not prepared
        rng = rng_seed(seed);
        // The defaults (model 0, 4 voices); the first block applies the patch's values.
        core.rebuild(rng, 0, voices_for(params[POLYPHONY].initial));
        scaler.reset();
        std::fill_n(in, kBlock, 0.f);
        std::fill_n(out, kBlock, 0.f);
        std::fill_n(aux, kBlock, 0.f);
        fill = 0;
        strum_schmitt.reset();
        strum_high = strum_latched = false;
        last = Performance{};
        strums = 0;
        down.reset(down_state);
        up.reset(up_state);
        host_frames = core_frames = 0;
    }
    // Input converter + output converter + FIFO, in host frames.
    uint32_t latency_frames() const {
        if (!down.enabled()) return kBlock;
        const double frames = down.delay_input() + (up.delay_input() + kBlock) * host_rate / kCoreRate;
        return static_cast<uint32_t>(std::lround(frames));
    }
    // One core block from the effective values at host frame i.
    void run_core(ws::Block &b, uint32_t i) {
        auto p = [&](uint32_t slot) { return b.param(slot).value(0, i); };
        Controls c;
        c.frequency = p(FREQUENCY);
        c.structure = p(STRUCTURE);
        c.brightness = p(BRIGHTNESS);
        c.damping = p(DAMPING);
        c.position = p(POSITION);
        c.fm_amount = p(FM_AMOUNT);
        c.fm = b.in(IN_FM).value(0, i);
        c.pitch = b.in(IN_PITCH).value(0, i);
        c.in_connected = b.in(IN_AUDIO).connected();
        c.strum_connected = b.in(IN_STRUM).connected();
        c.pitch_connected = b.in(IN_PITCH).connected();
        c.strum = strum_latched; // one core block per rising edge
        strum_latched = false;
        Patch patch;
        Performance ps;
        scaler.read(c, patch, ps);
        core.run(rng, ps, patch, model_for(p(MODEL)), voices_for(p(POLYPHONY)), in, out, aux);
        for (uint32_t k = 0; k < kBlock; ++k) {
            out[k] = std::isfinite(out[k]) ? std::clamp(out[k], -1.f, 1.f) : 0.f;
            aux[k] = std::isfinite(aux[k]) ? std::clamp(aux[k], -1.f, 1.f) : 0.f;
        }
        last = ps;
        strums += ps.strum ? 1u : 0u;
    }
    // One 48 kHz frame through the FIFO; runs the core when the FIFO fills.
    RateConverter::Frame core_tick(ws::Block &b, uint32_t i, float x) {
        in[fill] = x;
        const RateConverter::Frame y{out[fill], aux[fill]};
        if (++fill == kBlock) {
            run_core(b, i);
            fill = 0;
        }
        return y;
    }
    void process(ws::Block &b) {
        auto left = b.out(0), right = b.out(1);
        left.set_channels(1);
        right.set_channels(1);
        left.mark_constant(false);
        right.mark_constant(false);
        // Unpatched `in` reads silence (the firmware zeroes a normalled input, cv_scaler.cc:101-104).
        const bool audio = b.in(IN_AUDIO).connected();
        const double core_per_host = kCoreRate / host_rate, host_per_core = host_rate / kCoreRate;
        for (uint32_t i = 0; i < b.frames(); ++i) {
            const bool high = strum_schmitt.process(b.in(IN_STRUM).value(0, i));
            if (high && !strum_high) strum_latched = true;
            strum_high = high;
            // The codec's range: +-1, and a non-finite sample reads as silence.
            const float x = audio ? std::clamp(finite_or(b.in(IN_AUDIO).value(0, i), 0.f), -1.f, 1.f) : 0.f;
            RateConverter::Frame y{};
            if (!down.enabled()) {
                y = core_tick(b, i, x);
            } else {
                down.push(down_state, RateConverter::Frame{x, 0.f});
                const double now = double(host_frames) * core_per_host;
                while (double(core_frames) <= now + RateConverter::kEpsilon) {
                    const auto core_in = down.at(down_state, double(core_frames) * host_per_core);
                    up.push(up_state, core_tick(b, i, core_in.l));
                    ++core_frames;
                }
                y = up.at(up_state, now);
                ++host_frames;
            }
            left.ch(0)[i] = y.l;
            right.ch(0)[i] = y.r;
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
} // namespace modal_resonator

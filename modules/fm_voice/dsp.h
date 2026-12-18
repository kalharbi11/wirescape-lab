// SPDX-License-Identifier: GPL-3.0-only
// essentials.fm_voice: the SDK adapter. The sound is in kernel.h and fm/engine.h; the voices are in bank.h.
// This file reads pitch, gate and velocity per channel, finds note-ons sample-accurately and hands the knobs to
// the kernel as Controls.
#pragma once
#include "wirescape_sdk.h"
#include "bank.h"
#include "kernel.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace fm_voice {
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE | WS2_PER_VOICE;
// Order, IDs and meaning are permanent once on main.
enum Param : uint32_t { PATCH, BRIGHTNESS, ATTACK, DECAY, RELEASE, DETUNE, FEEDBACK, VELOCITY, VIBRATO, TRANSPOSE,
                        LEVEL, COUNT };
enum Input : uint32_t { IN_PITCH, IN_GATE, IN_VELOCITY, IN_TRIGGER, IN_BRIGHTNESS, IN_MOD, IN_COUNT };

constexpr float kDefaultVelocity = 0.8f;   // when nothing is plugged into Velocity
constexpr float kTriggerNoteSeconds = 0.2f; // a trigger with no gate cable plays a note this long
constexpr int kSubBlock = 16;              // control rate: knobs and pitch are read every 16 samples

struct FmVoice {
    static constexpr ws::Info info{"essentials.fm_voice", "FM Voice", 1};
    static constexpr std::array inputs{ws::port("pitch", "Pitch", WS2_PITCH),
                                       ws::port("gate", "Gate", WS2_GATE),
                                       ws::port("velocity", "Velocity", WS2_CV_UNI),
                                       ws::port("trigger", "Trigger", WS2_TRIGGER),
                                       ws::port("brightness_cv", "Brightness", WS2_CV_BI),
                                       ws::port("mod", "Mod", WS2_CV_UNI)};
    static constexpr std::array outputs{ws::port("out", "Out", WS2_AUDIO)};
    static constexpr std::array params{
        ws::param("patch", "Patch", 0.f, float(kBankSize - 1), 0.f, "", WS2_STEPPED | WS2_AUTOMATABLE, WS2_LINEAR,
                  PATCH, 4, 1),
        ws::param("brightness", "Brightness", -1.f, 1.f, 0.f, "", kMod, WS2_LINEAR, BRIGHTNESS),
        ws::param("attack", "Attack", -1.f, 1.f, 0.f, "", kMod, WS2_LINEAR, ATTACK),
        ws::param("decay", "Decay", -1.f, 1.f, 0.f, "", kMod, WS2_LINEAR, DECAY),
        ws::param("release", "Release", -1.f, 1.f, 0.f, "", kMod, WS2_LINEAR, RELEASE),
        ws::param("detune", "Detune", 0.f, 1.f, 0.f, "", kMod, WS2_LINEAR, DETUNE),
        ws::param("feedback", "Feedback", -1.f, 1.f, 0.f, "", kMod, WS2_LINEAR, FEEDBACK),
        ws::param("velocity", "Velocity", 0.f, 2.f, 1.f, "x", kMod, WS2_LINEAR, VELOCITY),
        ws::param("vibrato", "Vibrato", 0.f, 1.f, 0.f, "", kMod, WS2_LINEAR, VIBRATO),
        ws::param("transpose", "Transpose", -24.f, 24.f, 0.f, "st", WS2_STEPPED | WS2_AUTOMATABLE, WS2_LINEAR,
                  TRANSPOSE, 4, 1),
        ws::param("level", "Level", -24.f, 12.f, 0.f, "dB", kMod, WS2_LINEAR, LEVEL)};
    static_assert(params.size() == COUNT);
    static_assert(inputs.size() == IN_COUNT);

    static ws2_memory memory_requirements(const ws2_config &) {
        ws2_memory m{};
        m.struct_size = sizeof(m);
        m.alignment = 32;
        return m;
    }
    bool prepare(const ws::Setup &s) {
        const double rate = s.sample_rate();
        if (!std::isfinite(rate) || rate < 8000. || rate > 384000.) return false;
        rate_ = float(rate);
        seed_ = uint32_t(s.config.seed ^ (s.config.seed >> 32));
        algorithms_.init();
        for (int i = 0; i < kBankSize; ++i) patches_[i].unpack(kBank[i].data);
        trigger_samples_ = uint32_t(kTriggerNoteSeconds * rate_);
        reset();
        return true;
    }
    void reset() {
        for (uint32_t c = 0; c < WS2_MAX_CHANNELS; ++c) {
            channels_[c].init(&algorithms_, rate_, seed_ + c * 7919u);
            state_[c] = {};
        }
    }

    void process(ws::Block &b) {
        const uint32_t n = std::min<uint32_t>(b.channels(), WS2_MAX_CHANNELS);
        // Channels that went away get a note-off, so they don't come back still holding a note.
        for (uint32_t c = n; c < last_channels_; ++c) {
            channels_[c].note_off();
            state_[c] = {};
        }
        last_channels_ = n;
        auto out = b.out(0);
        out.set_channels(n);
        out.mark_constant(false);
        const bool gate_cable = b.in(IN_GATE).connected();
        const bool velocity_cable = b.in(IN_VELOCITY).connected();
        for (uint32_t c = 0; c < n; ++c) {
            Channel &ch = channels_[c];
            State &st = state_[c];
            float *y = out.ch(c);
            if (!y) { // no room for this voice: let it go rather than hold a note nobody can stop
                ch.note_off();
                st = {};
                continue;
            }
            uint32_t start = 0;
            const uint32_t frames = b.frames();
            for (uint32_t i = 0; i < frames; ++i) {
                // Edges, every sample (hysteresis: high above 0.5, low below 0.25).
                const float g = gate_cable ? b.in(IN_GATE).value(c, i) : 0.f;
                const float t = b.in(IN_TRIGGER).value(c, i);
                bool on = false, off = false;
                if (!st.gate_high && g > .5f) { st.gate_high = true; on = true; }
                else if (st.gate_high && g < .25f) { st.gate_high = false; off = true; }
                if (!st.trig_high && t > .5f) { st.trig_high = true; on = true; }
                else if (st.trig_high && t < .25f) st.trig_high = false;
                if (on && st.gate_high) st.trigger_left = 0; // a gate takes over from a trigger note
                if (st.trigger_left > 0 && --st.trigger_left == 0 && !st.gate_high) off = true;
                if ((on || off) && i > start) {
                    render(b, c, start, i, y);
                    start = i;
                }
                if (on) {
                    const float velocity = velocity_cable
                        ? std::clamp(b.in(IN_VELOCITY).value(c, i), 0.f, 1.f) : kDefaultVelocity;
                    const int index = patch_index(b, c, i);
                    ch.note_on(&patches_[index], kBank[index].gain, velocity, note(b, c, i));
                    // A trigger with no gate held plays a short note.
                    if (!st.gate_high) st.trigger_left = trigger_samples_;
                } else if (off && !st.gate_high) {
                    ch.note_off();
                }
                if (i + 1 - start == kSubBlock) {
                    render(b, c, start, i + 1, y);
                    start = i + 1;
                }
            }
            if (start < frames) render(b, c, start, frames, y);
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

private:
    struct State { bool gate_high = false, trig_high = false; uint32_t trigger_left = 0; };
    static float finite(float v, float fallback) { return std::isfinite(v) ? v : fallback; }
    static int patch_index(ws::Block &b, uint32_t c, uint32_t i) {
        const float v = finite(b.param(PATCH).value(c, i), 0.f);
        return std::clamp(int(std::lround(v)), 0, kBankSize - 1);
    }
    static float note(ws::Block &b, uint32_t c, uint32_t i) {
        const float pitch = std::clamp(finite(b.in(IN_PITCH).value(c, i), 0.f), -10.f, 10.f);
        const float transpose = std::round(std::clamp(finite(b.param(TRANSPOSE).value(c, i), 0.f), -24.f, 24.f));
        return 60.f + 12.f * pitch + transpose;
    }
    void render(ws::Block &b, uint32_t c, uint32_t from, uint32_t to, float *y) {
        Controls k;
        const auto p = [&](uint32_t slot, float fallback) {
            const ws2_param &d = params[slot];
            return std::clamp(finite(b.param(slot).value(c, from), fallback), d.minimum, d.maximum);
        };
        k.brightness = p(BRIGHTNESS, 0.f) + std::clamp(finite(b.in(IN_BRIGHTNESS).value(c, from), 0.f), -1.f, 1.f);
        k.attack = p(ATTACK, 0.f);
        k.decay = p(DECAY, 0.f);
        k.release = p(RELEASE, 0.f);
        k.detune = p(DETUNE, 0.f);
        k.feedback = p(FEEDBACK, 0.f);
        k.velocity = p(VELOCITY, 1.f);
        k.vibrato = p(VIBRATO, 0.f) + std::clamp(finite(b.in(IN_MOD).value(c, from), 0.f), 0.f, 1.f);
        k.level_db = p(LEVEL, 0.f);
        channels_[c].render(k, note(b, c, from), y + from, int(to - from));
    }

    fm::Algorithms algorithms_{};
    std::array<fm::Patch, kBankSize> patches_{};
    std::array<Channel, WS2_MAX_CHANNELS> channels_{};
    std::array<State, WS2_MAX_CHANNELS> state_{};
    float rate_ = 48000.f;
    uint32_t seed_ = 1, trigger_samples_ = 9600, last_channels_ = 0;
};
} // namespace fm_voice

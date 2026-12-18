// SPDX-License-Identifier: GPL-3.0-only
// essentials.channel_mixer: eight mono-or-stereo channels (the card shows four to eight) with level, pan and a
// modulation input for each, into one stereo output. Choices and laws: DESIGN.md.
#pragma once
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace channel_mixer {
constexpr uint32_t kChannels = 8, kVoices = 16;
constexpr uint32_t kTick = 16; // gains are worked out every 16 frames and ramped in between
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;
constexpr float kFloorDb = -60.f, kTopDb = 6.f, kFaderCurve = -1.5f;

enum In : uint32_t { IN_L, IN_R, IN_LEVEL, IN_PER_CHANNEL };
enum Param : uint32_t { P_LEVEL, P_PAN, P_PER_CHANNEL };
constexpr uint32_t P_MASTER = kChannels * P_PER_CHANNEL, P_CHANNELS = P_MASTER + 1, P_COUNT = P_CHANNELS + 1;

/** Fader dB to gain: exact at 0 dB and above, and eased so the bottom of the fader is true silence. */
inline float gain_of(float db) noexcept {
    if (!(db > kFloorDb)) return 0.f;
    const float g = std::exp(db * .115129255f);
    return db >= 0.f ? g : g - .001f * (db / kFloorDb);
}
/** dB to fader travel 0..1, the inverse of the `level` taper. Only the card's markers use it. */
inline float travel_of(float db) noexcept {
    const float x = std::min(1.f, std::max(0.f, (db - kFloorDb) / (kTopDb - kFloorDb)));
    return std::log1p(x * std::expm1(kFaderCurve)) / kFaderCurve;
}
inline float db_of(float gain) noexcept { return 20.f * std::log10(gain + 1e-6f); }

/** Follows a target without steps: one-pole per tick, straight line inside the tick. */
struct Glide {
    float now = 0.f, step = 0.f, goal = 0.f;
    void snap(float v) noexcept { now = goal = v; step = 0.f; }
    void aim(float target, float k) noexcept {
        now = goal;
        goal += (target - goal) * k;
        if (std::fabs(target - goal) < 1e-6f) goal = target;
        step = (goal - now) * (1.f / kTick);
    }
    float next() noexcept { return now += step; }
};

struct ChannelMixer {
    static constexpr ws::Info info{"essentials.channel_mixer", "Channel Mixer", 1};
#define CHANNEL_IN(n)                                                                                      \
    ws::port("in" #n "_l", #n " L", WS2_AUDIO, WS2_POLY, 0.f, "ch" #n),                                    \
        ws::port("in" #n "_r", #n " R", WS2_AUDIO, WS2_POLY, 0.f, "ch" #n),                                \
        ws::port("level" #n "_cv", #n " Level", WS2_CV_UNI, WS2_POLY, 1.f)
    static constexpr std::array inputs{CHANNEL_IN(1), CHANNEL_IN(2), CHANNEL_IN(3), CHANNEL_IN(4),
                                       CHANNEL_IN(5), CHANNEL_IN(6), CHANNEL_IN(7), CHANNEL_IN(8)};
#undef CHANNEL_IN
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo")};
    // IDs, order and legacy indices are permanent once on main.
#define CHANNEL_PARAMS(n)                                                                                  \
    ws::param("level" #n, "Level " #n, kFloorDb, kTopDb, 0.f, "dB", kMod, WS2_EXP, (n - 1) * P_PER_CHANNEL,\
              kFaderCurve),                                                                                \
        ws::param("pan" #n, "Pan " #n, -1.f, 1.f, 0.f, "", kMod, WS2_LINEAR, (n - 1) * P_PER_CHANNEL + 1)
    static constexpr std::array params{
        CHANNEL_PARAMS(1), CHANNEL_PARAMS(2), CHANNEL_PARAMS(3), CHANNEL_PARAMS(4),
        CHANNEL_PARAMS(5), CHANNEL_PARAMS(6), CHANNEL_PARAMS(7), CHANNEL_PARAMS(8),
        ws::param("master", "Master", kFloorDb, kTopDb, 0.f, "dB", kMod, WS2_EXP, P_MASTER, kFaderCurve),
        // How many channels the card shows. The sound doesn't read it: a patched channel always plays.
        ws::param("channels", "Channels", 4.f, 8.f, 4.f, "", WS2_STEPPED, WS2_LINEAR, P_CHANNELS, 4.f, 1.f)};
#undef CHANNEL_PARAMS
    static_assert(inputs.size() == kChannels * IN_PER_CHANNEL && params.size() == P_COUNT);
    // The host carries at most 8 readouts, so each one packs whole-number codes (largest 2^24 - 1, exact in a
    // float). m0..m5: three 8-bit levels each, in the order 1L 1R 2L .. 8R OutL OutR; f0, f1: four 6-bit fader
    // positions each, after the level input and modulation.
    static constexpr std::array readouts{
        ws::readout("m0", "Meters 1", 0.f, 16777215.f, "", 0, 0), ws::readout("m1", "Meters 2", 0.f, 16777215.f, "", 0, 0),
        ws::readout("m2", "Meters 3", 0.f, 16777215.f, "", 0, 0), ws::readout("m3", "Meters 4", 0.f, 16777215.f, "", 0, 0),
        ws::readout("m4", "Meters 5", 0.f, 16777215.f, "", 0, 0), ws::readout("m5", "Meters 6", 0.f, 16777215.f, "", 0, 0),
        ws::readout("f0", "Faders 1-4", 0.f, 16777215.f, "", 0, 0), ws::readout("f1", "Faders 5-8", 0.f, 16777215.f, "", 0, 0)};

    void prepare(const ws::Setup &s) {
        glide_ = float(-std::expm1(-double(kTick) / (.004 * s.sample_rate())));
        cv_glide_ = float(-std::expm1(-1. / (.001 * s.sample_rate())));
        fall_ = float(std::exp(-double(kTick) / (.12 * s.sample_rate())));
    }
    void reset() {
        for (auto &c : channels_) c = {};
        master_ready_ = false;
        phase_ = blocks_ = 0;
        peak_[0] = peak_[1] = 0.f;
    }
    // Settings belong to the host; only smoothing lives here, and it starts settled.
    int save_state(ws::Writer w) const { return w.u32(1) ? WS2_OK : WS2_CAPACITY; }
    int load_state(ws::Reader r) {
        uint32_t version = 0;
        if (!r.u32(version)) return WS2_INVALID;
        if (version != 1) return WS2_UNSUPPORTED;
        reset();
        return WS2_OK;
    }

    void process(ws::Block &b) {
        const uint32_t frames = b.frames();
        auto left = b.out(0), right = b.out(1);
        left.set_channels(1);
        right.set_channels(1);

        Live live[kChannels];
        uint32_t count = 0;
        for (uint32_t k = 0; k < kChannels; ++k) {
            const auto l = b.in(k * IN_PER_CHANNEL + IN_L), r = b.in(k * IN_PER_CHANNEL + IN_R);
            auto &c = channels_[k];
            if (!l.connected() && !r.connected()) {
                c.ready = false;
                c.peak[0] *= std::pow(fall_, float(frames) / kTick);
                c.peak[1] *= std::pow(fall_, float(frames) / kTick);
                continue;
            }
            const auto cv = b.in(k * IN_PER_CHANNEL + IN_LEVEL);
            Live v{k, l, r, cv, voices(l, frames), voices(r, frames), cv.connected() ? std::min(cv.channels(), kVoices) : 0};
            if (!v.cv_voices) c.cv_ready = false;
            else if (!c.cv_ready) {
                for (uint32_t i = 0; i < v.cv_voices; ++i) c.cv[i] = unit(cv.value(i, 0));
                c.cv_voices = v.cv_voices;
                c.cv_ready = true;
            }
            for (; c.cv_voices < v.cv_voices; ++c.cv_voices) c.cv[c.cv_voices] = unit(cv.value(c.cv_voices, 0));
            c.cv_voices = v.cv_voices;
            if (!c.ready) {
                float g[4];
                gains(b, v, 0, g);
                for (uint32_t i = 0; i < 4; ++i) c.gain[i].snap(g[i]);
                c.ready = true;
            }
            live[count++] = v;
        }
        if (!master_ready_) {
            master_.snap(gain_of(b.param(P_MASTER).value(0, 0)));
            master_ready_ = true;
        }
        if (!count) {
            left.mark_constant();
            right.mark_constant();
            left.ch(0)[0] = right.ch(0)[0] = 0.f;
            master_.snap(gain_of(b.param(P_MASTER).value(0, frames - 1)));
            phase_ = (phase_ + frames) % kTick;
            peak_[0] *= std::pow(fall_, float(frames) / kTick);
            peak_[1] *= std::pow(fall_, float(frames) / kTick);
            publish(b);
            return;
        }
        left.mark_constant(false);
        right.mark_constant(false);
        float *out_l = left.ch(0), *out_r = right.ch(0);
        std::fill_n(out_l, frames, 0.f);
        std::fill_n(out_r, frames, 0.f);

        for (uint32_t at = 0; at < frames;) {
            const uint32_t n = std::min(kTick - phase_, frames - at);
            if (!phase_) {
                for (uint32_t j = 0; j < count; ++j) {
                    auto &c = channels_[live[j].index];
                    float g[4];
                    gains(b, live[j], at, g);
                    for (uint32_t i = 0; i < 4; ++i) c.gain[i].aim(g[i], glide_);
                    c.peak[0] *= fall_;
                    c.peak[1] *= fall_;
                }
                master_.aim(gain_of(b.param(P_MASTER).value(0, at)), glide_);
                peak_[0] *= fall_;
                peak_[1] *= fall_;
            }
            for (uint32_t j = 0; j < count; ++j) mix(live[j], at, n, out_l, out_r);
            for (uint32_t i = at; i < at + n; ++i) {
                const float m = master_.next();
                out_l[i] *= m;
                out_r[i] *= m;
                peak_[0] = std::max(peak_[0], std::fabs(out_l[i]));
                peak_[1] = std::max(peak_[1], std::fabs(out_r[i]));
            }
            phase_ = (phase_ + n) % kTick;
            at += n;
        }
        publish(b);
    }

private:
    struct Live {
        uint32_t index = 0;
        ws::Signal left{nullptr}, right{nullptr}, cv{nullptr};
        uint32_t left_voices = 1, right_voices = 1, cv_voices = 0;
    };
    struct Strip {
        Glide gain[4];           // left input to L and R, then right input to L and R
        float cv[kVoices]{};     // smoothed level input, per voice
        uint32_t cv_voices = 0;
        float peak[2]{}, fader_db = kFloorDb, open = 1.f;
        bool ready = false, cv_ready = false;
    };

    static float unit(float v) noexcept { return v > 0.f ? std::min(v, 1.f) : 0.f; }

    /**
     * The host copies a mono cable into every voice when anything else patched here is polyphonic. Adding those
     * copies up would make it louder by the voice count, so identical rows count as the one signal they are.
     */
    static uint32_t voices(const ws::Signal &s, uint32_t frames) noexcept {
        const uint32_t n = std::min(s.channels(), kVoices);
        if (n < 2 || !s.connected()) return 1;
        const float *first = s.ch(0).p;
        const size_t bytes = sizeof(float) * (s.constant() ? 1u : frames);
        for (uint32_t c = 1; c < n; ++c)
            if (s.ch(c).p != first && std::memcmp(s.ch(c).p, first, bytes)) return n;
        return 1;
    }

    /**
     * Level and pan as four gains. One cable is a mono source: constant power, 0 dB on both sides at the centre,
     * +3 dB at the edges. Two cables are a stereo source: pan fades the far side out and leaves the near side alone.
     */
    void gains(const ws::Block &b, const Live &v, uint32_t at, float (&g)[4]) noexcept {
        const uint32_t p = v.index * P_PER_CHANNEL;
        auto &c = channels_[v.index];
        c.fader_db = b.param(p + P_LEVEL).value(0, at);
        const float level = gain_of(c.fader_db);
        const float angle = (std::min(1.f, std::max(-1.f, b.param(p + P_PAN).value(0, at))) + 1.f) * .785398163f;
        const float to_l = std::max(0.f, 1.41421356f * std::cos(angle)), to_r = std::max(0.f, 1.41421356f * std::sin(angle));
        g[0] = g[1] = g[2] = g[3] = 0.f;
        if (v.left.connected() && v.right.connected()) {
            g[0] = level * std::min(1.f, to_l);
            g[3] = level * std::min(1.f, to_r);
        } else {
            const uint32_t from = v.left.connected() ? 0 : 2;
            g[from] = level * to_l;
            g[from + 1] = level * to_r;
        }
    }

    void mix(const Live &v, uint32_t at, uint32_t n, float *out_l, float *out_r) noexcept {
        auto &c = channels_[v.index];
        float l[kTick]{}, r[kTick]{};
        if (!v.cv_voices) {
            gather(v.left, v.left_voices, at, n, l);
            gather(v.right, v.right_voices, at, n, r);
            c.open = 1.f;
        } else {
            // The level input works per voice on a polyphonic source, as a VCA does. A mono source follows the
            // most open voice.
            float cv[kVoices][kTick], widest[kTick]{};
            for (uint32_t k = 0; k < v.cv_voices; ++k) {
                const auto row = v.cv.ch(k);
                float y = c.cv[k];
                for (uint32_t i = 0; i < n; ++i) {
                    const float x = unit(row[at + i]);
                    y += (x - y) * cv_glide_;
                    if (std::fabs(x - y) < 1e-6f) y = x;
                    cv[k][i] = y;
                    widest[i] = std::max(widest[i], y);
                }
                c.cv[k] = y;
            }
            shape(v.left, v.left_voices, at, n, cv, widest, l);
            shape(v.right, v.right_voices, at, n, cv, widest, r);
            c.open = widest[n - 1];
        }
        for (uint32_t i = 0; i < n; ++i) {
            const float ll = c.gain[0].next(), lr = c.gain[1].next(), rl = c.gain[2].next(), rr = c.gain[3].next();
            const float y0 = l[i] * ll + r[i] * rl, y1 = l[i] * lr + r[i] * rr;
            c.peak[0] = std::max(c.peak[0], std::fabs(y0));
            c.peak[1] = std::max(c.peak[1], std::fabs(y1));
            out_l[at + i] += y0;
            out_r[at + i] += y1;
        }
    }
    static void gather(const ws::Signal &s, uint32_t voices, uint32_t at, uint32_t n, float *to) noexcept {
        if (!s.connected()) return;
        for (uint32_t k = 0; k < voices; ++k) {
            const auto row = s.ch(k);
            for (uint32_t i = 0; i < n; ++i) to[i] += row[at + i];
        }
    }
    static void shape(const ws::Signal &s, uint32_t voices, uint32_t at, uint32_t n, const float (&cv)[kVoices][kTick],
                      const float (&widest)[kTick], float *to) noexcept {
        if (!s.connected()) return;
        for (uint32_t k = 0; k < voices; ++k) {
            const auto row = s.ch(k);
            const float *gain = voices == 1 ? widest : cv[k];
            for (uint32_t i = 0; i < n; ++i) to[i] += row[at + i] * gain[i];
        }
    }

    void publish(const ws::Block &b) noexcept {
        if (blocks_++ % 4) return;
        auto out = b.readouts();
        if (!out.size()) return;
        auto meter = [this](uint32_t i) {
            const float peak = i < 2 * kChannels ? channels_[i / 2].peak[i % 2] : peak_[i - 2 * kChannels];
            return uint32_t(std::lround(255.f * std::min(1.f, std::max(0.f, (db_of(peak) + 60.f) / 72.f))));
        };
        for (uint32_t i = 0; i < 6; ++i)
            out.set(i, float(meter(3 * i) | meter(3 * i + 1) << 8 | meter(3 * i + 2) << 16));
        for (uint32_t half = 0; half < 2; ++half) {
            uint32_t code = 0;
            for (uint32_t i = 0; i < 4; ++i) {
                const auto &c = channels_[half * 4 + i];
                const float at = c.ready ? travel_of(c.fader_db + db_of(c.open)) : 0.f;
                code |= uint32_t(std::lround(63.f * at)) << (6 * i);
            }
            out.set(6 + half, float(code));
        }
    }

    std::array<Strip, kChannels> channels_{};
    Glide master_;
    float peak_[2]{};
    float glide_ = 1.f, cv_glide_ = 1.f, fall_ = .9f;
    uint32_t phase_ = 0, blocks_ = 0;
    bool master_ready_ = false;
};
} // namespace channel_mixer

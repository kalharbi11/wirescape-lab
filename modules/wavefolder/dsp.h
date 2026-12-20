// SPDX-License-Identifier: GPL-3.0-only
// essentials.wavefolder: a polyphonic wavefolder with five folding curves. This file is the SDK adapter
// (layer 2 in core2 terms: it becomes core2's module.cpp); the sound is the kernel in dsp/fold.h, which
// includes only the standard library. The adapter only reads rows, maps them to kernel controls and owns the
// memory. See DESIGN.md, "Core2".
#pragma once
#include "wirescape_sdk.h"
#include "dsp/fold.h"
#include <cmath>
#include <cstring>

namespace wavefolder {
enum Param { P_MODE, P_FOLD, P_SYMMETRY, P_BLEND, P_B_LEVEL, P_OUTPUT, P_COUNT };
enum Input { I_IN, I_IN_B };

constexpr double kMaxGain = 12.;       // fold 1: the input is pushed 12x into the folds (four to six folds a side)
constexpr uint32_t kSleepAfter = 4096; // silent input samples before a voice may sleep
constexpr uint32_t kStateVersion = 2; // 1 (2026-12-17, never on main): version only, still accepted as "start fresh"

struct Lane {
    fold::Voice voice{};
    uint32_t silent = 0;
};

// The kernel's shared, read-only memory. It lives in host memory (prepare), not in a static.
struct Shared {
    fold::Tables tables;
    fold::Taps taps;
    std::array<Lane, WS2_MAX_CHANNELS> staged; // load_state reads into this, so a bad state changes nothing
};

// State bytes, little-endian: floats as f32, doubles as two u32 halves, ints and bools as u32.
struct SaveField {
    ws::Writer out;
    bool ok = true;
    void operator()(float x) { ok = ok && out.f32(x); }
    void operator()(double x) {
        uint64_t b;
        std::memcpy(&b, &x, 8);
        ok = ok && out.u32(uint32_t(b)) && out.u32(uint32_t(b >> 32));
    }
    void operator()(int x) { ok = ok && out.u32(uint32_t(x)); }
    void operator()(bool x) { ok = ok && out.u32(x ? 1u : 0u); }
};
struct LoadField {
    ws::Reader in;
    bool ok = true;
    void operator()(float &x) { ok = ok && in.f32(x) && std::isfinite(x); }
    void operator()(double &x) {
        uint32_t lo = 0, hi = 0;
        ok = ok && in.u32(lo) && in.u32(hi);
        const uint64_t b = uint64_t(lo) | uint64_t(hi) << 32;
        std::memcpy(&x, &b, 8);
    }
    void operator()(int &x) {
        uint32_t v = 0;
        ok = ok && in.u32(v) && v <= 0x7fffffffu;
        x = int(v);
    }
    void operator()(bool &x) {
        uint32_t v = 0;
        ok = ok && in.u32(v) && v <= 1;
        x = v != 0;
    }
};

struct Wavefolder {
    static constexpr ws::Info info{"essentials.wavefolder", "Wavefolder", 1};
    static constexpr std::array inputs{ws::port("in", "In", WS2_AUDIO, WS2_POLY),
                                       ws::port("in_b", "In B", WS2_AUDIO, WS2_POLY)};
    static constexpr std::array outputs{ws::port("out", "Out", WS2_AUDIO, WS2_POLY)};
    static constexpr uint32_t kKnob = WS2_MODULATABLE | WS2_AUTOMATABLE | WS2_PER_VOICE;
    // A choice is automatable, not modulatable: a cable cannot sweep it (core2's rule, kept here so the port
    // changes nothing). The kernel crossfades a change.
    static constexpr uint32_t kChoice = WS2_STEPPED | WS2_AUTOMATABLE;
    // IDs, order and legacy indices are permanent once on main.
    static constexpr std::array params{
        ws::param("mode", "Mode", 0.f, float(fold::kModes - 1), 0.f, "", kChoice, WS2_LINEAR, 0, 4, 1),
        ws::param("fold", "Fold", 0.f, 1.f, .35f, "", kKnob | WS2_AUDIO_RATE_OK, WS2_LINEAR, 1),
        ws::param("symmetry", "Symmetry", -1.f, 1.f, 0.f, "", kKnob | WS2_AUDIO_RATE_OK, WS2_LINEAR, 2),
        ws::param("blend", "Blend", 0.f, 1.f, 1.f, "", kKnob, WS2_LINEAR, 3),
        ws::param("b_level", "B Level", 0.f, 1.f, 1.f, "", kKnob, WS2_LINEAR, 4),
        ws::param("output", "Output", -24.f, 12.f, 0.f, "dB", kKnob, WS2_LINEAR, 5)};
    static_assert(params.size() == P_COUNT);

    static ws2_memory memory_requirements(const ws2_config &) {
        ws2_memory m{};
        m.struct_size = sizeof(m);
        m.alignment = 64;
        m.large_bytes = sizeof(Shared) + 64;
        return m;
    }
    uint32_t latency_frames() const noexcept { return fold::kLatency; }

    // Control thread: take the table memory from the host and fill it (a few ms). Nothing here is static.
    bool prepare(const ws::Setup &s) {
        rate_ = s.sample_rate();
        shared_ = static_cast<Shared *>(s.alloc(sizeof(Shared), 64, WS2_LARGE));
        if (!shared_) return false;
        shared_->tables.build();
        shared_->taps.build();
        reset();
        return true;
    }
    void reset() {
        for (auto &l : lanes_) {
            l = Lane{};
            l.voice.reset(0, rate_);
        }
    }

    // State is the running DSP state (filter rings, ADAA memory, crossfade, DC blocker), so a rebuild or a
    // crossfade to a new instance continues where the old one was (core2's rule). Layout: version, sample rate,
    // lane count n, then n lanes (silent count, then fold::Voice::visit). Only lanes up to the last one that has
    // run are written; the rest load fresh.
    int save_state(ws::Writer out) const {
        uint32_t n = 0;
        for (uint32_t c = 0; c < WS2_MAX_CHANNELS; ++c)
            if (lanes_[c].voice.primed) n = c + 1;
        SaveField f{out};
        f.ok = out.u32(kStateVersion);
        f(rate_);
        f.ok = f.ok && out.u32(n);
        for (uint32_t c = 0; c < n && f.ok; ++c) {
            f.ok = out.u32(lanes_[c].silent);
            auto v = lanes_[c].voice; // visit takes references; a copy keeps this const
            v.visit(f);
        }
        return f.ok ? WS2_OK : WS2_CAPACITY;
    }
    // All or nothing: a refused state leaves the voices as they were.
    int load_state(ws::Reader in) {
        uint32_t version = 0, n = 0;
        if (!in.u32(version)) return WS2_INVALID;
        if (version == 1) return WS2_OK; // the first format carried nothing
        if (version != kStateVersion) return WS2_UNSUPPORTED;
        if (!shared_) return WS2_INVALID;
        LoadField f{in};
        double rate = 0.;
        f(rate);
        if (!f.ok || rate != rate_) return WS2_INVALID; // fade length and DC pole follow the rate
        if (!in.u32(n) || n > WS2_MAX_CHANNELS) return WS2_INVALID;
        auto &staged = shared_->staged;
        for (uint32_t c = 0; c < WS2_MAX_CHANNELS; ++c) {
            staged[c] = Lane{};
            staged[c].voice.reset(0, rate_);
            if (c >= n) continue;
            if (!in.u32(staged[c].silent) || staged[c].silent > kSleepAfter) return WS2_INVALID;
            staged[c].voice.visit(f);
            if (!f.ok || !staged[c].voice.loaded()) return WS2_INVALID;
        }
        lanes_ = staged;
        return WS2_OK;
    }

    void process(ws::Block &b) {
        const uint32_t voices = std::max(1u, b.channels()), frames = b.frames();
        auto out = b.out(0);
        out.set_channels(voices);
        // Channels that vanish and come back continue where they stopped (core2 rule); never-used ones are fresh.
        const bool quiet = quiet_input(b.in(I_IN)) && quiet_input(b.in(I_IN_B));
        bool asleep = quiet;
        for (uint32_t c = 0; asleep && c < voices; ++c) asleep = lanes_[c].silent >= kSleepAfter;
        out.mark_constant(asleep);
        for (uint32_t c = 0; c < voices; ++c) {
            float *o = out.ch(c);
            if (asleep) { o[0] = 0.f; continue; }
            run(b, lanes_[c], c, frames, o);
        }
    }

private:
    static bool quiet_input(const ws::Signal &s) {
        if (!s.connected()) return true;
        if (!s.constant()) return false;
        for (uint32_t c = 0; c < std::max(1u, s.channels()); ++c) if (s.value(c, 0) != 0.f) return false;
        return true;
    }
    static double clean(float x) { return std::isfinite(x) ? std::clamp(double(x), -8., 8.) : 0.; }
    static double unit(float x, double lo, double hi) { return std::isfinite(x) ? std::clamp(double(x), lo, hi) : lo; }

    // Rows in, kernel controls out. Knob moves arrive already ramped by the engine and cables as they are,
    // so nothing is smoothed here; the stepped mode crossfades inside the kernel.
    void run(const ws::Block &b, Lane &l, uint32_t c, uint32_t frames, float *o) {
        const float m = b.param(P_MODE).value(c, 0);
        l.voice.select(shared_->tables, std::isfinite(m) ? int(std::lround(m)) : 0);
        const ws::Channel ina = b.in(I_IN).ch(c);
        const ws::Signal sb = b.in(I_IN_B);
        const ws::Channel inb = sb.connected() ? sb.ch(c) : ws::Channel{};
        const ws::Channel pf = b.param(P_FOLD).ch(c), ps = b.param(P_SYMMETRY).ch(c), pb = b.param(P_BLEND).ch(c),
                          pl = b.param(P_B_LEVEL).ch(c), po = b.param(P_OUTPUT).ch(c);
        const double log_gain = std::log(kMaxGain);
        float last_db = po[0];
        double level = std::pow(10., .05 * unit(last_db, -24., 12.));
        for (uint32_t i = 0; i < frames; ++i) {
            const double x = clean(ina[i]) + unit(pl[i], 0., 1.) * clean(inb[i]);
            l.silent = x == 0. ? std::min(l.silent + 1, kSleepAfter) : 0;
            fold::Controls k;
            k.gain = std::exp(log_gain * unit(pf[i], 0., 1.));
            k.offset = unit(ps[i], -1., 1.);
            k.blend = unit(pb[i], 0., 1.);
            if (po[i] != last_db) { last_db = po[i]; level = std::pow(10., .05 * unit(last_db, -24., 12.)); }
            const double y = l.voice.tick(shared_->tables, shared_->taps, x, k) * level;
            o[i] = std::isfinite(y) ? float(y) : 0.f;
        }
        if (l.silent >= kSleepAfter && !l.voice.quiet()) l.silent = kSleepAfter - 1; // let the tail finish
    }

    double rate_ = 48000.;
    Shared *shared_ = nullptr;
    std::array<Lane, WS2_MAX_CHANNELS> lanes_{};
};
} // namespace wavefolder

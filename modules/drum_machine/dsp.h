// SPDX-License-Identifier: GPL-3.0-only
// Drum Machine: the thin SDK adapter around the plain kernel in kernel/ (contract:
// notes/items/drum-module-contract.md). Original code.
#pragma once
#include "wirescape_sdk.h"
#include <wirescape/beat_clock.h>
#include "kernel/machine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace wsmod {

namespace drum_slot {
using drum::Pattern;
using drum::Step;
using drum::TrackPattern;
inline constexpr std::array step_fields{
    ws::data_field<WS2_F_BOOL, uint8_t>("on", "On", offsetof(Step, on), ws::data_range(0, 1, 0)),
    ws::data_field<WS2_F_BOOL, uint8_t>("accent", "Accent", offsetof(Step, accent), ws::data_range(0, 1, 0)),
    ws::data_field<WS2_F_U8, uint8_t>("probability", "Probability", offsetof(Step, probability), ws::data_range(0, 100, 100)),
    ws::data_field<WS2_F_U8, uint8_t>("ratchet", "Ratchet", offsetof(Step, ratchet), ws::data_range(1, 4, 1)),
    ws::data_field<WS2_F_ENUM, uint32_t>("condition", "Condition", offsetof(Step, condition), ws::data_options(drum::kConditionOptions, 0)),
    ws::data_field<WS2_F_I32, int32_t>("nudge", "Nudge", offsetof(Step, nudge), ws::data_range(-50, 50, 0)),
    ws::data_field<WS2_F_U8, uint8_t>("lock_mask", "Lock mask", offsetof(Step, lock_mask), ws::data_range(0, 255, 0)),
    ws::data_field<WS2_F_F32, float[8]>("locks", "Locks", offsetof(Step, locks), ws::data_range(-24, 24, 0)),
};
constexpr size_t track_offset(uint32_t t) { return offsetof(Pattern, tracks) + t * sizeof(TrackPattern); }
// Four fields per track: length, speed, generated row count, steps (length field = the count).
#define DM_TRACK_FIELDS(t, name, label)                                                                        \
    ws::data_field<WS2_F_U32, uint32_t>("length_" name, label " length",                                         \
        track_offset(t) + offsetof(TrackPattern, length), ws::data_range(1, 64, 16)),                            \
    ws::data_field<WS2_F_ENUM, uint32_t>("speed_" name, label " speed",                                          \
        track_offset(t) + offsetof(TrackPattern, speed), ws::data_options(drum::kSpeedOptions, 1)),              \
    ws::data_field<WS2_F_U32, uint32_t>("count_" name, label " step count",                                      \
        track_offset(t) + offsetof(TrackPattern, count), ws::data_range(0, 64, 0)),                              \
    ws::data_field<WS2_F_RECORD, Step[64]>("steps_" name, label " steps",                                         \
        track_offset(t) + offsetof(TrackPattern, steps), ws::data_record(step_fields, 4 * (t) + 2))
inline constexpr std::array pattern_fields{
    DM_TRACK_FIELDS(0, "kick", "Kick"), DM_TRACK_FIELDS(1, "snare", "Snare"), DM_TRACK_FIELDS(2, "clap", "Clap"),
    DM_TRACK_FIELDS(3, "ch", "Closed Hat"), DM_TRACK_FIELDS(4, "oh", "Open Hat"), DM_TRACK_FIELDS(5, "cym", "Cymbal"),
    DM_TRACK_FIELDS(6, "m1", "Model 1"), DM_TRACK_FIELDS(7, "m2", "Model 2")};
#undef DM_TRACK_FIELDS
// The ABI parameter table, built from the kernel's table (legacy index = position).
constexpr std::array<ws2_param, drum::kParamCount> make_params() {
    std::array<ws2_param, drum::kParamCount> a{};
    for (uint32_t i = 0; i < drum::kParamCount; ++i) {
        const auto &s = drum::kParams[i];
        const uint32_t flags = WS2_MODULATABLE | WS2_AUTOMATABLE | (s.stepped ? WS2_STEPPED : 0u);
        a[i] = ws::param(s.id, s.name, s.minimum, s.maximum, s.initial, s.unit, flags,
                         s.log ? WS2_LOG : WS2_LINEAR, i, 4, s.stepped ? 1.f : 0.f);
        a[i].option_count = s.option_count;
        a[i].options = s.options;
        a[i].decimals = s.stepped ? 0 : 3;
    }
    return a;
}
}  // namespace drum_slot

struct DrumMachine {
    static constexpr ws::Info info{"essentials.drum_machine", "Drum Machine", 1};
    enum In : uint32_t { iClock, iReset, iTrigs };
    enum Out : uint32_t { oTrack0 = 0, oMixL = 8, oMixR, oFullL, oFullR, oTrigs, oAccents };
    static constexpr std::array inputs{
        ws::port("clock", "Clock", WS2_GATE, WS2_FIRST),
        ws::port("reset", "Reset", WS2_TRIGGER, WS2_FIRST),
        ws::port("trigs", "Trigs", WS2_TRIGGER, WS2_POLY)};
    static constexpr std::array outputs{
        ws::port("kick", "Kick", WS2_AUDIO, WS2_FIRST), ws::port("snare", "Snare", WS2_AUDIO, WS2_FIRST),
        ws::port("clap", "Clap", WS2_AUDIO, WS2_FIRST), ws::port("ch", "Closed Hat", WS2_AUDIO, WS2_FIRST),
        ws::port("oh", "Open Hat", WS2_AUDIO, WS2_FIRST), ws::port("cym", "Cymbal", WS2_AUDIO, WS2_FIRST),
        ws::port("m1", "Model 1", WS2_AUDIO, WS2_FIRST), ws::port("m2", "Model 2", WS2_AUDIO, WS2_FIRST),
        ws::port("mix_l", "Mix L", WS2_AUDIO, WS2_FIRST, 0, "mix"),
        ws::port("mix_r", "Mix R", WS2_AUDIO, WS2_FIRST, 0, "mix"),
        ws::port("full_l", "Full Mix L", WS2_AUDIO, WS2_FIRST, 0, "full"),
        ws::port("full_r", "Full Mix R", WS2_AUDIO, WS2_FIRST, 0, "full"),
        ws::port("trigs", "Trigs", WS2_TRIGGER, WS2_POLY),
        ws::port("accents", "Accents", WS2_CV_UNI, WS2_POLY)};
    static constexpr auto params = drum_slot::make_params();
    static constexpr std::array data_slots{
        ws::data_slot<drum::Pattern>("pattern", "Pattern", drum_slot::pattern_fields)};
    // 0029 readouts for the Studio pane, one per track, written at the end of every process().
    // Packed integer (exact in a float): bits 0-6 the step playing (1..64, 0 = stopped or not
    // started), 7-9 hits played mod 8, 10-17 the LFO value (round((lfo + 1) * 127), 127 = 0), 18-23
    // six bits of the beat position: track 0 carries whole beats & 63, track 1 (whole >> 6) & 63, track 2
    // the fraction in 64ths (the pane's bar.beat readout and LFO preview); 0 on the other tracks.
    static constexpr std::array readouts{
        ws::readout("kick", "Kick", 0, 16777215, "", 0, 0), ws::readout("snare", "Snare", 0, 16777215, "", 0, 0),
        ws::readout("clap", "Clap", 0, 16777215, "", 0, 0), ws::readout("ch", "Closed Hat", 0, 16777215, "", 0, 0),
        ws::readout("oh", "Open Hat", 0, 16777215, "", 0, 0), ws::readout("cym", "Cymbal", 0, 16777215, "", 0, 0),
        ws::readout("m1", "Model 1", 0, 16777215, "", 0, 0), ws::readout("m2", "Model 2", 0, 16777215, "", 0, 0)};
    // One track's readout value (see `readouts`); plain arithmetic, no allocation.
    static float pack_readout(uint32_t step, uint64_t hits, float lfo, uint32_t beat_bits) noexcept {
        const float l = std::isfinite(lfo) ? std::clamp(lfo, -1.f, 1.f) : 0.f;
        const uint32_t q = uint32_t(std::lround((l + 1.f) * 127.f));
        return float((beat_bits & 63u) << 18 | q << 10 | uint32_t(hits & 7u) << 7 | (step & 127u));
    }

    // The kernel's Io view of one process call.
    struct Io {
        ws::Block &b;
        const DrumMachine &m;
        const drum::Pattern *data;
        uint32_t channels;  // trigger/accent output channels (min(8, max_channels))
        float param(uint32_t p, uint32_t frame) const noexcept { return b.param(p).value(0, frame); }
        double beat(uint32_t frame) const noexcept { return m.beats_[frame]; }
        bool reset(uint32_t frame) const noexcept { return frame == m.reset_frame_; }
        const drum::Pattern *pattern() const noexcept { return data; }
        bool trig_override(uint32_t t) const noexcept { return b.in(iTrigs).connected() && b.in(iTrigs).channels() > t; }
        float trig_in(uint32_t t, uint32_t frame) const noexcept { return b.in(iTrigs).value(t, frame); }
        bool out_connected(uint32_t t) const noexcept { return b.out(oTrack0 + t).connected(); }
        float *track_out(uint32_t t) const noexcept { return b.out(oTrack0 + t).ch(0); }
        float *mix_l() const noexcept { return b.out(oMixL).ch(0); }
        float *mix_r() const noexcept { return b.out(oMixR).ch(0); }
        float *full_l() const noexcept { return b.out(oFullL).ch(0); }
        float *full_r() const noexcept { return b.out(oFullR).ch(0); }
        float *trig_out(uint32_t t) const noexcept { return t < channels ? b.out(oTrigs).ch(t) : nullptr; }
        float *accent_out(uint32_t t) const noexcept { return t < channels ? b.out(oAccents).ch(t) : nullptr; }
    };

    drum::Machine machine;
    wsbeat::BeatClock clock;
    ws::Schmitt reset_in;
    bool reset_high = false;
    uint32_t out_channels = 8, reset_frame_ = UINT32_MAX;
    double rate = 48000;
    uint64_t instance_seed = 0;
    std::array<double, 4096> beats_{};

    void prepare(const ws::Setup &s) {
        rate = s.sample_rate();
        instance_seed = s.config.seed;
        out_channels = std::min<uint32_t>(s.max_channels(), drum::kTracks);
        machine.prepare(rate, instance_seed);
    }
    void reset() {
        clock.reset();
        reset_in = ws::Schmitt{};
        reset_high = false;
        machine.reset();
    }
    void process(ws::Block &b) {
        const uint32_t n = std::min<uint32_t>(b.frames(), uint32_t(beats_.size()));
        for (uint32_t k = 0; k < oTrigs; ++k) { b.out(k).set_channels(1); b.out(k).mark_constant(false); }
        b.out(oTrigs).set_channels(out_channels); b.out(oTrigs).mark_constant(false);
        b.out(oAccents).set_channels(out_channels); b.out(oAccents).mark_constant(false);
        // Beat position per frame from the shared beat clock (clock cable, else the transport).
        const bool clocked = b.in(iClock).connected();
        const auto *t = b.transport();
        reset_frame_ = UINT32_MAX;
        for (uint32_t i = 0; i < n; ++i) {
            const bool high = reset_in.process(b.in(iReset).value(0, i));
            const bool edge = high && !reset_high;
            reset_high = high;
            if (edge && reset_frame_ == UINT32_MAX) reset_frame_ = i;
            const float ppq = float(drum::Machine::index(b.param(drum::pClockPpq).value(0, i), 24));
            beats_[i] = clock.step(clocked, b.in(iClock).value(0, i), edge, std::max(ppq, 1.f), t, i, rate);
        }
        uint32_t serial = 0;
        const auto *data = b.data<drum::Pattern>(0, serial);
        Io io{b, *this, data, out_channels};
        machine.process(io, n);
        publish(b, data, n, clocked || (t && (t->flags & WS2_PLAYING) && t->bpm > 0));
    }
    // The pane's per-track readouts: step playing, hit count, LFO value, and the beat count.
    void publish(ws::Block &b, const drum::Pattern *data, uint32_t n, bool running) const noexcept {
        auto r = b.readouts();
        if (!r.size()) return;
        const double beat = n && std::isfinite(beats_[n - 1]) ? std::max(beats_[n - 1], 0.0) : 0.0;
        const uint32_t whole = uint32_t(uint64_t(beat) & 4095u);
        const uint32_t frac = std::min(uint32_t((beat - std::floor(beat)) * 64.0), 63u);
        const uint32_t last = n ? n - 1 : 0;
        for (uint32_t t = 0; t < drum::kTracks; ++t) {
            const auto &s = machine.seq(t);
            const auto v = drum::track_view(data, t);
            const uint32_t step = running && s.started && s.next > 0 ? uint32_t(uint64_t(s.next - 1) % v.length) + 1 : 0;
            const uint32_t base = drum::kTrackBase[t];
            const float depth = std::clamp(drum::Machine::finite_or(b.param(base + drum::cLfoDepth).value(0, last), 0.f), -1.f, 1.f);
            const uint32_t rate = drum::Machine::index(b.param(base + drum::cLfoRate).value(0, last), 11);
            const float lfo = depth != 0.f ? drum::Machine::lfo_value(beat, rate) * depth : 0.f;
            const uint32_t beat_bits = t == 0 ? whole : t == 1 ? whole >> 6 : t == 2 ? frac : 0;
            r.set(t, pack_readout(step, machine.played(t), lfo, beat_bits));
        }
    }

    // Portable state v1: the beat clock and each track's step position (voices restart silent).
    static bool put64(ws::Writer w, uint64_t v) { return w.u32(uint32_t(v)) && w.u32(uint32_t(v >> 32)); }
    static bool get64(ws::Reader r, uint64_t &v) {
        uint32_t lo, hi;
        if (!r.u32(lo) || !r.u32(hi)) return false;
        v = uint64_t(lo) | (uint64_t(hi) << 32);
        return true;
    }
    static bool putd(ws::Writer w, double d) { uint64_t v; std::memcpy(&v, &d, 8); return put64(w, v); }
    static bool getd(ws::Reader r, double &d) { uint64_t v; if (!get64(r, v)) return false; std::memcpy(&d, &v, 8); return true; }
    int save_state(ws::Writer w) {
        const auto c = clock.save();
        bool ok = w.u32(1) && putd(w, c.base) && putd(w, c.beat) && putd(w, c.origin) && putd(w, c.held_fraction) &&
                  putd(w, c.samples_per_beat) && put64(w, c.since) && put64(w, c.period) && put64(w, c.edges) &&
                  w.u32(c.flags) && w.u32(reset_high ? 1u : 0u);
        for (uint32_t t = 0; t < drum::kTracks; ++t) {
            const auto &s = machine.seq(t);
            ok = ok && put64(w, uint64_t(s.next)) && putd(w, s.last_pos) && w.u32(s.speed) && w.u32(s.started ? 1u : 0u);
        }
        return ok ? WS2_OK : WS2_CAPACITY;
    }
    int load_state(ws::Reader r) {
        uint32_t version = 0, high = 0;
        if (!r.u32(version)) return WS2_INVALID;
        if (version != 1) return WS2_UNSUPPORTED;
        wsbeat::BeatClock::State c{};
        if (!getd(r, c.base) || !getd(r, c.beat) || !getd(r, c.origin) || !getd(r, c.held_fraction) ||
            !getd(r, c.samples_per_beat) || !get64(r, c.since) || !get64(r, c.period) || !get64(r, c.edges) ||
            !r.u32(c.flags) || !r.u32(high) || high > 1)
            return WS2_INVALID;
        drum::TrackSeq staged[drum::kTracks];
        for (auto &s : staged) {
            uint64_t next = 0; uint32_t started = 0;
            if (!get64(r, next) || !getd(r, s.last_pos) || !r.u32(s.speed) || !r.u32(started) ||
                next > (UINT64_C(1) << 62) || !std::isfinite(s.last_pos) || s.speed >= drum::kSpeedCount || started > 1)
                return WS2_INVALID;
            s.next = int64_t(next);
            s.started = started != 0;
        }
        wsbeat::BeatClock staged_clock;
        if (!staged_clock.restore(c)) return WS2_INVALID;
        clock = staged_clock;
        for (uint32_t t = 0; t < drum::kTracks; ++t) machine.seq(t) = staged[t];
        reset_high = high != 0;
        reset_in = ws::Schmitt{};
        if (reset_high) reset_in.process(1.f);
        return WS2_OK;
    }
};

}  // namespace wsmod

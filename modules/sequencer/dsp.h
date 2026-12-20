// SPDX-License-Identifier: GPL-3.0-only
// Sequencer: the thin SDK adapter around the plain kernel in dsp/sequencer.h. Original code.
// Contract: notes/items/sequencer.md "Contract" and README.md.
#pragma once
#include "wirescape_sdk.h"
#include <wirescape/beat_clock.h>
#include "dsp/sequencer.h"
#include "sequencer_wire.h"
#include <array>
#include <cstddef>
#include <cstring>

namespace wsmod {

namespace seq_slot {
using seqk::Pattern;
using seqk::Step;
using seqk::Track;
inline constexpr std::array step_fields{
    ws::data_field<WS2_F_ENUM, uint32_t>("kind", "Kind", offsetof(Step, kind), ws::data_options(seqk::kKindOptions, 0)),
    ws::data_field<WS2_F_I32, int32_t[5]>("keys", "Keys", offsetof(Step, keys), ws::data_range(0, 127, 60)),
    ws::data_field<WS2_F_U8, uint8_t>("key_count", "Key count", offsetof(Step, key_count), ws::data_range(1, 5, 1)),
    ws::data_field<WS2_F_F32, float>("velocity", "Velocity", offsetof(Step, velocity), ws::data_range(0, 1, .8)),
    ws::data_field<WS2_F_U8, uint8_t>("gate", "Gate", offsetof(Step, gate), ws::data_range(1, 100, 50)),
    ws::data_field<WS2_F_U8, uint8_t>("chance", "Chance", offsetof(Step, chance), ws::data_range(0, 100, 100)),
    ws::data_field<WS2_F_ENUM, uint32_t>("condition", "Condition", offsetof(Step, condition), ws::data_options(seqk::kConditionOptions, 0)),
    ws::data_field<WS2_F_U8, uint8_t>("cond_a", "Condition A", offsetof(Step, cond_a), ws::data_range(1, 8, 1)),
    ws::data_field<WS2_F_U8, uint8_t>("cond_b", "Condition B", offsetof(Step, cond_b), ws::data_range(1, 8, 1)),
    ws::data_field<WS2_F_F32, float>("mod1", "Mod 1", offsetof(Step, mod1), ws::data_range(0, 1, 0)),
    ws::data_field<WS2_F_F32, float>("mod2", "Mod 2", offsetof(Step, mod2), ws::data_range(0, 1, 0)),
};
constexpr size_t track_offset(uint32_t t) { return offsetof(Pattern, tracks) + t * sizeof(Track); }
// Four fields per track after `format` (index 0): length, speed, count, steps (length field = count).
#define SEQ_TRACK_FIELDS(t, name)                                                                                 \
    ws::data_field<WS2_F_U32, uint32_t>(name "_length", "Track " #t " length",                                     \
        track_offset(t - 1) + offsetof(Track, length), ws::data_range(1, 64, 16)),                                 \
    ws::data_field<WS2_F_ENUM, uint32_t>(name "_speed", "Track " #t " speed",                                      \
        track_offset(t - 1) + offsetof(Track, speed), ws::data_options(seqk::kSpeedOptions, seqk::k16)),           \
    ws::data_field<WS2_F_U32, uint32_t>(name "_count", "Track " #t " step count",                                  \
        track_offset(t - 1) + offsetof(Track, count), ws::data_range(0, 64, 0)),                                   \
    ws::data_field<WS2_F_RECORD, Step[64]>(name "_steps", "Track " #t " steps",                                    \
        track_offset(t - 1) + offsetof(Track, steps), ws::data_record(step_fields, 4 * (t - 1) + 3))
inline constexpr std::array pattern_fields{
    ws::data_field<WS2_F_U32, uint32_t>("format", "Format", offsetof(Pattern, format), ws::data_range(1, 1, 1)),
    SEQ_TRACK_FIELDS(1, "t1"), SEQ_TRACK_FIELDS(2, "t2"), SEQ_TRACK_FIELDS(3, "t3"), SEQ_TRACK_FIELDS(4, "t4")};
#undef SEQ_TRACK_FIELDS
}  // namespace seq_slot

struct Sequencer {
    static constexpr ws::Info info{"essentials.sequencer", "Sequencer", 1};
    enum In : uint32_t { iClock, iReset, iRun, iPattern };
    enum Param : uint32_t { pRun, pReset, pSwing, pClockPpq, pTrack0 = 4, pUseInput = 12 };
    static constexpr uint32_t kPerTrack = 5;  // pitch, gate, velocity, mod1, mod2
    static constexpr std::array inputs{
        ws::port("clock", "Clock", WS2_GATE, WS2_FIRST),
        ws::port("reset", "Reset", WS2_TRIGGER, WS2_FIRST),
        ws::port("run", "Run", WS2_GATE, WS2_FIRST),
        ws::port("pattern_in", "Pattern In", WS2_EV_MESSAGE, WS2_POLY, 0, nullptr, WS2_EVENT)};
#define SEQ_TRACK_OUTS(t)                                                       \
    ws::port("t" #t "_pitch", "T" #t " Pitch", WS2_PITCH),                      \
    ws::port("t" #t "_gate", "T" #t " Gate", WS2_GATE),                         \
    ws::port("t" #t "_velocity", "T" #t " Velocity", WS2_CV_UNI),               \
    ws::port("t" #t "_mod1", "T" #t " Mod 1", WS2_CV_UNI),                      \
    ws::port("t" #t "_mod2", "T" #t " Mod 2", WS2_CV_UNI)
    static constexpr std::array outputs{SEQ_TRACK_OUTS(1), SEQ_TRACK_OUTS(2), SEQ_TRACK_OUTS(3), SEQ_TRACK_OUTS(4)};
#undef SEQ_TRACK_OUTS
    static constexpr uint32_t kToggle = WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE;
#define SEQ_TRACK_PARAMS(t)                                                                                    \
    ws::param("t" #t "_on", "T" #t " On", 0, 1, 1, "", kToggle, WS2_LINEAR, pTrack0 + 2 * (t - 1), 4, 1),       \
    ws::param("t" #t "_mute", "T" #t " Mute", 0, 1, 0, "", kToggle, WS2_LINEAR, pTrack0 + 2 * (t - 1) + 1, 4, 1)
    static constexpr std::array params{
        ws::param("run", "Run", 0, 1, 1, "", kToggle, WS2_LINEAR, pRun, 4, 1),
        ws::param("reset", "Reset", 0, 1, 0, "", kToggle, WS2_LINEAR, pReset, 4, 1),
        ws::param("swing", "Swing", 50, 75, 50, "%", WS2_AUTOMATABLE | WS2_MODULATABLE, WS2_LINEAR, pSwing),
        ws::param("clock_ppq", "Clock PPQ", 1, 24, 4, "", WS2_STEPPED | WS2_AUTOMATABLE, WS2_LINEAR, pClockPpq, 4, 1),
        SEQ_TRACK_PARAMS(1), SEQ_TRACK_PARAMS(2), SEQ_TRACK_PARAMS(3), SEQ_TRACK_PARAMS(4),
        ws::param("use_input", "Play Input", 0, 1, 1, "", kToggle, WS2_LINEAR, pUseInput, 4, 1)};
#undef SEQ_TRACK_PARAMS
    static constexpr std::array data_slots{
        ws::data_slot<seqk::Pattern>("pattern", "Pattern", seq_slot::pattern_fields)};
    // Readouts: the playhead per track, which pattern plays (0 saved, 1 Pattern In), Pattern In edit count.
    static constexpr std::array readouts{
        ws::readout("t1_step", "T1 Step", -1, 63, "", 0, 0), ws::readout("t2_step", "T2 Step", -1, 63, "", 0, 0),
        ws::readout("t3_step", "T3 Step", -1, 63, "", 0, 0), ws::readout("t4_step", "T4 Step", -1, 63, "", 0, 0),
        ws::readout("source", "Source", 0, 1, "", 0, 0),
        ws::readout("input_serial", "Input edits", 0, 16777215, "", 0, 0)};

    static constexpr uint32_t kChunk = 256;
    seqk::Sequencer kernel;
    seqwire::Receiver receiver;
    wsbeat::BeatClock clock;
    ws::Schmitt reset_in, run_in;
    bool reset_high = false, reset_param_high = false;
    double rate = 48000;
    uint32_t max_channels = 16;
    std::array<double, kChunk> beats{};

    void prepare(const ws::Setup &s) {
        rate = s.sample_rate();
        max_channels = s.max_channels();
        kernel.prepare(rate, s.config.seed);
    }
    void reset() {
        clock.reset();
        reset_in = ws::Schmitt{};
        run_in = ws::Schmitt{};
        reset_high = reset_param_high = false;
        kernel.reset();
    }
    static bool high(float v) noexcept { return std::isfinite(v) && v > .5f; }

    void process(ws::Block &b) {
        uint32_t serial = 0;
        const auto *slot = b.data<seqk::Pattern>(0, serial);
        for (const auto &e : b.events())
            if (e.port == iPattern && e.type == WS2_MESSAGE && e.message_kind == WS2_MSG_BYTES)
                receiver.feed(e.data, e.bytes, slot);
        const bool from_input = receiver.active() && high(b.param(pUseInput).value(0, 0));
        const seqk::Pattern *pattern = from_input ? &receiver.pattern() : slot;

        seqk::Controls c;
        const bool run_patched = b.in(iRun).connected();
        c.run = high(b.param(pRun).value(0, 0)) && (!run_patched || run_in.process(b.in(iRun).value(0, 0)));
        c.swing = b.param(pSwing).value(0, 0);
        for (uint32_t t = 0; t < seqk::kTracks; ++t)
            c.swing_offset[t] = from_input && receiver.swing(t) ? float(receiver.swing(t)) - 50.f : 0.f;
        for (uint32_t t = 0; t < seqk::kTracks; ++t) {
            c.on[t] = high(b.param(pTrack0 + 2 * t).value(0, 0));
            c.mute[t] = high(b.param(pTrack0 + 2 * t + 1).value(0, 0));
        }
        const bool clocked = b.in(iClock).connected();
        const auto *tr = b.transport();
        const bool host_playing = tr && (tr->flags & WS2_PLAYING) && tr->bpm > 0;
        const float ppq = std::clamp(std::round(std::isfinite(b.param(pClockPpq).value(0, 0))
                                                    ? b.param(pClockPpq).value(0, 0) : 4.f), 1.f, 24.f);

        seqk::Outputs o;
        const uint32_t max_ch = max_channels;
        for (uint32_t done = 0; done < b.frames();) {
            const uint32_t n = std::min<uint32_t>(kChunk, b.frames() - done);
            uint32_t reset_frame = UINT32_MAX;
            for (uint32_t i = 0; i < n; ++i) {
                const uint32_t f = done + i;
                const bool hi = reset_in.process(b.in(iReset).value(0, f));
                const bool hp = high(b.param(pReset).value(0, f));
                const bool edge = (hi && !reset_high) || (hp && !reset_param_high);
                reset_high = hi;
                reset_param_high = hp;
                if (edge && reset_frame == UINT32_MAX) reset_frame = i;
                beats[i] = clock.step(clocked, b.in(iClock).value(0, f), edge, ppq, tr, f, rate);
            }
            c.advancing = clocked ? !clock.held() : host_playing;
            for (uint32_t t = 0; t < seqk::kTracks; ++t) {
                const uint32_t base = t * kPerTrack;
                for (uint32_t k = 0; k < seqk::kKeys; ++k) {
                    o.pitch[t][k] = offset(b.out(base).ch(k), done);
                    o.gate[t][k] = offset(b.out(base + 1).ch(k), done);
                    o.velocity[t][k] = offset(b.out(base + 2).ch(k), done);
                }
                o.mod1[t] = offset(b.out(base + 3).ch(0), done);
                o.mod2[t] = offset(b.out(base + 4).ch(0), done);
            }
            kernel.process(pattern, c, beats.data(), reset_frame, n, o);
            done += n;
        }
        for (uint32_t t = 0; t < seqk::kTracks; ++t) {
            const uint32_t base = t * kPerTrack, ch = std::min(o.channels[t], max_ch);
            for (uint32_t k = 0; k < 5; ++k) {
                b.out(base + k).set_channels(k < 3 ? ch : 1);
                b.out(base + k).mark_constant(false);
            }
        }
        auto r = b.readouts();
        for (uint32_t t = 0; t < seqk::kTracks; ++t) r.set(t, o.step[t]);
        r.set(4, from_input ? 1.f : 0.f);
        r.set(5, float(receiver.serial() & 0xffffffu));
    }
    static float *offset(float *p, uint32_t done) noexcept { return p ? p + done : nullptr; }

    // Portable state v2 (v1 still loads): beat clock, reset latches, each track's step pointer, and the Pattern In pattern
    // (so an edit that rebuilds the graph keeps playing what the cable sent), then (v2) Pattern In's swing per track.
    static bool put64(ws::Writer w, uint64_t v) { return w.u32(uint32_t(v)) && w.u32(uint32_t(v >> 32)); }
    static bool get64(ws::Reader r, uint64_t &v) {
        uint32_t lo, hi;
        if (!r.u32(lo) || !r.u32(hi)) return false;
        v = uint64_t(lo) | (uint64_t(hi) << 32);
        return true;
    }
    static bool putd(ws::Writer w, double d) { uint64_t v; std::memcpy(&v, &d, 8); return put64(w, v); }
    static bool getd(ws::Reader r, double &d) { uint64_t v; if (!get64(r, v)) return false; std::memcpy(&d, &v, 8); return true; }
    int save_state(ws::Writer w) const {
        const auto s = clock.save();
        bool ok = w.u32(2) && putd(w, s.base) && putd(w, s.beat) && putd(w, s.origin) && putd(w, s.held_fraction) &&
                  putd(w, s.samples_per_beat) && put64(w, s.since) && put64(w, s.period) && put64(w, s.edges) &&
                  w.u32(s.flags) && w.u32((reset_high ? 1u : 0u) | (reset_param_high ? 2u : 0u));
        for (uint32_t t = 0; t < seqk::kTracks; ++t) {
            const auto p = kernel.pointer(t);
            ok = ok && put64(w, uint64_t(p.next)) && putd(w, p.last_pos) && w.u32(p.speed) &&
                 w.u32((p.started ? 1u : 0u) | (p.on ? 2u : 0u));
        }
        ok = ok && w.u32(receiver.active() ? 1u : 0u);
        if (ok && receiver.active()) {
            const auto *bytes = reinterpret_cast<const uint8_t *>(&receiver.pattern());
            for (size_t i = 0; ok && i < sizeof(seqk::Pattern); i += 4) {
                uint32_t v;
                std::memcpy(&v, bytes + i, 4);
                ok = w.u32(v);
            }
        }
        // v2: the swing Pattern In asked for, one byte per track.
        ok = ok && w.u32(uint32_t(receiver.swing(0)) | uint32_t(receiver.swing(1)) << 8 |
                         uint32_t(receiver.swing(2)) << 16 | uint32_t(receiver.swing(3)) << 24);
        return ok ? WS2_OK : WS2_CAPACITY;
    }
    int load_state(ws::Reader r) {
        uint32_t version = 0, latches = 0, has_input = 0;
        if (!r.u32(version)) return WS2_INVALID;
        if (version != 1 && version != 2) return WS2_UNSUPPORTED;
        wsbeat::BeatClock::State s{};
        if (!getd(r, s.base) || !getd(r, s.beat) || !getd(r, s.origin) || !getd(r, s.held_fraction) ||
            !getd(r, s.samples_per_beat) || !get64(r, s.since) || !get64(r, s.period) || !get64(r, s.edges) ||
            !r.u32(s.flags) || !r.u32(latches) || latches > 3)
            return WS2_INVALID;
        std::array<seqk::TrackPointer, seqk::kTracks> ptr{};
        for (auto &p : ptr) {
            uint64_t next = 0;
            uint32_t flags = 0;
            if (!get64(r, next) || !getd(r, p.last_pos) || !r.u32(p.speed) || !r.u32(flags) ||
                next > (UINT64_C(1) << 62) || !std::isfinite(p.last_pos) || p.speed >= seqk::kSpeedCount || flags > 3)
                return WS2_INVALID;
            p.next = int64_t(next);
            p.started = flags & 1u;
            p.on = (flags & 2u) != 0;
        }
        if (!r.u32(has_input) || has_input > 1) return WS2_INVALID;
        static_assert(sizeof(seqk::Pattern) % 4 == 0);
        seqk::Pattern staged{};
        if (has_input) {
            auto *bytes = reinterpret_cast<uint8_t *>(&staged);
            for (size_t i = 0; i < sizeof(staged); i += 4) {
                uint32_t v;
                if (!r.u32(v)) return WS2_INVALID;
                std::memcpy(bytes + i, &v, 4);
            }
        }
        uint32_t swing = 0;
        if (version >= 2 && !r.u32(swing)) return WS2_INVALID;
        wsbeat::BeatClock staged_clock;
        if (!staged_clock.restore(s)) return WS2_INVALID;
        clock = staged_clock;
        for (uint32_t t = 0; t < seqk::kTracks; ++t) kernel.set_pointer(t, ptr[t]);
        reset_high = latches & 1u;
        reset_param_high = (latches & 2u) != 0;
        reset_in = ws::Schmitt{};
        if (reset_high) reset_in.process(1.f);
        receiver.clear();
        if (has_input) receiver.install(staged);
        for (uint32_t t = 0; t < seqk::kTracks; ++t) receiver.set_swing(t, uint8_t(swing >> (8 * t)));
        return WS2_OK;
    }
};

}  // namespace wsmod

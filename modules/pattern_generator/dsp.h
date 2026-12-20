// SPDX-License-Identifier: GPL-3.0-only
// Pattern Generator: the thin SDK adapter around the plain kernel in dsp/generator.h. Original code.
// Contract: notes/items/sequence-generator.md "Contract" and README.md. It sends the Sequencer wire format
// (../sequencer/sequencer_wire.h) as message events on its `pattern` output.
#pragma once
#include "wirescape_sdk.h"
#include "dsp/generator.h"
#include "../sequencer/sequencer_wire.h"
#include <array>
#include <cmath>
#include <cstring>

namespace wsmod {

struct PatternGenerator {
    static constexpr ws::Info info{"essentials.pattern_generator", "Pattern Generator", 1};
    enum In : uint32_t { iEvolve, iReset };
    enum Out : uint32_t { oPattern };
    enum Param : uint32_t {
        pStyle, pVariant, pDensity, pMutate, pSeed, pEvolve, pEvery, pFills, pShuffle, pKey, pScale, pOctave, pLane4,
        pLength, pSend, kParams
    };
    static constexpr uint32_t kMod = WS2_AUTOMATABLE | WS2_MODULATABLE;
    static constexpr uint32_t kStep = WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE;
    static constexpr std::array inputs{ws::port("evolve", "Evolve", WS2_TRIGGER, WS2_FIRST),
                                       ws::port("reset", "Reset", WS2_TRIGGER, WS2_FIRST)};
    static constexpr std::array outputs{
        ws::port("pattern", "Pattern", WS2_EV_MESSAGE, WS2_POLY, 0, nullptr, WS2_EVENT)};
    static constexpr std::array params{
        ws::param("style", "Style", 0, float(pgk::kStyleCount - 1), 0, "", kStep, WS2_LINEAR, pStyle, 4, 1),
        ws::param("variant", "Variant", 1, 3, 1, "", kStep, WS2_LINEAR, pVariant, 4, 1),
        ws::param("density", "Density", 0, 100, 50, "%", kMod, WS2_LINEAR, pDensity),
        ws::param("mutate", "Mutate", 0, 100, 0, "%", kMod, WS2_LINEAR, pMutate),
        ws::param("seed", "Seed", 0, float(pgk::kMaxSeed), 1, "", kStep, WS2_LINEAR, pSeed, 4, 1),
        ws::param("evolve", "Evolve", 0, 100, 0, "%", kMod, WS2_LINEAR, pEvolve),
        ws::param("every", "Every", 0, 4, 2, "", kStep, WS2_LINEAR, pEvery, 4, 1),
        ws::param("fills", "Fills", 0, 100, 50, "%", kMod, WS2_LINEAR, pFills),
        ws::param("shuffle", "Shuffle", 0, 200, 100, "%", kMod, WS2_LINEAR, pShuffle),
        ws::param("key", "Key", 0, 11, 9, "", kStep, WS2_LINEAR, pKey, 4, 1),
        ws::param("scale", "Scale", 0, float(pgk::kScaleCount - 1), 0, "", kStep, WS2_LINEAR, pScale, 4, 1),
        ws::param("octave", "Octave", 1, 4, 2, "", kStep, WS2_LINEAR, pOctave, 4, 1),
        ws::param("lane4", "Lane 4", 0, 1, 0, "", kStep, WS2_LINEAR, pLane4, 4, 1),
        ws::param("length", "Length", 0, 3, 0, "", kStep, WS2_LINEAR, pLength, 4, 1),
        ws::param("send", "Send", 0, 1, 0, "", kStep, WS2_LINEAR, pSend, 4, 1)};
    // Preview pages for the pane (Contract "Readouts"): whole numbers below 2^24.
    static constexpr std::array readouts{
        ws::readout("page", "Page", 0, 16777215, "", 0, 0), ws::readout("d1", "D1", 0, 16777215, "", 0, 0),
        ws::readout("d2", "D2", 0, 16777215, "", 0, 0),     ws::readout("d3", "D3", 0, 16777215, "", 0, 0),
        ws::readout("d4", "D4", 0, 16777215, "", 0, 0),     ws::readout("d5", "D5", 0, 16777215, "", 0, 0),
        ws::readout("d6", "D6", 0, 16777215, "", 0, 0),     ws::readout("play", "Play", 0, 16777215, "", 0, 0)};

    static constexpr uint32_t kFullAbove = 32;  // more changed rows than this: send the whole pattern

    pgk::Generator gen;
    pgk::Settings last{};
    seqk::Pattern sent{}, next{};
    uint8_t sent_swing[pgk::kLanes]{}, next_swing[pgk::kLanes]{};
    double rate = 48000;
    uint32_t transfer = 0, page = 0, page_frames = 0, seed = 1;
    int64_t last_phrase = INT64_MIN;
    bool have_sent = false, need_full = true, was_connected = false, send_high = false, built = false, dirty = false;
    bool evolve_high = false, reset_high = false;  // Schmitt has no getter: mirror its output
    ws::Schmitt evolve_in, reset_in;

    void prepare(const ws::Setup &s) {
        rate = s.sample_rate() > 0 ? s.sample_rate() : 48000;
        gen.reset(seed);
    }
    void reset() {
        evolve_in = ws::Schmitt{};
        reset_in = ws::Schmitt{};
        send_high = evolve_high = reset_high = false;
        last_phrase = INT64_MIN;
        need_full = true;
    }

    static float val(const ws::Block &b, uint32_t p) noexcept {
        const float v = b.param(p).value(0, 0);
        return std::isfinite(v) ? v : 0.f;
    }
    static uint32_t ival(const ws::Block &b, uint32_t p) noexcept {
        return uint32_t(std::max(0.f, std::round(val(b, p))));
    }
    // Continuous knobs are read in 1 % steps, so a slow LFO does not resend every block.
    static float pct(const ws::Block &b, uint32_t p, float hi) noexcept {
        return std::clamp(std::round(val(b, p)), 0.f, hi) / 100.f;
    }
    pgk::Settings settings(const ws::Block &b) const noexcept {
        pgk::Settings s;
        s.style = ival(b, pStyle); s.variant = ival(b, pVariant);
        s.density = pct(b, pDensity, 100); s.mutate = pct(b, pMutate, 100); s.evolve = pct(b, pEvolve, 100);
        s.fills = pct(b, pFills, 100); s.shuffle = pct(b, pShuffle, 200);
        s.key = ival(b, pKey); s.scale = ival(b, pScale); s.octave = ival(b, pOctave);
        s.lane4 = ival(b, pLane4); s.length = ival(b, pLength);
        return s.sane();
    }

    void process(ws::Block &b) {
        const uint32_t n = b.frames();
        // Seed: a new seed starts a new set of dice at generation 0.
        const uint32_t want_seed = std::min<uint32_t>(ival(b, pSeed), pgk::kMaxSeed);
        bool changed = false;
        if (want_seed != seed) { seed = want_seed; gen.reset(seed); changed = true; }
        const pgk::Settings s = settings(b);
        // Triggers: reset, then evolve, then the bar clock.
        changed |= s != last;
        bool reset_edge = false, evolve_edge = false;
        for (uint32_t f = 0; f < n; ++f) {
            const bool r = reset_in.process(b.in(iReset).value(0, f));
            const bool e = evolve_in.process(b.in(iEvolve).value(0, f));
            reset_edge |= r && !reset_high;
            evolve_edge |= e && !evolve_high;
            reset_high = r;
            evolve_high = e;
        }
        if (reset_edge) { gen.reset(seed); changed = true; }
        if (evolve_edge) { gen.evolve(s.evolve); changed = true; }
        const auto *tr = b.transport();
        const bool playing = tr && (tr->flags & WS2_PLAYING) && tr->bpm > 0 && std::isfinite(tr->beat);
        if (playing) {
            // Acts a 32nd before the phrase line, so the change is in place when the bar starts.
            const double bars = double(pgk::kEveryBars[std::min<uint32_t>(ival(b, pEvery), 4)]);
            const double end_beat = tr->beat + double(n) * tr->bpm / 60. / rate;
            const int64_t phrase = int64_t(std::floor((end_beat + .125) / (4. * bars)));
            if (last_phrase != INT64_MIN && phrase > last_phrase && s.evolve > 0) { gen.evolve(s.evolve); changed = true; }
            last_phrase = phrase;
        }
        // Send button, connection edge.
        const bool send = val(b, pSend) > .5f;
        if (send && !send_high) need_full = true;
        send_high = send;
        const bool connected = b.out(oPattern).connected();
        if (connected && !was_connected) need_full = true;
        was_connected = connected;

        if (changed || !built) {
            gen.build(s, next, next_swing);
            last = s;
            built = dirty = true;
        }
        if (connected && (dirty || need_full || !have_sent)) emit_changes(b);
        write_readouts(b, tr, playing);
    }

    void emit_changes(ws::Block &b) {
        bool ok = true;
        auto push = [&](const uint8_t *m, uint32_t size) {
            ws2_event e{};
            e.struct_size = sizeof(e);
            e.type = WS2_MESSAGE;
            e.port = oPattern;
            e.offset = 0;
            e.message_kind = WS2_MSG_BYTES;
            e.bytes = size;
            e.data = m;
            ok = ok && b.emit(oPattern, e);
        };
        uint32_t rows = 0;
        bool tracks_differ = false;
        if (have_sent && !need_full) {
            for (uint32_t t = 0; t < seqk::kTracks; ++t) {
                const auto &a = sent.tracks[t], &c = next.tracks[t];
                tracks_differ |= a.length != c.length || a.speed != c.speed;
                for (uint32_t i = 0; i < seqk::kSteps; ++i)
                    rows += std::memcmp(&a.steps[i], &c.steps[i], sizeof(seqk::Step)) != 0;
            }
        }
        if (!have_sent || need_full || rows > kFullAbove) {
            seqwire::encode_pattern(next, ++transfer, push);
        } else {
            for (uint32_t t = 0; t < seqk::kTracks; ++t) {
                const auto &a = sent.tracks[t], &c = next.tracks[t];
                if (tracks_differ && (a.length != c.length || a.speed != c.speed))
                    seqwire::encode_track(t, c.length, c.speed, push);
                for (uint32_t i = 0; i < seqk::kSteps; ++i)
                    if (std::memcmp(&a.steps[i], &c.steps[i], sizeof(seqk::Step)) != 0)
                        seqwire::encode_step(t, i, c.steps[i], push);
            }
        }
        if (!have_sent || need_full || std::memcmp(sent_swing, next_swing, sizeof(sent_swing)) != 0)
            seqwire::encode_swing(next_swing, push);
        if (ok) {
            std::memcpy(&sent, &next, sizeof(sent));
            std::memcpy(sent_swing, next_swing, sizeof(sent_swing));
            have_sent = true;
            need_full = dirty = false;
        } else {
            need_full = true;  // the event budget was full: the whole pattern again next block
        }
    }

    void write_readouts(ws::Block &b, const ws2_transport *tr, bool playing) {
        auto r = b.readouts();
        // The pages that exist (chunks of 16 steps per lane), one page per 50 ms.
        uint32_t chunks[pgk::kLanes], total = 0;
        for (uint32_t l = 0; l < pgk::kLanes; ++l) {
            chunks[l] = (seqk::Sequencer::length_of(&next, l) + 15) / 16;
            total += chunks[l];
        }
        page_frames += b.frames();
        if (page_frames >= uint32_t(rate * .05)) { page_frames = 0; ++page; }
        uint32_t k = total ? page % total : 0, lane = 0;
        while (lane < pgk::kLanes - 1 && k >= chunks[lane]) k -= chunks[lane++];
        const uint32_t len = seqk::Sequencer::length_of(&next, lane);
        const uint32_t speed = seqk::Sequencer::speed_of(&next, lane);
        const uint32_t head = (lane * 4 + k) | ((len - 1) << 4) | (speed << 10) | ((gen.generation() & 0x7ffu) << 13);
        r.set(0, float(head));
        uint32_t bits[6]{};
        for (uint32_t i = 0; i < 16; ++i) {
            const uint32_t code = pgk::Generator::preview(next, last, lane, k * 16 + i) & 0x1ffu;
            const uint32_t at = i * 9;
            for (uint32_t bit = 0; bit < 9; ++bit)
                if (code & (1u << bit)) bits[(at + bit) / 24] |= 1u << ((at + bit) % 24);
        }
        for (uint32_t j = 0; j < 6; ++j) r.set(1 + j, float(bits[j]));
        // Where each lane is, from the host beat (the Sequencer plays the same positions when it follows the host).
        uint32_t play = 0;
        if (playing) {
            for (uint32_t l = 0; l < pgk::kLanes; ++l) {
                const double spb = seqk::kStepsPerBeat[seqk::Sequencer::speed_of(&next, l)];
                const uint32_t L = seqk::Sequencer::length_of(&next, l);
                const double pos = std::max(0., tr->beat) * spb;
                play |= (uint32_t(int64_t(std::floor(pos)) % int64_t(L)) & 63u) << (6 * l);
            }
        } else {
            play = 0xffffffu;  // all 63s: stopped
        }
        r.set(7, float(play));
    }

    // Portable state v1: seed, generation, dice, last phrase, latches.
    int save_state(ws::Writer w) const {
        bool ok = w.u32(1) && w.u32(gen.seed()) && w.u32(gen.generation()) &&
                  w.u32(uint32_t(uint64_t(last_phrase))) && w.u32(uint32_t(uint64_t(last_phrase) >> 32)) &&
                  w.u32((send_high ? 1u : 0u) | (evolve_high ? 2u : 0u) | (reset_high ? 4u : 0u));
        for (uint32_t l = 0; ok && l < pgk::kLanes; ++l)
            for (uint32_t i = 0; ok && i < pgk::kMaxSteps; ++i) ok = w.u32(gen.dice()[l][i]);
        return ok ? WS2_OK : WS2_CAPACITY;
    }
    int load_state(ws::Reader r) {
        uint32_t version = 0, sd = 0, g = 0, lo = 0, hi = 0, latches = 0;
        if (!r.u32(version)) return WS2_INVALID;
        if (version != 1) return WS2_UNSUPPORTED;
        if (!r.u32(sd) || !r.u32(g) || !r.u32(lo) || !r.u32(hi) || !r.u32(latches) || latches > 7 || sd > pgk::kMaxSeed)
            return WS2_INVALID;
        uint32_t d[pgk::kLanes][pgk::kMaxSteps];
        for (auto &lane : d)
            for (auto &x : lane)
                if (!r.u32(x)) return WS2_INVALID;
        if (!gen.restore(sd, g, d)) return WS2_INVALID;
        seed = sd;
        last_phrase = int64_t(uint64_t(lo) | uint64_t(hi) << 32);
        send_high = latches & 1u;
        evolve_in = ws::Schmitt{};
        reset_in = ws::Schmitt{};
        evolve_high = (latches & 2u) != 0;
        reset_high = (latches & 4u) != 0;
        if (evolve_high) evolve_in.process(1.f);
        if (reset_high) reset_in.process(1.f);
        built = false;
        need_full = true;  // a rebuilt graph: its Sequencer gets the whole pattern again
        have_sent = false;
        return WS2_OK;
    }
};

}  // namespace wsmod

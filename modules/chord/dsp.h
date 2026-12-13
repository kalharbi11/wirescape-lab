// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Qt and cppcheck may define emit as a macro; restore the caller's definition.
#ifdef emit
#pragma push_macro("emit")
#undef emit
#define CHORD_RESTORE_EMIT
#endif
#include "wirescape_sdk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace chord {

struct Chord {
    static constexpr ws::Info info{"essentials.chord", "Chord", 1};
    static constexpr std::array inputs{ws::port("notes", "Notes", WS2_EV_NOTES, WS2_POLY, 0, nullptr, WS2_EVENT)};
    static constexpr std::array outputs{ws::port("notes", "Notes", WS2_EV_NOTES, WS2_POLY, 0, nullptr, WS2_EVENT)};
    static constexpr uint32_t kStepped = WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE;
    static constexpr std::array params{
        ws::param("enable1", "Enable 1", 0, 1, 1, "", kStepped, WS2_LINEAR, 0, 4, 1),
        ws::param("shift1", "Shift 1", -24, 24, 4, "st", kStepped, WS2_LINEAR, 1, 4, 1),
        ws::param("enable2", "Enable 2", 0, 1, 1, "", kStepped, WS2_LINEAR, 2, 4, 1),
        ws::param("shift2", "Shift 2", -24, 24, 7, "st", kStepped, WS2_LINEAR, 3, 4, 1),
        ws::param("enable3", "Enable 3", 0, 1, 0, "", kStepped, WS2_LINEAR, 4, 4, 1),
        ws::param("shift3", "Shift 3", -24, 24, 12, "st", kStepped, WS2_LINEAR, 5, 4, 1),
        ws::param("enable4", "Enable 4", 0, 1, 0, "", kStepped, WS2_LINEAR, 6, 4, 1),
        ws::param("shift4", "Shift 4", -24, 24, -12, "st", kStepped, WS2_LINEAR, 7, 4, 1),
        // Appended (chord-ui). Defaults keep mode 0 (Shifts), so old patches play exactly as before.
        ws::param("mode", "Mode", 0, 2, 0, "", kStepped, WS2_LINEAR, 8, 4, 1),
        ws::param("c0", "C", 0, 15, 1, "", kStepped, WS2_LINEAR, 9, 4, 1),
        ws::param("c1", "C\xE2\x99\xAF", 0, 15, 0, "", kStepped, WS2_LINEAR, 10, 4, 1),
        ws::param("c2", "D", 0, 15, 2, "", kStepped, WS2_LINEAR, 11, 4, 1),
        ws::param("c3", "E\xE2\x99\xAD", 0, 15, 0, "", kStepped, WS2_LINEAR, 12, 4, 1),
        ws::param("c4", "E", 0, 15, 2, "", kStepped, WS2_LINEAR, 13, 4, 1),
        ws::param("c5", "F", 0, 15, 1, "", kStepped, WS2_LINEAR, 14, 4, 1),
        ws::param("c6", "F\xE2\x99\xAF", 0, 15, 0, "", kStepped, WS2_LINEAR, 15, 4, 1),
        ws::param("c7", "G", 0, 15, 1, "", kStepped, WS2_LINEAR, 16, 4, 1),
        ws::param("c8", "A\xE2\x99\xAD", 0, 15, 0, "", kStepped, WS2_LINEAR, 17, 4, 1),
        ws::param("c9", "A", 0, 15, 2, "", kStepped, WS2_LINEAR, 18, 4, 1),
        ws::param("c10", "B\xE2\x99\xAD", 0, 15, 0, "", kStepped, WS2_LINEAR, 19, 4, 1),
        ws::param("c11", "B", 0, 15, 3, "", kStepped, WS2_LINEAR, 20, 4, 1),
        ws::param("inversion", "Inversion", 0, 3, 0, "", kStepped, WS2_LINEAR, 21, 4, 1),
        ws::param("voicing", "Voicing", 0, 3, 0, "", kStepped, WS2_LINEAR, 22, 4, 1),
        ws::param("octave", "Octave", -2, 2, 0, "", kStepped, WS2_LINEAR, 23, 4, 1),
        ws::param("key", "Key", 0, 11, 0, "", kStepped, WS2_LINEAR, 24, 4, 1),
        ws::param("scale", "Scale", 0, 12, 1, "", kStepped, WS2_LINEAR, 25, 4, 1),
        ws::param("size", "Size", 0, 1, 0, "", kStepped, WS2_LINEAR, 26, 4, 1)};
    enum : uint32_t { kMode = 8, kC0 = 9, kInversion = 21, kVoicing = 22, kOctave = 23, kKey = 24, kScale = 25, kSize = 26 };
    // 0029 readouts, written at the end of every process(). The pane rebuilds the chord from these and the params.
    static constexpr std::array readouts{
        ws::readout("root", "Root", -1, 127, "", 0, 0),        // root of the latest accepted chord (snapped in mode 2), -1 none
        ws::readout("quality", "Chord", 0, 15, "", 0, 0),      // mode 1: the c value used; 0 in modes 0 and 2
        ws::readout("held", "Held", 0, 16, "", 2, 0),          // active input activations
        ws::readout("count", "Count", 0, 16777215, "", 0, 0)}; // +1 per accepted chord, wraps at 2^24

    // Chord qualities in apps/studio/src/groove/chords.ts QUALITIES order; c = 1..15 selects entry c - 1.
    struct Quality {
        uint32_t n;
        int intervals[5];
    };
    static constexpr std::array<Quality, 15> qualities{{{3, {0, 4, 7}},      {3, {0, 3, 7}},       {3, {0, 3, 6}},
                                                        {3, {0, 4, 8}},      {3, {0, 2, 7}},       {3, {0, 5, 7}},
                                                        {2, {0, 7}},         {4, {0, 4, 7, 11}},   {4, {0, 3, 7, 10}},
                                                        {4, {0, 4, 7, 10}},  {4, {0, 3, 6, 10}},   {4, {0, 4, 7, 9}},
                                                        {4, {0, 3, 7, 9}},   {4, {0, 4, 7, 14}},   {5, {0, 3, 7, 10, 14}}}};
    // Scale masks (bit k = k semitones above the key), the Quantizer `scale` enum 0..12 (no Custom).
    static constexpr std::array<uint16_t, 13> scale_masks{
        0xFFF, 0xAB5, 0x5AD, 0x9AD, 0x6AD, 0x5AB, 0xAD5, 0x6B5, 0x56B, 0x295, 0x4A9, 0x4E9, 0x555};

    static constexpr uint32_t kActivations = 16, kNotes = 5, kPending = 80, kSeqMask = (1u << 20) - 1;
    struct Voice {
        int key = 0;
        int32_t id = -1;
    };
    struct Activation {
        bool used = false;
        uint32_t source = 0;
        int32_t channel = 0, input_id = -1, key = 0;
        uint64_t order = 0;
        uint32_t count = 0;
        std::array<Voice, kNotes> voices{};
    };
    std::array<Activation, kActivations> active{};
    std::array<ws2_event, kPending> pending{};
    uint32_t pending_count = 0, tag = 0, seq = 0;
    uint64_t order = 0;
    int last_root = -1;
    uint32_t last_quality = 0, chords = 0;

    // Control-side adapter supplies a unique graph instance number as four LE bytes.
    // Without it, a fan-in of two Chord instances could alias note identities.
    bool prepare(const ws::Setup &s) {
        if (!s.config.data || s.config.bytes != 4) return false;
        tag = uint32_t(s.config.data[0]) | (uint32_t(s.config.data[1]) << 8) | (uint32_t(s.config.data[2]) << 16) |
              (uint32_t(s.config.data[3]) << 24);
        tag &= 2047u;
        return true;
    }
    void reset() {
        active = {};
        pending = {};
        pending_count = 0;
        seq = 0;
        order = 0;
        last_root = -1;
        last_quality = 0;
        chords = 0;
    }
    uint32_t active_voice_count() const {
        uint32_t n = 0;
        for (const auto &a : active)
            if (a.used) n += a.count;
        return n;
    }
    bool reserved(int32_t id) const {
        for (const auto &a : active)
            if (a.used)
                for (uint32_t i = 0; i < a.count; ++i)
                    if (a.voices[i].id == id) return true;
        for (uint32_t i = 0; i < pending_count; ++i)
            if (pending[i].note_id == id) return true;
        return false;
    }
    int32_t next_id() {
        // At most 160 active or queued identities can be reserved. No unbounded search.
        for (uint32_t i = 0; i < 2 * kPending + 1; ++i) {
            seq = (seq + 1) & kSeqMask;
            const auto id = static_cast<int32_t>((tag << 20) | seq);
            if (!reserved(id)) return id;
        }
        return -1;
    }
    static ws2_event outbound(const ws2_event &input, const Voice &voice, uint32_t type) {
        auto e = input;
        e.struct_size = sizeof(e);
        e.port = 0;
        e.type = type;
        e.key = voice.key;
        e.note_id = voice.id;
        e.value = type == WS2_NOTE_ON ? input.value : 0.f;
        e.ump_words = 0;
        e.bytes = 0;
        e.data = nullptr;
        return e;
    }
    void flush(const ws::Block &b) {
        uint32_t keep = 0;
        for (uint32_t i = 0; i < pending_count; ++i) {
            auto e = pending[i];
            e.offset = 0;
            if (!b.emit(0, e)) pending[keep++] = e;
        }
        pending_count = keep;
    }
    void release(const ws::Block &b, Activation &a, const ws2_event &cause) {
        for (uint32_t i = 0; i < a.count; ++i) {
            const auto e = outbound(cause, a.voices[i], WS2_NOTE_OFF);
            // Override the NOTE_OFF's identity with the activation's exact source/channel.
            auto off = e;
            off.source_id = a.source;
            off.channel = a.channel;
            if (!b.emit(0, off) && pending_count < kPending) pending[pending_count++] = off;
        }
        a = {};
    }
    Activation *find(const ws2_event &e) {
        Activation *match = nullptr;
        for (auto &a : active) {
            if (!a.used || a.source != e.source_id || a.channel != e.channel) continue;
            if (e.note_id >= 0 && a.input_id == e.note_id) return &a;
            if (e.note_id < 0 && a.input_id < 0 && a.key == e.key && (!match || a.order > match->order)) match = &a;
        }
        return e.note_id < 0 ? match : nullptr;
    }
    void note_on(const ws::Block &b, const ws2_event &e) {
        if (e.key < 0 || e.key > 127 || e.channel < 0 || e.channel > 15) return;
        if (e.note_id >= 0)
            if (auto *prior = find(e)) release(b, *prior, e);

        int keys[kNotes]{e.key};
        uint32_t count = 1;
        int root = e.key;
        uint32_t quality = 0;
        const int mode = stepped(b, kMode, e.offset, 0, 2);
        if (mode == 0) {
            for (uint32_t i = 0; i < 4; ++i) {
                if (b.param(2 * i).value(0, e.offset) < 0.5f) continue;
                const int delta =
                    std::clamp(static_cast<int>(std::lround(b.param(2 * i + 1).value(0, e.offset))), -24, 24);
                const int key = e.key + delta;
                if (key >= 0 && key <= 127) keys[count++] = key;
            }
        } else {
            count = build_chord(b, e, mode, keys, root, quality);
        }
        // Every accepted attack reserves future release space, even if the engine
        // subsequently refuses several NOTE_ON events in this chord.
        if (pending_count + active_voice_count() + count > kPending) return;
        Activation *slot = nullptr;
        for (auto &a : active)
            if (!a.used) {
                slot = &a;
                break;
            }
        if (!slot) return;
        Activation a{};
        a.used = true;
        a.source = e.source_id;
        a.channel = e.channel;
        a.input_id = e.note_id;
        a.key = e.key;
        a.order = ++order;
        for (uint32_t i = 0; i < count; ++i) {
            const int32_t id = next_id();
            if (id < 0) break;
            const auto out = outbound(e, {keys[i], id}, WS2_NOTE_ON);
            if (b.emit(0, out)) a.voices[a.count++] = {keys[i], id};
        }
        if (a.count) {
            *slot = a;
            last_root = root;
            last_quality = quality;
            chords = (chords + 1) & 0xFFFFFFu;
        }
    }
    static int stepped(const ws::Block &b, uint32_t slot, uint32_t offset, int lo, int hi) {
        return std::clamp(static_cast<int>(std::lround(b.param(slot).value(0, offset))), lo, hi);
    }
    // chords.ts snapKey: nearest scale note, the one below on a tie. `mask` is absolute (bit p = pitch class p).
    static bool in_scale(int k, uint32_t mask) { return (mask >> (k % 12)) & 1u; }
    static int snap_key(int k, uint32_t mask) {
        if (in_scale(k, mask)) return k;
        for (int d = 1; d < 12; ++d) {
            if (k - d >= 0 && in_scale(k - d, mask)) return k - d;
            if (k + d <= 127 && in_scale(k + d, mask)) return k + d;
        }
        return k;
    }
    // chords.ts degreeStep(k, 2): the second scale note above k, or -1 past 127.
    static int third_above(int k, uint32_t mask) {
        for (int n = 2; n > 0;) {
            if (++k > 127) return -1;
            if (in_scale(k, mask)) --n;
        }
        return k;
    }
    static void sort_small(int *v, uint32_t n) {
        for (uint32_t i = 1; i < n; ++i)
            for (uint32_t j = i; j > 0 && v[j] < v[j - 1]; --j) std::swap(v[j], v[j - 1]);
    }
    // Modes 1 and 2 (mirrored by apps/studio/src/theory/chordVoicing.ts): offsets, inversion, voicing, octave.
    uint32_t build_chord(const ws::Block &b, const ws2_event &e, int mode, int (&keys)[kNotes], int &root,
                         uint32_t &quality) const {
        int offs[kNotes]{0};
        uint32_t n = 1;
        root = e.key;
        quality = 0;
        if (mode == 1) {
            quality = static_cast<uint32_t>(stepped(b, kC0 + uint32_t(e.key % 12), e.offset, 0, 15));
            if (quality) {
                const auto &q = qualities[quality - 1];
                n = q.n;
                for (uint32_t i = 0; i < n; ++i) offs[i] = q.intervals[i];
            }
        } else {
            const int key = stepped(b, kKey, e.offset, 0, 11);
            const uint32_t rel = scale_masks[size_t(stepped(b, kScale, e.offset, 0, 12))];
            uint32_t mask = 0;
            for (int p = 0; p < 12; ++p)
                if ((rel >> ((p - key + 12) % 12)) & 1u) mask |= 1u << p;
            root = snap_key(e.key, mask);
            const uint32_t want = stepped(b, kSize, e.offset, 0, 1) ? 4u : 3u;
            for (int k = root; n < want;) {
                k = third_above(k, mask);
                if (k < 0) break;
                offs[n++] = k - root;
            }
        }
        const uint32_t inversion = std::min<uint32_t>(uint32_t(stepped(b, kInversion, e.offset, 0, 3)), n - 1);
        for (uint32_t i = 0; i < inversion; ++i) {
            offs[0] += 12;
            sort_small(offs, n);
        }
        switch (stepped(b, kVoicing, e.offset, 0, 3)) {
        case 1: // Drop 2
            if (n >= 3) offs[n - 2] -= 12;
            break;
        case 2: // Spread
            offs[0] -= 12;
            break;
        case 3: // Open
            if (n > 1) offs[1] += 12;
            if (n > 3) offs[3] += 12;
            break;
        default: break;
        }
        sort_small(offs, n);
        const int shift = 12 * stepped(b, kOctave, e.offset, -2, 2);
        uint32_t count = 0;
        for (uint32_t i = 0; i < n; ++i) {
            const int k = root + offs[i] + shift;
            if (k >= 0 && k <= 127) keys[count++] = k;
        }
        return count;
    }
    void other(const ws::Block &b, const ws2_event &e) {
        if (e.type == WS2_NOTE_OFF) {
            if (auto *a = find(e)) release(b, *a, e);
        } else if (e.type == WS2_NOTE_CHOKE) {
            for (auto &a : active)
                if (a.used && (e.source_id == UINT32_MAX || a.source == e.source_id)) release(b, a, e);
        } else if (e.type == WS2_NOTE_EXPRESSION) {
            if (e.note_id < 0) {
                // Channel-wide expression keeps source/channel and anonymous ID.
                auto out = e;
                out.port = 0;
                b.emit(0, out);
            } else if (const auto *a = find(e)) {
                for (uint32_t i = 0; i < a->count; ++i) {
                    auto out = e;
                    out.port = 0;
                    out.note_id = a->voices[i].id;
                    out.key = a->voices[i].key;
                    b.emit(0, out);
                }
            }
        }
    }
    void process(ws::Block &b) {
        b.out(0).set_channels(0);
        flush(b);
        const auto events = b.events_in(0);
        auto it = events.begin(), end = events.end();
        while (it && it != end) {
            const auto *last = it + 1;
            while (last != end && last->offset == it->offset) ++last;
            // Release/express before new attacks at the same sample offset.
            for (auto *p = it; p != last; ++p)
                if (p->type != WS2_NOTE_ON) other(b, *p);
            for (auto *p = it; p != last; ++p)
                if (p->type == WS2_NOTE_ON) note_on(b, *p);
            it = last;
        }
        uint32_t held = 0;
        for (const auto &a : active) held += a.used ? 1u : 0u;
        auto r = b.readouts();
        r.set(0, static_cast<float>(last_root));
        r.set(1, static_cast<float>(last_quality));
        r.set(2, static_cast<float>(held));
        r.set(3, static_cast<float>(chords));
    }
    int save_state(ws::Writer w) { return w.u32(1) ? WS2_OK : WS2_CAPACITY; }
    int load_state(ws::Reader r) {
        uint32_t version = 0;
        if (!r.u32(version)) return WS2_INVALID;
        if (version != 1) return WS2_UNSUPPORTED;
        reset(); // Active notes and pending releases are transient; never resurrect.
        return WS2_OK;
    }
};

} // namespace chord
#ifdef CHORD_RESTORE_EMIT
#pragma pop_macro("emit")
#undef CHORD_RESTORE_EMIT
#endif

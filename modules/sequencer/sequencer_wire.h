// SPDX-License-Identifier: GPL-3.0-only
// Sequencer wire format v1: pattern edits sent to the Sequencer's Pattern In input over a cable.
// Plain C++17 + std only, so a generator module (or any sender) can include it. Original code.
//
// Each edit is one message event (WS2_EV_MESSAGE port, message_kind WS2_MSG_BYTES), at most
// kMaxMessage (1472) bytes. Every message starts with an 8-byte header:
//   bytes 0-3  magic "WSQ1"      bytes 4  version (1)      bytes 5  op      bytes 6-7  0
// Ops (all integers little-endian):
//   kBegin   u32 transfer id, u32 total bytes (= sizeof(seqk::Pattern))   starts a whole-pattern transfer
//   kChunk   u32 transfer id, u32 offset, then the bytes                    in order, offset = bytes so far
//   kEnd     u32 transfer id                                                complete: the pattern plays now
//   kStep    u8 track, u8 row, u16 0, then one seqk::Step (48 bytes)        one row
//   kTrack   u8 track, u8 0, u16 0, u32 length, u32 speed                   a track's length and speed
//   kRelease (no body)                                                     back to the saved pattern
//   kSwing   u8 swing[4] (50..75 %, 0 = no opinion), one per track         added 2026-12-20, still v1: an older
//            receiver rejects the unknown op and plays its own swing. While the input plays, a track's swing is
//            clamp(knob + swing - 50, 50, 75). kRelease clears it.
// The pattern bytes are seqk::Pattern exactly as the `pattern` data slot stores it (the same bytes Studio's
// setData sends). kStep/kTrack edit the input pattern; the first one starts from the saved pattern.
// Values out of range are clamped by the kernel at play time, as for the slot.
#pragma once
#include "dsp/sequencer.h"
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace seqwire {

inline constexpr uint32_t kVersion = 1, kHeader = 8, kMaxMessage = 1472;
inline constexpr uint32_t kChunkData = kMaxMessage - kHeader - 8;
enum Op : uint8_t { kBegin = 1, kChunk = 2, kEnd = 3, kStep = 4, kTrack = 5, kRelease = 6, kSwing = 7 };
static_assert(sizeof(seqk::Step) == 48 && sizeof(seqk::Pattern) == 4 + 4 * (12 + 64 * 48),
              "the wire carries the slot layout; changing it needs a new wire version");

inline void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = uint8_t(v >> (8 * i)); }
inline uint32_t get32(const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
inline uint32_t header(uint8_t *m, Op op) {
    m[0] = 'W'; m[1] = 'S'; m[2] = 'Q'; m[3] = '1'; m[4] = uint8_t(kVersion); m[5] = op; m[6] = m[7] = 0;
    return kHeader;
}

// ----------------------------------------------------------------------------------- sender side
// Calls send(const uint8_t *bytes, uint32_t size) once per message, in order. Whole pattern: 11 messages.
template<class Send> void encode_pattern(const seqk::Pattern &p, uint32_t transfer, Send &&send) {
    uint8_t m[kMaxMessage];
    uint32_t n = header(m, kBegin);
    put32(m + n, transfer); put32(m + n + 4, uint32_t(sizeof(p)));
    send(static_cast<const uint8_t *>(m), n + 8);
    const auto *bytes = reinterpret_cast<const uint8_t *>(&p);
    for (uint32_t off = 0; off < sizeof(p); off += kChunkData) {
        const uint32_t len = std::min<uint32_t>(kChunkData, uint32_t(sizeof(p)) - off);
        n = header(m, kChunk);
        put32(m + n, transfer); put32(m + n + 4, off);
        std::memcpy(m + n + 8, bytes + off, len);
        send(static_cast<const uint8_t *>(m), n + 8 + len);
    }
    n = header(m, kEnd);
    put32(m + n, transfer);
    send(static_cast<const uint8_t *>(m), n + 4);
}
template<class Send> void encode_step(uint32_t track, uint32_t row, const seqk::Step &s, Send &&send) {
    uint8_t m[kHeader + 4 + sizeof(seqk::Step)];
    const uint32_t n = header(m, kStep);
    m[n] = uint8_t(track); m[n + 1] = uint8_t(row); m[n + 2] = m[n + 3] = 0;
    std::memcpy(m + n + 4, &s, sizeof(s));
    send(static_cast<const uint8_t *>(m), uint32_t(sizeof(m)));
}
template<class Send> void encode_track(uint32_t track, uint32_t length, uint32_t speed, Send &&send) {
    uint8_t m[kHeader + 12];
    const uint32_t n = header(m, kTrack);
    m[n] = uint8_t(track); m[n + 1] = m[n + 2] = m[n + 3] = 0;
    put32(m + n + 4, length); put32(m + n + 8, speed);
    send(static_cast<const uint8_t *>(m), uint32_t(sizeof(m)));
}
template<class Send> void encode_swing(const uint8_t (&swing)[seqk::kTracks], Send &&send) {
    uint8_t m[kHeader + seqk::kTracks];
    const uint32_t n = header(m, kSwing);
    for (uint32_t t = 0; t < seqk::kTracks; ++t) m[n + t] = swing[t];
    send(static_cast<const uint8_t *>(m), uint32_t(sizeof(m)));
}
template<class Send> void encode_release(Send &&send) {
    uint8_t m[kHeader];
    send(static_cast<const uint8_t *>(m), header(m, kRelease));
}

// ----------------------------------------------------------------------------------- receiver side
// Render-safe: fixed storage, no allocation. `base` is the saved pattern (may be null = empty).
class Receiver {
public:
    // Returns true when the playing input pattern changed.
    bool feed(const uint8_t *m, uint32_t size, const seqk::Pattern *base) noexcept {
        if (!m || size < kHeader || m[0] != 'W' || m[1] != 'S' || m[2] != 'Q' || m[3] != '1' || m[4] != kVersion)
            return reject();
        const uint8_t *body = m + kHeader;
        const uint32_t len = size - kHeader;
        switch (m[5]) {
            case kBegin:
                if (len < 8 || get32(body + 4) != sizeof(seqk::Pattern)) return reject();
                transfer_ = get32(body); received_ = 0; receiving_ = true;
                return false;
            case kChunk: {
                if (!receiving_ || len < 8 || get32(body) != transfer_ || get32(body + 4) != received_) return abort();
                const uint32_t n = len - 8;
                if (n > sizeof(seqk::Pattern) - received_) return abort();
                std::memcpy(reinterpret_cast<uint8_t *>(&staging_) + received_, body + 8, n);
                received_ += n;
                return false;
            }
            case kEnd:
                if (!receiving_ || len < 4 || get32(body) != transfer_ || received_ != sizeof(seqk::Pattern)) return abort();
                receiving_ = false;
                std::memcpy(&input_, &staging_, sizeof(input_));
                return applied();
            case kStep: {
                if (len < 4 + sizeof(seqk::Step) || body[0] >= seqk::kTracks || body[1] >= seqk::kSteps) return reject();
                begin_edit(base);
                auto &t = input_.tracks[body[0]];
                std::memcpy(&t.steps[body[1]], body + 4, sizeof(seqk::Step));
                // Rows below a written row must exist: rows past the old count were rests, keep them so.
                if (t.count < uint32_t(body[1]) + 1) {
                    for (uint32_t i = std::min(t.count, seqk::kSteps); i < body[1]; ++i) t.steps[i] = seqk::Step{};
                    t.count = uint32_t(body[1]) + 1;
                }
                return applied();
            }
            case kTrack:
                if (len < 12 || body[0] >= seqk::kTracks) return reject();
                begin_edit(base);
                input_.tracks[body[0]].length = get32(body + 4);
                input_.tracks[body[0]].speed = get32(body + 8);
                return applied();
            case kSwing:
                if (len < seqk::kTracks) return reject();
                for (uint32_t t = 0; t < seqk::kTracks; ++t)
                    swing_[t] = body[t] == 0 ? 0 : std::min<uint8_t>(75, std::max<uint8_t>(50, body[t]));
                ++serial_;
                return false;  // the pattern itself did not change
            case kRelease:
                receiving_ = false;
                for (auto &w : swing_) w = 0;
                if (!active_) return false;
                active_ = false;
                ++serial_;
                return true;
            default: return reject();
        }
    }
    bool active() const noexcept { return active_; }
    const seqk::Pattern &pattern() const noexcept { return input_; }
    uint32_t serial() const noexcept { return serial_; }     // +1 per applied edit or release
    uint32_t rejected() const noexcept { return rejected_; }  // malformed messages ignored
    // Swing the sender asked for on track t (50..75 %), 0 = none. Applies only while the input plays.
    uint8_t swing(uint32_t t) const noexcept { return t < seqk::kTracks ? swing_[t] : 0; }
    void set_swing(uint32_t t, uint8_t v) noexcept { if (t < seqk::kTracks) swing_[t] = v == 0 ? 0 : std::min<uint8_t>(75, std::max<uint8_t>(50, v)); }
    void clear() noexcept { active_ = receiving_ = false; received_ = 0; for (auto &w : swing_) w = 0; }
    // For state restore: install a whole input pattern.
    void install(const seqk::Pattern &p) noexcept { std::memcpy(&input_, &p, sizeof(p)); active_ = true; }

private:
    void begin_edit(const seqk::Pattern *base) noexcept {
        if (active_) return;
        if (base) std::memcpy(&input_, base, sizeof(input_));
        else {
            std::memset(&input_, 0, sizeof(input_));
            input_.format = seqk::kFormat;
            for (auto &t : input_.tracks) { t.length = 16; t.speed = seqk::k16; }
        }
    }
    bool applied() noexcept { active_ = true; ++serial_; return true; }
    bool reject() noexcept { ++rejected_; return false; }
    bool abort() noexcept { receiving_ = false; return reject(); }

    seqk::Pattern input_{}, staging_{};
    uint32_t transfer_ = 0, received_ = 0, serial_ = 0, rejected_ = 0;
    uint8_t swing_[seqk::kTracks]{};
    bool receiving_ = false, active_ = false;
};

}  // namespace seqwire

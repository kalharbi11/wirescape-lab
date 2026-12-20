// SPDX-License-Identifier: GPL-3.0-only
// Sequencer kernel tests: dsp/sequencer.h only, no SDK. Timing, gates, ties, chords, conditions, chance,
// swing, speed, run/on/mute, reset, live edits, retrigger, extremes.
#include "../dsp/sequencer.h"
#include "../sequencer_wire.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "sequencer kernel test line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

using namespace seqk;
namespace {
constexpr double kRate = 48000, kBpm = 120;
constexpr double kSixteenth = kRate * 60. / kBpm / 4.;  // 6000 frames

std::unique_ptr<Pattern> empty() {
    auto p = std::make_unique<Pattern>();
    std::memset(p.get(), 0, sizeof(Pattern));
    p->format = kFormat;
    for (auto &t : p->tracks) { t.length = 16; t.speed = k16; t.count = kSteps; }
    return p;
}

struct Rig {
    Sequencer seq;
    Controls c;
    const Pattern *pat = nullptr;
    uint64_t frame = 0;
    double beat_offset = 0;       // added to the transport beat
    bool playing = true;
    int64_t reset_at = -1;        // absolute frame
    std::vector<float> pitch[kTracks][kKeys], gate[kTracks][kKeys], vel[kTracks][kKeys], m1[kTracks], m2[kTracks];
    float readout[kTracks]{};
    uint32_t channels[kTracks]{};
    double frozen = 0;
    explicit Rig(const Pattern *p, uint64_t seed = 1) : pat(p) { seq.prepare(kRate, seed); }
    void go(uint64_t frames, uint32_t block = 64) {
        std::vector<double> beats(block);
        std::vector<float> buf(size_t(kTracks) * (kKeys * 3 + 2) * block);
        for (uint64_t done = 0; done < frames;) {
            const uint32_t n = uint32_t(std::min<uint64_t>(block, frames - done));
            Outputs o;
            float *b = buf.data();
            for (uint32_t t = 0; t < kTracks; ++t) {
                for (uint32_t k = 0; k < kKeys; ++k) { o.pitch[t][k] = b; b += block; o.gate[t][k] = b; b += block; o.velocity[t][k] = b; b += block; }
                o.mod1[t] = b; b += block; o.mod2[t] = b; b += block;
            }
            uint32_t rf = UINT32_MAX;
            for (uint32_t i = 0; i < n; ++i) {
                const uint64_t f = frame + i;
                if (int64_t(f) == reset_at) { rf = i; beat_offset = -double(f) * kBpm / (60. * kRate); }
                if (playing) frozen = double(f) * kBpm / (60. * kRate) + beat_offset;
                beats[i] = frozen;
            }
            c.advancing = playing;
            seq.process(pat, c, beats.data(), rf, n, o);
            for (uint32_t t = 0; t < kTracks; ++t) {
                channels[t] = o.channels[t];
                readout[t] = o.step[t];
                for (uint32_t k = 0; k < kKeys; ++k) {
                    pitch[t][k].insert(pitch[t][k].end(), o.pitch[t][k], o.pitch[t][k] + n);
                    gate[t][k].insert(gate[t][k].end(), o.gate[t][k], o.gate[t][k] + n);
                    vel[t][k].insert(vel[t][k].end(), o.velocity[t][k], o.velocity[t][k] + n);
                }
                m1[t].insert(m1[t].end(), o.mod1[t], o.mod1[t] + n);
                m2[t].insert(m2[t].end(), o.mod2[t], o.mod2[t] + n);
            }
            frame += n; done += n;
        }
    }
};
std::vector<size_t> rises(const std::vector<float> &x, size_t from = 0) {
    std::vector<size_t> e;
    for (size_t i = from; i < x.size(); ++i) if (x[i] > .5f && (i == 0 || x[i - 1] <= .5f)) e.push_back(i);
    return e;
}
std::vector<size_t> falls(const std::vector<float> &x) {
    std::vector<size_t> e;
    for (size_t i = 1; i < x.size(); ++i) if (x[i] <= .5f && x[i - 1] > .5f) e.push_back(i);
    return e;
}
bool near(size_t at, double want, double tol = 1.5) { return std::fabs(double(at) - want) <= tol; }

void empty_pattern_is_silent() {
    Rig r(nullptr);
    r.go(48000);
    for (uint32_t t = 0; t < kTracks; ++t) {
        CHECK(rises(r.gate[t][0]).empty());
        CHECK(r.channels[t] == 1);
    }
    auto p = empty();
    Rig q(p.get());
    q.go(48000);
    CHECK(rises(q.gate[0][0]).empty());
    CHECK(q.readout[0] >= 0);  // the playhead moves even when nothing plays
}

void notes_on_time_pitch_velocity_gate() {
    auto p = empty();
    p->tracks[0].steps[0] = note_step(60, .5f, 50);
    p->tracks[0].steps[2] = note_step(72, 1.f, 25);
    p->tracks[0].steps[5] = note_step(48, .8f, 100);
    Rig r(p.get());
    r.go(uint64_t(kSixteenth * 16));
    const auto up = rises(r.gate[0][0]), down = falls(r.gate[0][0]);
    CHECK(up.size() == 3 && down.size() == 3);
    CHECK(near(up[0], 0) && near(up[1], 2 * kSixteenth) && near(up[2], 5 * kSixteenth));
    CHECK(near(down[0], .5 * kSixteenth) && near(down[1], 2.25 * kSixteenth) && near(down[2], 6 * kSixteenth));
    CHECK(r.pitch[0][0][10] == 0.f && r.vel[0][0][10] == .5f);
    CHECK(r.pitch[0][0][up[1] + 5] == 1.f && r.vel[0][0][up[1] + 5] == 1.f);
    CHECK(r.pitch[0][0][up[2] + 5] == -1.f);
    // Pitch holds after the release.
    CHECK(r.pitch[0][0][down[1] + 100] == 1.f);
    // The pattern loops every 16 steps.
    r.go(uint64_t(kSixteenth * 16));
    CHECK(rises(r.gate[0][0]).size() == 6 && near(rises(r.gate[0][0])[3], 16 * kSixteenth));
}

void ties_extend_and_last_tie_sets_release() {
    auto p = empty();
    p->tracks[0].steps[0] = note_step(64, .8f, 50);
    p->tracks[0].steps[1].kind = kTie; p->tracks[0].steps[1].gate = 100;
    p->tracks[0].steps[2].kind = kTie; p->tracks[0].steps[2].gate = 25;
    Rig r(p.get());
    r.go(uint64_t(kSixteenth * 8));
    const auto up = rises(r.gate[0][0]), down = falls(r.gate[0][0]);
    CHECK(up.size() == 1 && down.size() == 1);
    CHECK(near(down[0], 2.25 * kSixteenth));
}

void legato_retriggers() {
    auto p = empty();
    for (uint32_t i = 0; i < 4; ++i) p->tracks[0].steps[i] = note_step(60 + int(i), .8f, 100);
    Rig r(p.get());
    r.go(uint64_t(kSixteenth * 4.5));
    const auto up = rises(r.gate[0][0]);
    CHECK(up.size() == 4);
    for (uint32_t i = 1; i < 4; ++i) {
        CHECK(near(up[i], i * kSixteenth + 48, 2));        // 1 ms low gap
        CHECK(r.pitch[0][0][size_t(i * kSixteenth) + 1] == float(i) / 12.f);  // pitch moves at once
    }
}

void chords_use_channels() {
    auto p = empty();
    Step s = note_step(60);
    s.key_count = 3; s.keys[1] = 64; s.keys[2] = 67;
    p->tracks[1].steps[0] = s;
    p->tracks[1].steps[4] = note_step(55);
    Rig r(p.get());
    r.go(uint64_t(kSixteenth * 6));
    CHECK(r.channels[1] == 3 && r.channels[0] == 1);
    CHECK(r.gate[1][0][100] == 1.f && r.gate[1][1][100] == 1.f && r.gate[1][2][100] == 1.f);
    CHECK(std::fabs(r.pitch[1][1][100] - 4.f / 12.f) < 1e-6f && std::fabs(r.pitch[1][2][100] - 7.f / 12.f) < 1e-6f);
    const size_t at = size_t(4 * kSixteenth) + 100;
    CHECK(r.gate[1][0][at] == 1.f && r.gate[1][1][at] == 0.f && r.gate[1][2][at] == 0.f);
    CHECK(std::fabs(r.pitch[1][0][at] + 5.f / 12.f) < 1e-6f);
}

void conditions_a_of_b_first() {
    auto p = empty();
    p->tracks[0].length = 4;
    p->tracks[0].steps[0] = note_step(60); p->tracks[0].steps[0].condition = kAOfB;
    p->tracks[0].steps[0].cond_a = 2; p->tracks[0].steps[0].cond_b = 3;
    p->tracks[1].length = 4;
    p->tracks[1].steps[0] = note_step(60); p->tracks[1].steps[0].condition = kFirst;
    p->tracks[2].length = 4;
    p->tracks[2].steps[0] = note_step(60); p->tracks[2].steps[0].condition = kNotFirst;
    Rig r(p.get());
    r.go(uint64_t(kSixteenth * 4 * 7));  // seven loops
    const auto a = rises(r.gate[0][0]);
    CHECK(a.size() == 2 && near(a[0], 4 * kSixteenth) && near(a[1], 16 * kSixteenth));  // loops 1 and 4 (0-based)
    CHECK(rises(r.gate[1][0]).size() == 1);
    CHECK(rises(r.gate[2][0]).size() == 6);
}

void chance_is_repeatable_and_about_right() {
    auto p = empty();
    p->tracks[0].length = 1;
    p->tracks[0].steps[0] = note_step(60, .8f, 50);
    p->tracks[0].steps[0].chance = 30;
    Rig a(p.get(), 99), b(p.get(), 99), c(p.get(), 5);
    const uint64_t frames = uint64_t(kSixteenth * 400);
    a.go(frames); b.go(frames, 37); c.go(frames);
    const auto ra = rises(a.gate[0][0]), rb = rises(b.gate[0][0]), rc = rises(c.gate[0][0]);
    CHECK(ra == rb);                                 // same seed, any block size: same notes
    CHECK(ra.size() > 90 && ra.size() < 150);        // ~120 of 400
    CHECK(ra != rc);
    p->tracks[0].steps[0].chance = 0;
    Rig z(p.get());
    z.go(frames / 4);
    CHECK(rises(z.gate[0][0]).empty());
}

void skipped_note_skips_its_ties_but_updates_mods() {
    auto p = empty();
    p->tracks[0].length = 2;
    p->tracks[0].steps[0] = note_step(60); p->tracks[0].steps[0].chance = 0; p->tracks[0].steps[0].mod1 = .25f;
    p->tracks[0].steps[1].kind = kTie; p->tracks[0].steps[1].gate = 50; p->tracks[0].steps[1].mod1 = .75f;
    Rig r(p.get());
    r.go(uint64_t(kSixteenth * 1.5));
    CHECK(rises(r.gate[0][0]).empty());
    CHECK(r.m1[0][100] == .25f && r.m1[0][size_t(kSixteenth) + 100] == .75f);
}

void swing_and_speed() {
    auto p = empty();
    for (uint32_t i = 0; i < 4; ++i) p->tracks[0].steps[i] = note_step(60);
    p->tracks[1].speed = k8;
    for (uint32_t i = 0; i < 4; ++i) p->tracks[1].steps[i] = note_step(60);
    p->tracks[2].speed = k16T;
    for (uint32_t i = 0; i < 6; ++i) p->tracks[2].steps[i] = note_step(60);
    Rig r(p.get());
    r.c.swing = 75;
    r.go(uint64_t(kSixteenth * 4));
    const auto a = rises(r.gate[0][0]);
    CHECK(a.size() == 4 && near(a[1], 1.5 * kSixteenth) && near(a[2], 2 * kSixteenth) && near(a[3], 3.5 * kSixteenth));
    const auto b = rises(r.gate[1][0]);
    CHECK(b.size() == 2 && near(b[1], 3 * kSixteenth));  // eighths, second one swung by half an eighth
    const auto c = rises(r.gate[2][0]);
    CHECK(c.size() == 6);
}

void run_mute_and_track_on() {
    auto p = empty();
    for (uint32_t i = 0; i < 16; ++i) { p->tracks[0].steps[i] = note_step(60); p->tracks[0].steps[i].mod1 = float(i) / 16.f; }
    Rig r(p.get());
    r.go(uint64_t(kSixteenth * 2));
    r.c.mute[0] = true;
    r.go(uint64_t(kSixteenth * 4));
    CHECK(rises(r.gate[0][0], size_t(kSixteenth * 2)).empty());
    CHECK(r.readout[0] == 5.f);                                 // playhead kept moving
    CHECK(r.m1[0].back() == 1.f / 16.f);                         // mods hold while muted
    r.c.mute[0] = false;
    r.go(uint64_t(kSixteenth * 2));
    CHECK(rises(r.gate[0][0], size_t(kSixteenth * 6)).size() == 2);
    // Track off waits for the bar line (16 sixteenths), then stays silent.
    r.c.on[0] = false;
    r.go(uint64_t(kSixteenth * 16));
    const auto after = rises(r.gate[0][0], size_t(kSixteenth * 8));
    CHECK(after.size() == 8 && near(after.back(), 15 * kSixteenth));
    CHECK(r.readout[0] == -1.f);
    r.c.on[0] = true;
    r.go(uint64_t(kSixteenth * 16));
    CHECK(near(rises(r.gate[0][0], size_t(kSixteenth * 24))[0], 32 * kSixteenth));
    // Run off: immediate silence, the next step after Run comes back plays in time.
    r.c.run = false;
    r.go(uint64_t(kSixteenth * 3.5));
    CHECK(rises(r.gate[0][0], size_t(kSixteenth * 40)).empty());
    r.c.run = true;
    r.go(uint64_t(kSixteenth * 2));
    CHECK(near(rises(r.gate[0][0], size_t(kSixteenth * 43.5))[0], 44 * kSixteenth));
}

void stop_holds_and_reset_restarts() {
    auto p = empty();
    for (uint32_t i = 0; i < 16; ++i) p->tracks[0].steps[i] = note_step(60 + int(i), .8f, 100);
    Rig r(p.get());
    r.go(uint64_t(kSixteenth * 3.5));
    r.playing = false;
    r.go(uint64_t(kSixteenth * 5));
    CHECK(r.gate[0][0].back() == 0.f);
    CHECK(rises(r.gate[0][0], size_t(kSixteenth * 3.6)).empty());
    CHECK(r.readout[0] == 3.f);
    // The host resumes from where it stopped: step 4 plays next.
    r.playing = true;
    r.beat_offset = -5. * .25;  // the frozen transport did not move for 5 sixteenths
    r.go(uint64_t(kSixteenth * 1));
    const auto up = rises(r.gate[0][0], size_t(kSixteenth * 8.5));
    CHECK(up.size() == 1 && near(up[0], 9 * kSixteenth, 2));
    CHECK(std::fabs(r.pitch[0][0][up[0] + 60] - 4.f / 12.f) < 1e-6f);
    // Reset: step 1 at once.
    r.reset_at = int64_t(kSixteenth * 9.6);
    r.go(uint64_t(kSixteenth * 1));
    const auto rs = rises(r.gate[0][0], size_t(kSixteenth * 9.5));
    CHECK(!rs.empty() && near(rs.back(), kSixteenth * 9.6 + 48, 2));  // the held note retriggers
    CHECK(r.pitch[0][0][rs.back() + 1] == 0.f);
}

void live_edit_plays_next_step() {
    auto p = empty();
    Rig r(p.get());
    r.go(uint64_t(kSixteenth * 2.5));
    p->tracks[0].steps[3] = note_step(67);  // edit while playing
    r.go(uint64_t(kSixteenth * 1));
    const auto up = rises(r.gate[0][0]);
    CHECK(up.size() == 1 && near(up[0], 3 * kSixteenth));
    // Shortening a track live keeps playing in range; hidden rows come back when it grows.
    p->tracks[0].length = 2;
    r.go(uint64_t(kSixteenth * 4));
    CHECK(r.readout[0] >= 0 && r.readout[0] < 2);
}

void extremes_and_garbage() {
    auto p = empty();
    std::memset(p.get(), 0xff, sizeof(Pattern));   // every field out of range
    Rig r(p.get());
    r.c.swing = std::numeric_limits<float>::quiet_NaN();
    r.go(uint64_t(kSixteenth * 70));
    for (uint32_t t = 0; t < kTracks; ++t) {
        CHECK(r.channels[t] >= 1 && r.channels[t] <= kKeys);
        for (uint32_t k = 0; k < kKeys; ++k)
            for (float v : r.pitch[t][k]) CHECK(std::isfinite(v) && v >= -5.01f && v <= 5.6f);
        for (float v : r.m1[t]) CHECK(std::isfinite(v) && v >= 0 && v <= 1);
    }
    // A non-finite beat stops and releases.
    Sequencer s;
    s.prepare(kRate, 1);
    auto q = empty();
    q->tracks[0].steps[0] = note_step(60);
    Outputs o;
    float g[64] = {}, pch[64] = {};
    o.gate[0][0] = g; o.pitch[0][0] = pch;
    double beats[64];
    for (auto &b : beats) b = std::numeric_limits<double>::infinity();
    Controls c;
    s.process(q.get(), c, beats, UINT32_MAX, 64, o);
    for (float v : g) CHECK(v == 0.f);
}

// Pattern In's kSwing: a per-track offset on top of the knob, clamped to 50..75 (added 2026-12-20).
void per_track_swing_offset() {
    auto p = empty();
    for (uint32_t t = 0; t < 2; ++t)
        for (uint32_t i = 0; i < 4; ++i) p->tracks[t].steps[i] = note_step(60);
    Rig r(p.get());
    r.c.swing = 50;
    r.c.swing_offset = {25.f, 0.f, 0.f, 0.f};
    r.go(uint64_t(kSixteenth * 4));
    const auto a = rises(r.gate[0][0]), b = rises(r.gate[1][0]);
    CHECK(a.size() == 4 && near(a[1], 1.5 * kSixteenth));   // track 1 swung fully
    CHECK(b.size() == 4 && near(b[1], 1.0 * kSixteenth));   // track 2 straight
    Rig q(p.get());
    q.c.swing = 70;
    q.c.swing_offset = {25.f, -30.f, 0.f, 0.f};             // clamped: 75 and 50
    q.go(uint64_t(kSixteenth * 4));
    CHECK(near(rises(q.gate[0][0])[1], 1.5 * kSixteenth) && near(rises(q.gate[1][0])[1], 1.0 * kSixteenth));
    // The wire op: parsed, clamped, cleared by release; an old-style unknown op is still rejected.
    using namespace seqwire;
    std::vector<std::vector<uint8_t>> msgs;
    auto keep = [&](const uint8_t *m, uint32_t n) { msgs.emplace_back(m, m + n); };
    const uint8_t sw[kTracks] = {58, 0, 99, 40};
    encode_swing(sw, keep);
    auto rx = std::make_unique<Receiver>();
    CHECK(!rx->feed(msgs[0].data(), uint32_t(msgs[0].size()), nullptr));
    CHECK(rx->swing(0) == 58 && rx->swing(1) == 0 && rx->swing(2) == 75 && rx->swing(3) == 50 && rx->rejected() == 0);
    msgs.clear();
    encode_release(keep);
    rx->feed(msgs[0].data(), uint32_t(msgs[0].size()), nullptr);
    CHECK(rx->swing(0) == 0);
    uint8_t unknown[12] = {'W', 'S', 'Q', '1', 1, 99};
    CHECK(!rx->feed(unknown, sizeof(unknown), nullptr) && rx->rejected() == 1);
}

void wire_round_trip() {
    using namespace seqwire;
    auto saved = empty();
    saved->tracks[0].steps[0] = note_step(50);
    auto sent = empty();
    sent->tracks[2].length = 7; sent->tracks[2].speed = k8;
    sent->tracks[2].steps[3] = note_step(72, .3f, 80);
    std::vector<std::vector<uint8_t>> msgs;
    auto keep = [&](const uint8_t *m, uint32_t n) { CHECK(n <= kMaxMessage); msgs.emplace_back(m, m + n); };
    encode_pattern(*sent, 7, keep);
    CHECK(msgs.size() == 2 + (sizeof(Pattern) + kChunkData - 1) / kChunkData);
    auto rx = std::make_unique<Receiver>();
    for (size_t i = 0; i + 1 < msgs.size(); ++i) CHECK(!rx->feed(msgs[i].data(), uint32_t(msgs[i].size()), saved.get()));
    CHECK(!rx->active());                                         // nothing plays before the end
    CHECK(rx->feed(msgs.back().data(), uint32_t(msgs.back().size()), saved.get()));
    CHECK(rx->active() && std::memcmp(&rx->pattern(), sent.get(), sizeof(Pattern)) == 0 && rx->serial() == 1);
    // A step edit, a track edit, then release.
    msgs.clear();
    encode_step(1, 9, note_step(61), keep);
    encode_track(1, 12, k16T, keep);
    CHECK(rx->feed(msgs[0].data(), uint32_t(msgs[0].size()), saved.get()));
    CHECK(rx->feed(msgs[1].data(), uint32_t(msgs[1].size()), saved.get()));
    CHECK(rx->pattern().tracks[1].steps[9].keys[0] == 61 && rx->pattern().tracks[1].count >= 10);
    CHECK(rx->pattern().tracks[1].length == 12 && rx->pattern().tracks[1].speed == k16T);
    CHECK(rx->pattern().tracks[2].steps[3].keys[0] == 72);          // earlier transfer kept
    msgs.clear();
    encode_release(keep);
    CHECK(rx->feed(msgs[0].data(), uint32_t(msgs[0].size()), saved.get()) && !rx->active());
    // The first single edit starts from the saved pattern.
    msgs.clear();
    encode_step(0, 1, note_step(62), keep);
    auto ry = std::make_unique<Receiver>();
    CHECK(ry->feed(msgs[0].data(), uint32_t(msgs[0].size()), saved.get()));
    CHECK(ry->pattern().tracks[0].steps[0].keys[0] == 50 && ry->pattern().tracks[0].steps[1].keys[0] == 62);
    // Garbage, wrong version, out-of-order chunks and a short transfer are ignored.
    msgs.clear();
    encode_pattern(*sent, 9, keep);
    auto rz = std::make_unique<Receiver>();
    uint8_t junk[16] = {'W', 'S', 'Q', '1', 2, kStep};
    CHECK(!rz->feed(junk, sizeof(junk), nullptr) && !rz->feed(nullptr, 0, nullptr) && !rz->feed(junk, 3, nullptr));
    CHECK(!rz->feed(msgs[0].data(), uint32_t(msgs[0].size()), nullptr));
    CHECK(!rz->feed(msgs[2].data(), uint32_t(msgs[2].size()), nullptr));     // chunk 2 before chunk 1
    CHECK(!rz->feed(msgs.back().data(), uint32_t(msgs.back().size()), nullptr));
    CHECK(!rz->active() && rz->rejected() >= 4);
    uint8_t bad_step[8 + 4 + sizeof(Step)] = {'W', 'S', 'Q', '1', 1, kStep, 0, 0, 4, 0};
    CHECK(!rz->feed(bad_step, sizeof(bad_step), nullptr));                   // track 4 does not exist
}
}  // namespace

int main() {
    empty_pattern_is_silent();
    notes_on_time_pitch_velocity_gate();
    ties_extend_and_last_tie_sets_release();
    legato_retriggers();
    chords_use_channels();
    conditions_a_of_b_first();
    chance_is_repeatable_and_about_right();
    skipped_note_skips_its_ties_but_updates_mods();
    swing_and_speed();
    run_mute_and_track_on();
    stop_holds_and_reset_restarts();
    live_edit_plays_next_step();
    extremes_and_garbage();
    wire_round_trip();
    per_track_swing_offset();
    std::puts("sequencer kernel tests passed");
    return 0;
}

// SPDX-License-Identifier: GPL-3.0-only
// essentials.sound_field: the ABI 2 adapter around kernel.h. Contract: README.md.
#pragma once
#include "wirescape_sdk.h"
#include "kernel.h"
#include "recordings.h"

namespace sound_field {
constexpr uint32_t kMod = WS2_MODULATABLE | WS2_AUTOMATABLE;
enum CloudParam : uint32_t { C_X, C_Y, C_REACH, C_SIZE, C_DENSITY, C_PITCH, C_SPREAD, C_LEVEL, C_COUNT };
enum TileParam : uint32_t { T_SOURCE, T_X, T_Y, T_COUNT };
enum Param : uint32_t {
    CLOUD = 0,
    TILE = CLOUD + kClouds * C_COUNT,
    DRIFT = TILE + kTiles * T_COUNT,
    DRIFT_RATE, SCATTER, REVERSE, TONE, SPACE, LEVEL, PLAY, COUNT
};
enum Input : uint32_t { LIVE_L, LIVE_R, RECORD, LEVEL_CV, INPUTS };
// `play`. Tiles is the default because it is what patches saved before this parameter existed did; Studio adds new
// modules with Always.
enum Play : uint32_t { PLAY_OFF, PLAY_TILES, PLAY_ALWAYS };
// What a tile's sound number means. Recordings are append-only, because patches store this number.
constexpr uint32_t kEmpty = 0, kLive = 1, kFirstRecording = 2;
// Recordings are stored with room for their peaks; this brings a fresh field up to the level of the other voices.
constexpr float kRecordingGain = 2.5f;
constexpr float kLastSource = float(kFirstRecording + kRecordingCount - 1);
static_assert(kRecordingCount >= 6, "the default tiles show six recordings");

// clang-format off
#define WS_FIELD_CLOUD(N, X, Y, REACH, SIZE, DENSITY, PITCH, SPREAD, LEVEL_) \
    ws::param("c" #N "_x", "Cloud " #N " X", 0.f, 1.f, X, "", kMod, WS2_LINEAR, (N - 1) * 8 + 0), \
    ws::param("c" #N "_y", "Cloud " #N " Y", 0.f, 1.f, Y, "", kMod, WS2_LINEAR, (N - 1) * 8 + 1), \
    ws::param("c" #N "_reach", "Cloud " #N " Reach", .005f, .5f, REACH, "", kMod, WS2_LOG, (N - 1) * 8 + 2), \
    ws::param("c" #N "_size", "Cloud " #N " Size", .03f, 6.f, SIZE, "s", kMod, WS2_LOG, (N - 1) * 8 + 3), \
    ws::param("c" #N "_density", "Cloud " #N " Density", .25f, 12.f, DENSITY, "", kMod, WS2_LOG, (N - 1) * 8 + 4), \
    ws::param("c" #N "_pitch", "Cloud " #N " Pitch", -24.f, 24.f, PITCH, "st", kMod, WS2_LINEAR, (N - 1) * 8 + 5), \
    ws::param("c" #N "_spread", "Cloud " #N " Spread", 0.f, 1.f, SPREAD, "", kMod, WS2_LINEAR, (N - 1) * 8 + 6), \
    ws::param("c" #N "_level", "Cloud " #N " Level", 0.f, 1.f, LEVEL_, "", kMod, WS2_LINEAR, (N - 1) * 8 + 7)
#define WS_FIELD_TILE(N, SOURCE, X, Y) \
    ws::param("t" #N "_source", "Tile " #N " Sound", 0.f, kLastSource, SOURCE, "", WS2_STEPPED | WS2_AUTOMATABLE, WS2_LINEAR, 29 + N * 3, 4, 1), \
    ws::param("t" #N "_x", "Tile " #N " X", 0.f, 1.f, X, "", kMod, WS2_LINEAR, 30 + N * 3), \
    ws::param("t" #N "_y", "Tile " #N " Y", 0.f, 1.f, Y, "", kMod, WS2_LINEAR, 31 + N * 3)
// clang-format on

class SoundField {
    Field field_;
    LiveTape tape_;
    ws::Schmitt gate_;
    float *space_ = nullptr;
    int16_t *tape_data_ = nullptr;
    FieldSettings settings_{};
    float cv_ = 1, cv_step_ = 1;
    bool cv_primed_ = false;

    static float read(const ws::Block &b, uint32_t id, uint32_t i) noexcept {
        const float v = b.param(id).value(0, i);
        const auto &p = params[id];
        return std::isfinite(v) ? std::clamp(v, p.minimum, p.maximum) : p.initial;
    }
    void read_settings(const ws::Block &b, uint32_t i) noexcept {
        auto &s = settings_;
        const auto play = uint32_t(read(b, PLAY, i) + .5f);
        s.playing = play != PLAY_OFF;
        s.always = play == PLAY_ALWAYS;
        for (uint32_t k = 0; k < kClouds; ++k) {
            const uint32_t at = CLOUD + k * C_COUNT;
            s.clouds[k] = {read(b, at + C_X, i),       read(b, at + C_Y, i),     read(b, at + C_REACH, i),
                           read(b, at + C_SIZE, i),    read(b, at + C_DENSITY, i), read(b, at + C_PITCH, i),
                           read(b, at + C_SPREAD, i),  read(b, at + C_LEVEL, i)};
        }
        for (uint32_t k = 0; k < kTiles; ++k) {
            const uint32_t at = TILE + k * T_COUNT, source = uint32_t(read(b, at + T_SOURCE, i) + .5f);
            auto &t = s.tiles[k];
            t.live = source == kLive;
            // A tape of silence doesn't count as a sound when the clouds look for one.
            t.view = t.live && (!s.always || tape_.audible()) ? tape_.view() : SampleView{};
            if (source >= kFirstRecording && source - kFirstRecording < kRecordingCount) {
                const auto &r = kRecordings[source - kFirstRecording];
                t.view = {r.samples, r.frames, float(r.rate), 1, kRecordingGain};
            }
            t.x = read(b, at + T_X, i);
            t.y = read(b, at + T_Y, i);
        }
        s.drift = read(b, DRIFT, i);
        s.drift_rate = read(b, DRIFT_RATE, i);
        s.scatter = read(b, SCATTER, i);
        s.reverse = read(b, REVERSE, i);
        s.tone = read(b, TONE, i);
        s.space = read(b, SPACE, i);
        s.level = std::pow(10.f, read(b, LEVEL, i) * .05f);
    }
    // A field position and two extra bits in one whole number that a float holds exactly.
    static float pack(float x, float y, uint32_t extra) noexcept {
        const auto q = [](float v) { return uint32_t(std::clamp(v, 0.f, 1.f) * 2047.f + .5f); };
        return float(q(x) | q(y) << 11 | (extra & 3u) << 22);
    }
    // Multiplies the output by Level CV, 0 to 1. Two milliseconds of smoothing keep a gate or a stepped CV from clicking.
    void apply_cv(const ws::Channel &cv, uint32_t frames, float *l, float *r) noexcept {
        for (uint32_t i = 0; i < frames; ++i) {
            const float v = cv.p ? cv[i] : 1.f, target = std::isfinite(v) ? std::clamp(v, 0.f, 1.f) : 1.f;
            if (!cv_primed_) cv_ = target;
            cv_primed_ = true;
            cv_ += cv_step_ * (target - cv_);
            if (std::abs(target - cv_) < 1e-5f) cv_ = target;
            l[i] *= cv_;
            r[i] *= cv_;
        }
    }
    static float finite(float v) noexcept { return std::isfinite(v) ? v : 0.f; }

public:
    static constexpr ws::Info info{"essentials.sound_field", "Sound Field", 1};
    static constexpr std::array inputs{ws::port("live_left", "Live L", WS2_AUDIO, WS2_SUM, 0.f, "live"),
                                       ws::port("live_right", "Live R", WS2_AUDIO, WS2_SUM, 0.f, "live"),
                                       ws::port("record", "Record", WS2_GATE, WS2_SUM, 0.f, nullptr),
                                       ws::port("level_cv", "Level CV", WS2_CV_UNI, WS2_SUM, 1.f, nullptr)};
    static constexpr std::array outputs{ws::port("left", "Out L", WS2_AUDIO, WS2_POLY, 0.f, "stereo"),
                                        ws::port("right", "Out R", WS2_AUDIO, WS2_POLY, 0.f, "stereo")};
    static constexpr std::array params{
        WS_FIELD_CLOUD(1, .22f, .24f, .07f, 2.2f, 4.f, 0.f, .7f, .8f),
        WS_FIELD_CLOUD(2, .60f, .50f, .06f, 3.f, 4.f, -12.f, .5f, .55f),
        WS_FIELD_CLOUD(3, .34f, .80f, .04f, 1.2f, 3.f, 0.f, .8f, 0.f),
        WS_FIELD_CLOUD(4, .80f, .30f, .03f, .4f, 3.f, 0.f, .8f, 0.f),
        WS_FIELD_TILE(1, 2.f, .19f, .20f),
        WS_FIELD_TILE(2, 3.f, .52f, .17f),
        WS_FIELD_TILE(3, 4.f, .82f, .24f),
        WS_FIELD_TILE(4, 5.f, .25f, .53f),
        WS_FIELD_TILE(5, 6.f, .62f, .52f),
        WS_FIELD_TILE(6, 7.f, .30f, .84f),
        WS_FIELD_TILE(7, 1.f, .78f, .84f),
        ws::param("drift", "Drift", 0.f, 1.f, .25f, "", kMod, WS2_LINEAR, 53),
        ws::param("drift_rate", "Drift Rate", .005f, .5f, .03f, "Hz", kMod, WS2_LOG, 54),
        ws::param("scatter", "Scatter", 0.f, 1.f, .25f, "", kMod, WS2_LINEAR, 55),
        ws::param("reverse", "Reverse", 0.f, 1.f, 0.f, "", kMod, WS2_LINEAR, 56),
        ws::param("tone", "Tone", -1.f, 1.f, -.15f, "", kMod, WS2_LINEAR, 57),
        ws::param("space", "Space", 0.f, 1.f, .3f, "", kMod, WS2_LINEAR, 58),
        ws::param("level", "Level", -40.f, 12.f, 0.f, "dB", kMod, WS2_LINEAR, 59),
        ws::param("play", "Play", 0.f, 2.f, float(PLAY_TILES), "", WS2_STEPPED | WS2_AUTOMATABLE, WS2_LINEAR, 60, 4, 1)};
    static_assert(params.size() == COUNT && COUNT == 61);
    // Packed positions for the Studio pane; the layout is in README.md.
    static constexpr float kPacked = 16777215.f;
    static constexpr std::array readouts{
        ws::readout("g1", "Grain 1", 0.f, kPacked, "", 0, 0), ws::readout("g2", "Grain 2", 0.f, kPacked, "", 0, 0),
        ws::readout("g3", "Grain 3", 0.f, kPacked, "", 0, 0), ws::readout("g4", "Grain 4", 0.f, kPacked, "", 0, 0),
        ws::readout("p1", "Cloud 1", 0.f, kPacked, "", 0, 0), ws::readout("p2", "Cloud 2", 0.f, kPacked, "", 0, 0),
        ws::readout("p3", "Cloud 3", 0.f, kPacked, "", 0, 0), ws::readout("p4", "Cloud 4", 0.f, kPacked, "", 0, 0)};

    static ws2_memory memory_requirements(const ws2_config &c) {
        ws2_memory m{};
        m.struct_size = sizeof(m);
        m.alignment = 32;
        m.large_bytes = Field::space_floats(c.sample_rate) * sizeof(float) +
                        size_t(LiveTape::frames_for(c.sample_rate)) * 2 * sizeof(int16_t) + 2 * 32;
        return m;
    }
    bool prepare(const ws::Setup &s) {
        const double rate = s.sample_rate();
        const uint32_t frames = LiveTape::frames_for(rate);
        const size_t tape_bytes = size_t(frames) * 2 * sizeof(int16_t);
        space_ = static_cast<float *>(s.alloc(Field::space_floats(rate) * sizeof(float), 32, WS2_LARGE));
        tape_data_ = static_cast<int16_t *>(s.alloc(tape_bytes, 32, WS2_LARGE));
        if (!space_ || !tape_data_) return false;
        std::memset(tape_data_, 0, tape_bytes);
        tape_.attach(tape_data_, frames, rate);
        field_.prepare(space_, rate, s.config.seed);
        cv_step_ = 1.f - std::exp(float(-1.0 / (.002 * rate)));
        return true;
    }
    void reset() {
        tape_.reset();
        field_.reset();
        gate_.reset();
        cv_primed_ = false;
    }
    void process(ws::Block &b) {
        const auto in_l = b.in(LIVE_L), in_r = b.in(LIVE_R), record = b.in(RECORD);
        const bool live = in_l.connected() || in_r.connected();
        // With nothing patched into Record, a patched live signal is always being recorded.
        const bool always = live && !record.connected();
        auto left = b.out(0), right = b.out(1);
        left.set_channels(1);
        right.set_channels(1);
        left.mark_constant(false);
        right.mark_constant(false);
        float *const l = left.ch(), *const r = right.ch();
        if (!l || !r) return;
        const auto cl = in_l.ch(), cr = in_r.connected() ? in_r.ch() : in_l.ch(), gate = record.ch();
        for (uint32_t at = 0; at < b.frames();) {
            if (field_.until_control() == kChunk) {
                tape_.hold();
                read_settings(b, at);
            }
            const uint32_t n = std::min(field_.until_control(), b.frames() - at);
            for (uint32_t i = at; i < at + n; ++i) {
                const bool open = gate_.process(gate[i]);
                tape_.write(finite(cl[i]), finite(cr[i]), always || (live && open));
            }
            field_.render(settings_, tape_, n, l + at, r + at);
            at += n;
        }
        apply_cv(b.in(LEVEL_CV).ch(), b.frames(), l, r);
        auto out = b.readouts();
        const auto head = uint32_t(std::min(63.f, tape_.head_position() * 64.f));
        for (uint32_t k = 0; k < kClouds; ++k) {
            const auto &m = field_.mark(k);
            const uint32_t state = (tape_.recording() ? 1u : 0u) | (tape_.filled() ? 2u : 0u);
            out.set(k, pack(m.x, m.y, m.count));
            out.set(kClouds + k, pack(field_.cloud_x(k), field_.cloud_y(k), k ? head >> (2 * (k - 1)) : state));
        }
    }
};
#undef WS_FIELD_CLOUD
#undef WS_FIELD_TILE
} // namespace sound_field

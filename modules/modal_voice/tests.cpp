// SPDX-License-Identifier: GPL-3.0-only
#include "../../sdk/examples/test_support.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include "rng_scope.hpp" // before upstream headers: the oracle drives elements::Voice itself
#include "elements/dsp/voice.h"
#include "elements/resources.h"
#include "stmlib/dsp/dsp.h"
#include "dsp.h"
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

using namespace modal_voice;
namespace {
constexpr uint32_t kMaxFrames = 512, kMaxChannels = 16, kInputs = 5;
constexpr uint64_t kSeed = 42;
using Samples = std::vector<float>;
struct Stereo { Samples l, r; };
using Poly = std::vector<Stereo>; // one per channel

struct Arena {
    std::vector<unsigned char> bytes = std::vector<unsigned char>(size_t(8) << 20);
    size_t used = 0;
};
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters) -- the host allocation ABI fixes this signature.
void *WS2_CALL arena_alloc(void *ptr, size_t size, size_t align, uint32_t) {
    auto &arena = *static_cast<Arena *>(ptr);
    const auto start = reinterpret_cast<uintptr_t>(arena.bytes.data());
    const size_t offset = ((start + arena.used + align - 1) & ~(uintptr_t(align) - 1)) - start;
    if (offset + size > arena.bytes.size()) return nullptr;
    arena.used = offset + size;
    return arena.bytes.data() + offset;
}

// What drives one run: per-channel pitch (volts), gate and strength rows, mono blow/strike
// audio, and parameter values (constant for the whole run, per channel optional).
struct Drive {
    std::vector<Samples> pitch, gate, strength; // one row per channel; empty: unpatched
    const Samples *blow = nullptr, *strike = nullptr;
    std::array<float, COUNT> values{};
    std::vector<std::array<float, COUNT>> per_channel; // overrides values when non-empty
    Drive() {
        for (uint32_t p = 0; p < COUNT; ++p) values[p] = ModalVoice::params[p].initial;
    }
};

struct Rig {
    Arena arena;
    ws2_host host{sizeof(host), &arena, arena_alloc};
    const ws2_descriptor *d = ws::Module<ModalVoice>::descriptor();
    ws2_config config{};
    void *instance = nullptr;
    float rows[2][kMaxChannels][kMaxFrames]{};
    float *out_rows[2][kMaxChannels]{};
    const float *in_rows[kInputs][kMaxChannels]{};
    ws2_signal inputs[kInputs]{};
    float values[COUNT][kMaxChannels]{};
    const float *param_rows[COUNT][kMaxChannels]{};
    ws2_signal params[COUNT]{};
    ws2_signal_out outputs[2]{};
    ws2_process ctx{};
    explicit Rig(double rate = kCoreRate, uint32_t channels = 1) {
        config = ws2_config{sizeof(config), rate, kMaxFrames, kMaxChannels, kSeed, nullptr, 0};
        ws2_memory memory{sizeof(memory), 0, 0, 0};
        REQUIRE(d->memory_requirements(&config, &memory) == WS2_OK && memory.large_bytes >= kVoices * voice_bytes());
        instance = d->create(&host);
        REQUIRE(instance && d->prepare(instance, &config, &host) == WS2_OK);
        REQUIRE(arena.used <= memory.fast_bytes + memory.large_bytes + 4096);
        for (uint32_t p = 0; p < 2; ++p) {
            for (uint32_t c = 0; c < kMaxChannels; ++c) out_rows[p][c] = rows[p][c];
            outputs[p] = {sizeof(ws2_signal_out), out_rows[p], 1, 0, kMaxChannels};
        }
        ctx.struct_size = sizeof(ctx);
        ctx.sample_rate = rate;
        ctx.channels = channels;
        ctx.input_count = kInputs;
        ctx.output_count = 2;
        ctx.param_count = COUNT;
        ctx.inputs = inputs;
        ctx.outputs = outputs;
        ctx.params = params;
    }
    ~Rig() {
        if (instance) d->destroy(instance);
    }
    void reset() {
        allocation_watch::Scope watch;
        d->reset(instance);
        REQUIRE(watch.allocations() == 0);
        ctx.frame_position = 0;
    }
    uint32_t latency() const { return d->latency_frames(instance); }
    void bind_poly(uint32_t port, const std::vector<Samples> &source, size_t pos, uint32_t n) {
        if (source.empty()) {
            inputs[port] = {sizeof(ws2_signal), nullptr, 0, 0};
            return;
        }
        for (size_t c = 0; c < source.size(); ++c) in_rows[port][c] = source[c].data() + pos;
        inputs[port] = {sizeof(ws2_signal), in_rows[port], uint32_t(source.size()), WS2_CONNECTED | (n == 1 ? WS2_CONSTANT : 0u)};
    }
    void bind_mono(uint32_t port, const Samples *source, size_t pos, uint32_t n) {
        if (!source) {
            inputs[port] = {sizeof(ws2_signal), nullptr, 0, 0};
            return;
        }
        in_rows[port][0] = source->data() + pos;
        inputs[port] = {sizeof(ws2_signal), in_rows[port], 1, WS2_CONNECTED | (n == 1 ? WS2_CONSTANT : 0u)};
    }
    // Runs `frames` frames in host blocks of `block`.
    Poly run(const Drive &drive, size_t frames, uint32_t block) {
        REQUIRE(block > 0 && block <= kMaxFrames);
        const uint32_t channels = ctx.channels;
        for (uint32_t p = 0; p < COUNT; ++p) {
            const uint32_t lanes = drive.per_channel.empty() ? 1 : uint32_t(drive.per_channel.size());
            for (uint32_t c = 0; c < lanes; ++c) {
                values[p][c] = drive.per_channel.empty() ? drive.values[p] : drive.per_channel[c][p];
                param_rows[p][c] = &values[p][c];
            }
            params[p] = {sizeof(ws2_signal), param_rows[p], lanes, WS2_CONSTANT};
        }
        Poly result(channels);
        for (auto &s : result) {
            s.l.reserve(frames);
            s.r.reserve(frames);
        }
        for (size_t pos = 0; pos < frames; pos += block) {
            const uint32_t n = uint32_t(std::min<size_t>(block, frames - pos));
            bind_poly(IN_PITCH, drive.pitch, pos, n);
            bind_poly(IN_GATE, drive.gate, pos, n);
            bind_poly(IN_STRENGTH, drive.strength, pos, n);
            bind_mono(IN_BLOW, drive.blow, pos, n);
            bind_mono(IN_STRIKE, drive.strike, pos, n);
            ctx.frames = n;
            int status = WS2_OK;
            {
                allocation_watch::Scope watch;
                status = d->process(instance, &ctx);
                REQUIRE(watch.allocations() == 0);
            }
            REQUIRE(status == WS2_OK && outputs[0].channels == channels && outputs[1].channels == channels);
            REQUIRE(!(outputs[0].flags & WS2_CONSTANT) && !(outputs[1].flags & WS2_CONSTANT));
            for (uint32_t c = 0; c < channels; ++c)
                for (uint32_t i = 0; i < n; ++i) {
                    REQUIRE(std::isfinite(rows[0][c][i]) && std::isfinite(rows[1][c][i]));
                    result[c].l.push_back(rows[0][c][i]);
                    result[c].r.push_back(rows[1][c][i]);
                }
            ctx.frame_position += n;
        }
        return result;
    }
    Bytes save() {
        Bytes b;
        ws2_writer w{sizeof(w), &b, sink};
        REQUIRE(d->save_state(instance, &w) == WS2_OK);
        return b;
    }
    int load(const Bytes &bytes) {
        Source s{&bytes, 0};
        ws2_reader r{sizeof(r), &s, source, uint32_t(bytes.size())};
        allocation_watch::Scope watch;
        const int status = d->load_state(instance, &r);
        REQUIRE(watch.allocations() == 0);
        return status;
    }
};

Samples constant(size_t n, float v) { return Samples(n, v); }
// A gate high on [on, off) frames.
Samples gate_row(size_t n, size_t on, size_t off) {
    Samples g(n, 0.f);
    for (size_t i = on; i < std::min(n, off); ++i) g[i] = 1.f;
    return g;
}
// Deterministic white noise for the external inputs.
Samples noise(size_t n, float level, uint32_t state) {
    Samples x(n);
    for (auto &v : x) {
        state = state * 1664525u + 1013904223u;
        v = level * (float(state >> 8) / 8388608.f - 1.f);
    }
    return x;
}

uint64_t fnv1a(const Stereo &s) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](float v) {
        uint32_t bits;
        std::memcpy(&bits, &v, sizeof(bits));
        for (int b = 0; b < 4; ++b) {
            h ^= (bits >> (8 * b)) & 0xffu;
            h *= 1099511628211ull;
        }
    };
    for (size_t i = 0; i < s.l.size(); ++i) {
        mix(s.l[i]);
        mix(s.r[i]);
    }
    return h;
}
bool same(const Samples &a, const Samples &b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0);
}
bool same(const Stereo &a, const Stereo &b) { return same(a.l, b.l) && same(a.r, b.r); }
double peak(const Samples &x, size_t from = 0, size_t to = SIZE_MAX) {
    double p = 0;
    for (size_t i = from; i < std::min(to, x.size()); ++i) p = std::max(p, double(std::fabs(x[i])));
    return p;
}
double rms(const Samples &x, size_t from = 0, size_t to = SIZE_MAX) {
    double s = 0;
    size_t n = 0;
    for (size_t i = from; i < std::min(to, x.size()); ++i, ++n) s += double(x[i]) * x[i];
    return n ? std::sqrt(s / double(n)) : 0.;
}

// The oracle: elements::Voice driven directly, in zeroed storage with the module's seed, every 16
// frames, mixed as Part::Process (part.cc:150-212) mixes one voice, without the reverb.
struct Oracle {
    std::vector<unsigned char> bytes = std::vector<unsigned char>(sizeof(elements::Voice) + 64);
    elements::Voice *voice = nullptr;
    uint32_t rng = 0;
    float level = 0.f;
    bool panic = false;
    explicit Oracle(uint32_t channel) {
        rng = voice_seed(kSeed, channel);
        void *at = bytes.data() + (32 - reinterpret_cast<uintptr_t>(bytes.data()) % 32) % 32;
        RngScope scope(rng);
        std::memset(at, 0, sizeof(elements::Voice));
        voice = new (at) elements::Voice();
        voice->Init();
    }
    ~Oracle() { voice->~Voice(); }
    // `p` holds the descriptor-order values; gate and note as the block start reads them.
    void block(const std::array<float, COUNT> &p, float note, bool gate, const float *blow, const float *strike,
               float *l, float *r) {
        RngScope scope(rng);
        if (panic) {
            voice->Panic();
            level = 0.f;
            panic = false;
            for (uint32_t j = 0; j < kBlock; ++j) {
                l[j] = std::min(std::max(stmlib::SoftLimit(blow[j] * 0.5f), -1.f), 1.f);
                r[j] = std::min(std::max(stmlib::SoftLimit(strike[j] * 0.5f), -1.f), 1.f);
            }
            return;
        }
        auto k = [](float v, float hi = .9995f) { return std::min(std::max(v, 0.f), hi); };
        auto u = [](float v) { return std::min(std::max(v, 0.f), 1.f); };
        elements::Patch patch{};
        patch.exciter_envelope_shape = u(p[ENVELOPE]);
        patch.exciter_bow_level = u(p[BOW]);
        patch.exciter_bow_timbre = k(p[BOW_TIMBRE]);
        patch.exciter_blow_level = u(p[BLOW]);
        patch.exciter_blow_meta = k(p[FLOW]);
        patch.exciter_blow_timbre = k(p[BLOW_TIMBRE]);
        patch.exciter_strike_level = u(p[STRIKE]);
        patch.exciter_strike_meta = k(p[MALLET]);
        patch.exciter_strike_timbre = k(p[STRIKE_TIMBRE], .995f);
        patch.exciter_signature = 0.0f;
        patch.resonator_geometry = k(p[GEOMETRY]);
        patch.resonator_brightness = k(p[BRIGHTNESS]);
        patch.resonator_damping = k(p[DAMPING]);
        patch.resonator_position = k(p[POSITION]);
        patch.resonator_modulation_frequency = 0.5f / elements::kSampleRate;
        patch.resonator_modulation_offset = 0.1f;
        patch.reverb_diffusion = 0.625f;
        patch.reverb_lp = 0.7f;
        patch.space = u(p[SPACE]);
        float space = patch.space >= 1.0f ? 1.0f : patch.space;
        float raw_gain = space <= 0.05f ? 1.0f : (space <= 0.1f ? 2.0f - space * 20.0f : 0.0f);
        space = space >= 0.1f ? space - 0.1f : 0.0f;
        float spread = space <= 0.7f ? space : 0.7f;
        int32_t pitch = static_cast<int32_t>((note + 48.0f) * 256.0f);
        if (pitch < 0) pitch = 0;
        else if (pitch >= 65535) pitch = 65535;
        voice->set_resonator_model(static_cast<elements::ResonatorModel>(int(std::lround(p[MODEL]))));
        float raw[kBlock], center[kBlock], sides[kBlock], main[kBlock], aux[kBlock];
        voice->Process(patch, elements::lut_midi_to_f_high[pitch >> 8] * elements::lut_midi_to_f_low[pitch & 0xff],
                       u(p[STRENGTH]), gate, blow, strike, raw, center, sides, kBlock);
        std::fill(&main[0], &main[kBlock], 0.0f);
        std::fill(&aux[0], &aux[kBlock], 0.0f);
        for (size_t j = 0; j < kBlock; ++j) {
            float side = sides[j] * spread;
            float rr = center[j] - side;
            float ll = center[j] + side;
            main[j] += rr;
            aux[j] += ll + (raw[j] - ll) * raw_gain;
        }
        for (size_t i = 0; i < kBlock; ++i) {
            main[i] = stmlib::SoftLimit(main[i]);
            aux[i] = stmlib::SoftLimit(aux[i]);
        }
        float resonator_level = level;
        for (size_t i = 0; i < kBlock; ++i) {
            float error = main[i] * main[i] - resonator_level;
            resonator_level += error * (error > 0.0f ? 0.05f : 0.0005f);
        }
        level = resonator_level;
        if (resonator_level >= 200.0f) panic = true;
        for (uint32_t j = 0; j < kBlock; ++j) {
            // elements.cc:105-106: SoftConvert, here without the int16 rounding.
            l[j] = std::min(std::max(stmlib::SoftLimit(aux[j] * 0.5f), -1.f), 1.f);
            r[j] = std::min(std::max(stmlib::SoftLimit(main[j] * 0.5f), -1.f), 1.f);
        }
    }
};

// Oracle output for one channel of `drive` at 32 kHz (frames a multiple of 16). With `stage2` it also
// applies the Stage 2 controls the way the adapter specifies them: the bow slope through the patched
// setter and the vibrato offset (dsp.h Vibrato, seeded like voice 0) added to the note.
Stereo oracle_run(const Drive &drive, size_t frames, bool stage2 = false) {
    Oracle o(0);
    Vibrato vibrato;
    vibrato.reset(voice_seed(kSeed, 0));
    Stereo s;
    s.l.resize(frames);
    s.r.resize(frames);
    float zero[kBlock]{};
    for (size_t pos = 0; pos + kBlock <= frames; pos += kBlock) {
        const float volts = drive.pitch.empty() ? 0.f : drive.pitch[0][pos];
        const bool gate = !drive.gate.empty() && drive.gate[0][pos] >= kGateHigh;
        auto p = drive.values;
        if (!drive.strength.empty()) p[STRENGTH] += drive.strength[0][pos];
        float note = voice_note(p[COARSE], p[FINE], volts);
        if (stage2) {
            o.voice->set_bow_slope(bow_slope(p[BOW_PRESSURE]));
            note += vibrato.step(gate, p[VIBRATO_DEPTH], p[VIBRATO_RATE], p[VIBRATO_DELAY]);
        }
        o.block(p, note, gate, drive.blow ? drive.blow->data() + pos : zero,
                drive.strike ? drive.strike->data() + pos : zero, s.l.data() + pos, s.r.data() + pos);
    }
    return s;
}

constexpr size_t kOracleFrames = 4 * 32000;
Drive oracle_case(int which) {
    Drive d;
    d.pitch = {constant(kOracleFrames, 0.f)};
    d.gate = {gate_row(kOracleFrames, 0, 2 * 32000)};
    if (which == 0) { // bowed
        d.values[BOW] = 1.f;
        d.values[STRIKE] = 0.f;
    } else if (which == 1) { // blown
        d.values[BLOW] = 1.f;
        d.values[STRIKE] = 0.f;
    } else { // struck string
        d.values[STRIKE] = 1.f;
        d.values[MODEL] = 1.f;
    }
    return d;
}

// The Stage 1 hashes (MSVC x64 Release). Stage 2 must leave them unchanged at its defaults.
constexpr uint64_t kStage1[3] = {0x45245079d557398dull, 0x0c7965be2e4839f9ull, 0xad96785c35ddbab2ull};

void test_oracle() {
    const char *names[3] = {"bowed", "blown", "struck"};
    for (int which = 0; which < 3; ++which) {
        const Drive d = oracle_case(which);
        const Stereo expect = oracle_run(d, kOracleFrames);
        auto rig = std::make_unique<Rig>(kCoreRate, 1);
        REQUIRE(rig->latency() == kBlock);
        const Poly got = rig->run(d, kOracleFrames, 128);
        size_t mismatches = 0;
        for (size_t i = 0; i < kOracleFrames; ++i) {
            const float el = i < kBlock ? 0.f : expect.l[i - kBlock], er = i < kBlock ? 0.f : expect.r[i - kBlock];
            if (std::memcmp(&el, &got[0].l[i], 4) || std::memcmp(&er, &got[0].r[i], 4)) ++mismatches;
        }
        std::printf("oracle %s: fnv1a64 %016" PRIx64 " mismatches %zu peak %.3f rms(held) %.4f rms(released) %.4f\n",
                    names[which], fnv1a(expect), mismatches, peak(expect.l), rms(expect.l, 0, 64000),
                    rms(expect.l, 64000));
        REQUIRE(mismatches == 0);
#if defined(_MSC_VER) && defined(_M_X64)
        REQUIRE(fnv1a(expect) == kStage1[which]); // Stage 2 defaults: Stage 1 output, bit for bit
#endif
        REQUIRE(rms(expect.l, 0, 64000) > 1e-3 && rms(expect.r, 0, 64000) > 1e-3);
        REQUIRE(!same(expect.l, expect.r));
    }
}

// A drive that changes gate, pitch and strength at frames that are not block aligned, with
// external inputs patched, so every converter and the FIFO see all of it.
Drive busy_drive(size_t frames, uint32_t channels, double rate) {
    Drive d;
    const auto f = [&](double seconds) { return size_t(seconds * rate); };
    static Samples blow, strike;
    blow = noise(frames, .05f, 7);
    strike = noise(frames, .02f, 11);
    for (size_t i = 0; i < frames; ++i) strike[i] *= (i % f(.25)) < 40 ? 20.f : 0.f;
    d.blow = &blow;
    d.strike = &strike;
    for (uint32_t c = 0; c < channels; ++c) {
        Samples pitch(frames), strength(frames);
        for (size_t i = 0; i < frames; ++i) {
            pitch[i] = float(c) * .25f - .5f + (i > f(.7) + 3 * c ? 7.f / 12.f : 0.f);
            strength[i] = i > f(.4) + 5 ? .3f : 0.f;
        }
        d.pitch.push_back(pitch);
        d.strength.push_back(strength);
        d.gate.push_back(gate_row(frames, f(.01) + 13 * c + 1, f(.9) + 7 * c));
    }
    d.values[BOW] = .6f;
    d.values[BLOW] = .3f;
    d.values[STRIKE] = .5f;
    d.values[VIBRATO_DEPTH] = 25.f;
    d.values[VIBRATO_DELAY] = .1f;
    d.values[BOW_PRESSURE] = .7f;
    return d;
}

void test_block_independence() {
    for (const double rate : {32000., 48000.}) {
        const size_t frames = size_t(rate * 1.2);
        const Drive d = busy_drive(frames, 2, rate);
        Poly first;
        for (const uint32_t block : {16u, 17u, 48u, 128u, 512u}) {
            auto rig = std::make_unique<Rig>(rate, 2);
            const Poly got = rig->run(d, frames, block);
            if (first.empty()) {
                first = got;
                REQUIRE(rms(got[0].l) > 1e-3 && rms(got[1].r) > 1e-3);
            } else {
                REQUIRE(same(first[0], got[0]) && same(first[1], got[1]));
            }
        }
        std::printf("block independence at %.0f Hz: blocks 16 17 48 128 512 identical\n", rate);
    }
}

void test_rates() {
    for (const double rate : {44100., 48000., 96000.}) {
        const size_t frames = size_t(rate * 1.5);
        const Drive d = busy_drive(frames, 3, rate);
        auto rig = std::make_unique<Rig>(rate, 3);
        const Poly got = rig->run(d, frames, 256);
        double top = 0, energy = 0;
        for (const auto &s : got) {
            top = std::max({top, peak(s.l), peak(s.r)});
            energy += rms(s.l) + rms(s.r);
        }
        const double expect = std::lround((16. + 95. * .5) * rate / 32000.);
        std::printf("rate %.0f Hz: peak %.3f latency %u frames\n", rate, top, rig->latency());
        REQUIRE(top < 1.05 && energy > 1e-3);
        REQUIRE(rig->latency() == uint32_t(expect));
    }
}

void test_reset_and_state() {
    const size_t frames = 48000;
    const Drive d = busy_drive(frames, 2, 48000.);
    auto rig = std::make_unique<Rig>(48000., 2);
    const Poly fresh = rig->run(d, frames, 128);
    rig->reset();
    const Poly again = rig->run(d, frames, 128);
    REQUIRE(same(fresh[0], again[0]) && same(fresh[1], again[1]));
    const Bytes state = rig->save();
    REQUIRE(state.size() == 4);
    rig->run(d, 4000, 100);
    REQUIRE(rig->load(state) == WS2_OK);
    rig->ctx.frame_position = 0;
    const Poly loaded = rig->run(d, frames, 128);
    REQUIRE(same(fresh[0], loaded[0]) && same(fresh[1], loaded[1]));
    Bytes bad;
    bad.push_back(2);
    bad.push_back(0);
    bad.push_back(0);
    bad.push_back(0);
    REQUIRE(rig->load(bad) == WS2_UNSUPPORTED);
    Bytes short_state;
    short_state.push_back(1);
    REQUIRE(rig->load(short_state) == WS2_INVALID);
    std::printf("reset and state: reset equivalent, state = version word\n");
}

void test_voices() {
    const size_t frames = 32000;
    // 8 voices, distinct pitches and gates.
    Drive d;
    for (uint32_t c = 0; c < 8; ++c) {
        d.pitch.push_back(constant(frames, float(c) / 12.f * 2.f - 1.f));
        d.gate.push_back(gate_row(frames, 100 + 1000 * c, 20000 + 500 * c));
    }
    auto eight = std::make_unique<Rig>(kCoreRate, 8);
    const Poly all = eight->run(d, frames, 128);
    for (uint32_t c = 0; c < 8; ++c) {
        REQUIRE(rms(all[c].l) > 1e-3);
        for (uint32_t o = 0; o < c; ++o) REQUIRE(!same(all[c], all[o]));
        // Nothing sounds before this voice's own gate (plus the FIFO).
        REQUIRE(peak(all[c].l, 0, 100 + 1000 * c + kBlock) == 0.);
    }
    // Voice 0 alone matches voice 0 of the eight.
    Drive one;
    one.pitch = {d.pitch[0]};
    one.gate = {d.gate[0]};
    auto single = std::make_unique<Rig>(kCoreRate, 1);
    REQUIRE(same(single->run(one, frames, 128)[0], all[0]));
    // Changing voice 5's inputs leaves every other voice bit-identical.
    Drive changed = d;
    changed.pitch[5] = constant(frames, .9f);
    changed.gate[5] = gate_row(frames, 50, 30000);
    auto other = std::make_unique<Rig>(kCoreRate, 8);
    const Poly alt = other->run(changed, frames, 128);
    for (uint32_t c = 0; c < 8; ++c) REQUIRE(same(alt[c], all[c]) == (c != 5));
    // Per-voice parameters: voice 1 struck, voice 0 bowed.
    Drive per;
    per.pitch = {constant(frames, 0.f), constant(frames, 0.f)};
    per.gate = {gate_row(frames, 0, frames), gate_row(frames, 0, frames)};
    per.per_channel = {per.values, per.values};
    per.per_channel[0][BOW] = 1.f;
    per.per_channel[0][STRIKE] = 0.f;
    auto two = std::make_unique<Rig>(kCoreRate, 2);
    const Poly pv = two->run(per, frames, 64);
    REQUIRE(!same(pv[0], pv[1]) && rms(pv[0].l) > 1e-3 && rms(pv[1].l) > 1e-3);
    // More channels than voices: the extra channels are silent.
    Drive many;
    for (uint32_t c = 0; c < 10; ++c) {
        many.pitch.push_back(constant(4000, 0.f));
        many.gate.push_back(gate_row(4000, 0, 4000));
    }
    auto ten = std::make_unique<Rig>(kCoreRate, 10);
    const Poly tp = ten->run(many, 4000, 128);
    REQUIRE(rms(tp[7].l) > 1e-4 && peak(tp[8].l) == 0. && peak(tp[9].r) == 0.);
    std::printf("voices: 8 independent voices, per-voice params, channels past 8 silent\n");
}

void test_models() {
    const size_t frames = 32000;
    Stereo out[3];
    for (int model = 0; model < 3; ++model) {
        Drive d;
        d.pitch = {constant(frames, 0.f)};
        d.gate = {gate_row(frames, 0, 16000)};
        d.values[MODEL] = float(model);
        d.values[BOW] = .5f;
        auto rig = std::make_unique<Rig>(48000., 1);
        out[model] = rig->run(d, frames, 128)[0];
        std::printf("model %d: rms %.4f peak %.3f\n", model, rms(out[model].l), peak(out[model].l));
        REQUIRE(rms(out[model].l) > 1e-3 && peak(out[model].l) <= 1.);
        for (int o = 0; o < model; ++o) REQUIRE(!same(out[model], out[o]));
    }
    // Unpatched everything: gate low, so silent. With every mallet setting (the sample players
    // included), a freshly built voice stays silent until its first gate (exciter-idle-at-init.patch).
    for (const float mallet : {0.f, .2f, .5f, .9f}) {
        Drive quiet;
        quiet.values[STRIKE] = 1.f;
        quiet.values[MALLET] = mallet;
        quiet.values[BLOW] = 1.f;
        auto rig = std::make_unique<Rig>(48000., 1);
        REQUIRE(peak(rig->run(quiet, 9600, 128)[0].l) == 0.);
        quiet.pitch = {constant(9600, 0.f)};
        quiet.gate = {gate_row(9600, 4800, 9600)};
        auto hit = std::make_unique<Rig>(48000., 1);
        const Stereo h = hit->run(quiet, 9600, 128)[0];
        REQUIRE(peak(h.l, 0, 4800) == 0. && rms(h.l, 4800) > 1e-3);
    }
    // Extreme parameter values stay finite and bounded.
    Drive wild;
    wild.pitch = {constant(frames, 10.f)};
    wild.gate = {gate_row(frames, 0, frames)};
    for (uint32_t p = 0; p < COUNT; ++p) wild.values[p] = ModalVoice::params[p].maximum;
    auto hot = std::make_unique<Rig>(48000., 1);
    const Stereo w = hot->run(wild, frames, 128)[0];
    for (uint32_t p = 0; p < COUNT; ++p) wild.values[p] = ModalVoice::params[p].minimum;
    wild.pitch = {constant(frames, -10.f)};
    auto cold = std::make_unique<Rig>(48000., 1);
    const Stereo c = cold->run(wild, frames, 128)[0];
    std::printf("extremes: peak at maxima %.3f, at minima %.3f\n", std::max(peak(w.l), peak(w.r)), std::max(peak(c.l), peak(c.r)));
    // The codec stage clips at 1; the 32 kHz -> 48 kHz converter can ring a little past a clipped edge.
    REQUIRE(peak(w.l) < 1.2 && peak(w.r) < 1.2 && peak(c.l) < 1.2);
}

Poly module_run(const Drive &d, size_t frames) {
    auto rig = std::make_unique<Rig>(kCoreRate, 1);
    return rig->run(d, frames, 128);
}
// Module output (one channel, 32 kHz) against the oracle, after the 16-frame FIFO delay.
size_t oracle_mismatches(const Stereo &expect, const Stereo &got) {
    size_t mismatches = 0;
    for (size_t i = 0; i < got.l.size(); ++i) {
        const float el = i < kBlock ? 0.f : expect.l[i - kBlock], er = i < kBlock ? 0.f : expect.r[i - kBlock];
        if (std::memcmp(&el, &got.l[i], 4) || std::memcmp(&er, &got.r[i], 4)) ++mismatches;
    }
    return mismatches;
}

void test_stage2() {
    // bow_pressure mapping: 2..12, exponential, exactly upstream's 6 at the default.
    REQUIRE(bow_slope(.5f) == 6.f && bow_slope(ModalVoice::params[BOW_PRESSURE].initial) == 6.f);
    REQUIRE(std::fabs(bow_slope(0.f) - 2.f) < 1e-6f && std::fabs(bow_slope(1.f) - 12.f) < 1e-5f);
    REQUIRE(bow_slope(.25f) < bow_slope(.49f) && bow_slope(.51f) < bow_slope(.75f) && bow_slope(-1.f) == 2.f);
    REQUIRE(bow_slope(std::nanf("")) == 6.f);

    // Vibrato alone: silent before the delay, a fade over 0.2 s, depth in cents, the rate in Hz.
    Vibrato v;
    v.reset(voice_seed(kSeed, 3));
    const size_t steps = 2 * 2000; // 2 s of core blocks
    std::vector<float> off(steps);
    for (size_t k = 0; k < steps; ++k) off[k] = v.step(true, 50.f, 5.f, .25f);
    float before = 0.f, after = 0.f;
    size_t crossings = 0;
    for (size_t k = 0; k < steps; ++k) {
        const double t = double(k) * Vibrato::kStep;
        if (t < .25) before = std::max(before, std::fabs(off[k]));
        if (t >= .45) after = std::max(after, std::fabs(off[k]));
        if (t >= .5 && k > 0 && (off[k - 1] < 0.f) != (off[k] < 0.f)) ++crossings;
    }
    REQUIRE(before == 0.f && after > .45f && after <= .5f);
    REQUIRE(crossings >= 13 && crossings <= 17); // 1.5 s at 5 Hz +-3%: 15 sign changes
    Vibrato w;
    w.reset(voice_seed(kSeed, 4));
    REQUIRE(w.rate_scale != v.rate_scale); // per-voice drift
    REQUIRE(Vibrato{}.step(true, 0.f, 5.f, 0.f) == 0.f);

    const Drive bowed = oracle_case(0);
    const Stereo plain = oracle_run(bowed, kOracleFrames);
    // Depth 0: rate and delay change nothing, bit for bit.
    Drive quiet = bowed;
    quiet.values[VIBRATO_RATE] = 8.f;
    quiet.values[VIBRATO_DELAY] = 0.f;
    REQUIRE(oracle_mismatches(plain, module_run(quiet, kOracleFrames)[0]) == 0);
    // Vibrato on: exactly the oracle with the specified offsets; unchanged until the delay ends.
    Drive vib = bowed;
    vib.values[VIBRATO_DEPTH] = 30.f;
    vib.values[VIBRATO_RATE] = 6.f;
    vib.values[VIBRATO_DELAY] = .5f;
    const Stereo vib_expect = oracle_run(vib, kOracleFrames, true);
    const Stereo vib_got = module_run(vib, kOracleFrames)[0];
    REQUIRE(oracle_mismatches(vib_expect, vib_got) == 0);
    const size_t onset = 16000 + kBlock; // 0.5 s plus the FIFO delay
    REQUIRE(oracle_mismatches(plain, Stereo{Samples(vib_got.l.begin(), vib_got.l.begin() + onset),
                                            Samples(vib_got.r.begin(), vib_got.r.begin() + onset)}) == 0);
    REQUIRE(oracle_mismatches(plain, vib_got) > 0);
    // Bow pressure: exactly the oracle with the patched slope, and audibly different from the default.
    for (const float pressure : {.1f, .9f}) {
        Drive bp = bowed;
        bp.values[BOW_PRESSURE] = pressure;
        const Stereo expect = oracle_run(bp, kOracleFrames, true);
        const Stereo got = module_run(bp, kOracleFrames)[0];
        REQUIRE(oracle_mismatches(expect, got) == 0);
        double diff = 0.;
        for (size_t i = 0; i < 64000; ++i) diff += double(expect.l[i] - plain.l[i]) * double(expect.l[i] - plain.l[i]);
        std::printf("bow pressure %.1f (slope %.2f): rms(held) %.4f vs %.4f at 0.5, rms difference %.4f\n", pressure,
                    bow_slope(pressure), rms(expect.l, 0, 64000), rms(plain.l, 0, 64000), std::sqrt(diff / 64000.));
        REQUIRE(std::sqrt(diff / 64000.) > 1e-3);
    }
    // The bowed waveguides run for every exciter, so bow pressure also touches a struck sound (diagnostic).
    Drive struck = oracle_case(2);
    const Stereo struck_plain = oracle_run(struck, kOracleFrames);
    struck.values[BOW_PRESSURE] = .9f;
    const Stereo struck_bp = oracle_run(struck, kOracleFrames, true);
    std::printf("stage 2: defaults unchanged, vibrato and bow pressure match the oracle; struck at pressure 0.9 %s\n",
                same(struck_plain.l, struck_bp.l) ? "unchanged" : "changes");
}

void test_cpu() {
    constexpr double rate = 48000.;
    const size_t frames = size_t(rate * 2);
    Drive d;
    for (uint32_t c = 0; c < 8; ++c) {
        d.pitch.push_back(constant(frames, float(c) / 12.f - .5f));
        d.gate.push_back(gate_row(frames, 0, frames));
    }
    d.values[BOW] = 1.f;
    d.values[STRIKE] = 0.f;
    auto rig = std::make_unique<Rig>(rate, 8);
    const auto start = std::chrono::steady_clock::now();
    const Poly got = rig->run(d, frames, 128);
    const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count();
    REQUIRE(rms(got[7].l) > 1e-3);
    std::printf("cpu (diagnostic): 8 bowed voices at 48 kHz, 128-frame blocks: %.0f ns per host frame (%.1f%% of real time)\n",
                ns / double(frames), 100. * ns / (double(frames) / rate * 1e9));
}
} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    test_oracle();
    test_block_independence();
    test_rates();
    test_reset_and_state();
    test_voices();
    test_models();
    test_stage2();
    test_cpu();
    std::printf("abi2_modal_voice_tests: all passed\n");
    return 0;
}
